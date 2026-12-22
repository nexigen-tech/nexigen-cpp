# Манифест suite

Манифест suite — это декларативный JSON-документ, который описывает один
nexigen suite: его идентичность, директории, логирование, Function Groups и
приложения. `nexigen-exec` читает его, валидирует до запуска чего-либо, а
detached supervisor держит его read-only весь срок жизни suite.

Статья документирует схему поле за полем, затем даёт полные, готовые к
копированию манифесты для типовых случаев. Класс, который потребляет манифест,
— в `docs/execution-manager.md`; обзор namespace — в `docs/exec.md`.

> Глоссарий предупреждает: «манифестом» называют четыре разных документа —
> *Suite* manifest (этот), *Machine* manifest (машины развёртывания), *SM*
> manifest (машины состояний) и *PHM* health manifest. Здесь — только Suite
> manifest.

---

## Схема верхнего уровня

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct SuiteManifest {
    std::uint32_t version{0};                            // должен быть 1
    std::string suite_id{};                              // безопасный идентификатор
    std::string execution_manager_name{};                // пусто = "nexigen-exec"
    std::string run_id{};                                // общий для всех приложений
    std::string run_dir{};                               // абсолютная run-директория
    std::string settings_path{};                         // абсолютный источник настроек (или "")
    std::string artifacts_path{};                        // абсолютный корень артефактов
    std::optional<core::LogLevel> log_level{};           // уровень suite -> snapshot logging.json (или inherit)
    std::uint32_t suite_restart_attempts{0};             // бюджет перезапуска всего suite
    std::uint64_t suite_restart_delay_s{5};              // задержка перед перезапуском
    std::string manifest_path{};                         // абсолютный путь манифеста
    runtime::ThreadSpec execution_manager_control_thread{}; // размещение control-потока EM
    runtime::ThreadSpec execution_manager_logger_thread{};  // размещение logger-потока EM
    std::vector<ResourceGroupConfig> resource_groups{};  // именованные лимиты ресурсов
    TrustedPlatformConfig trusted_platform{};            // политика дайджестов исполняемых
    std::vector<SettingsDigest> settings_digests{};      // целостность исходных файлов (проверка до сборки снимка)
    std::string cgroup_root{};                           // cgroup v2 mount ("" = /sys/fs/cgroup)
    std::vector<FunctionGroupPortMapping> function_group_port_mapping{}; // авторизованные запросчики
    std::vector<FunctionGroupConfig> function_groups{};  // объявленные Function Groups
    std::vector<AppSpec> apps{};                         // приложения (непусто)
    std::string time_base_process{};                     // имя демона базы времени ("" = без гейта)
    std::string time_base_segment{};                     // shm-сегмент -> segment_name в snapshot chrono.json (по умолчанию из suite_id)
};
```

В JSON используются точно эти ключи (`suite_restart_attempts`,
`artifacts_path` и т.д.), с парой нюансов вложенности: база времени вложена в
`time_base` как `{"process", "segment"}`, а размещение потоков использует
`execution_manager_control_thread` / `execution_manager_logger_thread` (устаревшие
`execution_manager_control_cpus` / `execution_manager_logger_cpus` всё ещё
принимаются).

### Запись приложения (`apps[]`)

```cpp
// include/nexigen/exec/instance/app_spec.hpp
struct AppSpec {
    std::string app{};                 // имя приложения (часть идентичности экземпляра)
    std::string instance{};            // id экземпляра (часть идентичности экземпляра)
    std::string app_id{};              // 1..16-байтовая метка телеметрии (пусто = имя приложения)
    std::string command{};             // исполняемый файл (резолвится или абсолютный)
    std::string function_group{};      // Function Group, к которой относится (пишется в snapshot supervision.json)
    std::vector<StateDependentStartupConfig> startup_configs{}; // конфиг запуска по состоянию
    runtime::CpuSet cpus{};               // запрос аффинности (пусто = без ограничений)
    std::uint64_t idle_timeout_s{0};   // стоп-последовательность через N секунд (0 = нет)
    ImpactOnAppSuiteOperability impact{ImpactOnAppSuiteOperability::Degrade};
    ProcessType type{ProcessType::Daemon};
    bool reporting{true};              // отчитаться о готовности до Running
    std::string settings_path{};       // источник настроек приложения (заменяют значение suite)
    std::optional<core::LogLevel> log_level{}; // уровень приложения -> snapshot logging.json (пусто = уровень suite)
    std::string resource_group{};      // необязательное имя resource group
    std::string executable_digest{};   // необязательный SHA-256 hex
    std::optional<std::uint32_t> uid{}; // целевой пользователь (0 отвергается)
    std::optional<std::uint32_t> gid{}; // целевая группа (требует uid)
    bool allow_rt_priority{false};     // сохранить CAP_SYS_NICE
};
```

### Снимок настроек и аргументы запуска

Для каждой попытки запуска execution manager собирает полный снимок настроек
в `<run_dir>/<app>/<instance>/settings/` из шести файлов: `logging.json`,
`metrics.json`, `tracing.json`, `chrono.json`, `supervision.json` и
`application.json`. `settings_path` suite и `settings_path` приложения
(заменяет значение suite) — это **исходные каталоги** для собираемого снимка:
их необязательные `logging.json`, `metrics.json`, `tracing.json`,
`chrono.json` и `supervision.json` загружаются без применения переменных
окружения процесса EM. `application.json` в снимке генерируется из
разрешённого по манифесту пула фоновых CPU как `background_cpus`.

Поля манифеста попадают в снимок так:

- `log_level` (приложение поверх suite) пишется в `logging.json` как
  `initial_log_level`; дублирующая переменная `NEXIGEN_LOG_LEVEL` EM не
  экспортируется.
- `background_cpu_affinity` (пул suite или переопределение приложения)
  становится `background_cpus` в `application.json`.
- когда задан `time_base.process`, разрешённый `time_base.segment` пишется как
  `segment_name` в `chrono.json` каждого приложения с сохранением его
  `required_domains`, `stale_after_ns` и `holdover_ns` из источника/дефолтов.
- `function_group` приложения пишется в `supervision.json` как
  `function_group` с сохранением переопределений каналов/claim из источника.

Execution manager добавляет `--settings <instance_dir>/settings` в argv
ребёнка после `startup_configs[].args` манифеста и зарезервированных флагов
`--app-name`/`--app-id`, поэтому манифесту не нужно дублировать `--settings` в
`args`. Повторный `--settings` оставляет последнее значение, так что старый
манифест с собственным путём не может увести ребёнка от собранного снимка.
`settings_digests` проверяются на исходных файлах **до** сборки снимка, поэтому
изменённый источник валит запуск, а не приводит молча к другому снимку.

### Function Groups

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct FunctionGroupConfig {
    std::string name{};                // например "ADAS"
    std::vector<std::string> states{}; // состояния, в которых группа может быть
    std::string initial_state{};       // стартовое состояние suite (пусто = первое не-Off)
};
```

Зарезервированная **RootFG** описывает suite целиком; её `initial_state` —
`Startup`. Любая группа может покоиться в `Off`.

### State-dependent startup и зависимости

```cpp
// include/nexigen/exec/state/state_dependent_startup_config.hpp
struct StateDependentStartupConfig {
    std::string state{};                 // состояние Function Group, к которому относится
    std::vector<std::string> args{};     // аргументы дословно (без shell)
    std::vector<std::pair<std::string, std::string>> env{}; // env-добавления только для ребёнка
    std::uint64_t startup_timeout_ms{0}; // бюджет готовности (0 = нет)
    std::uint64_t termination_timeout_ms{5000}; // grace SIGTERM до SIGKILL
    std::uint32_t restart_attempts{0};   // ретраи старта до отказа перехода
    std::uint64_t restart_delay_s{0};    // задержка между попытками
    std::vector<ExecutionDependency> dependencies{}; // требуемые состояния процессов
};

// include/nexigen/exec/control/execution_dependency.hpp
struct ExecutionDependency {
    std::string process{};               // имя целевого приложения
    ProcessState state{ProcessState::Running}; // Running или Terminated
};
```

### Impact и тип процесса

```cpp
enum class ImpactOnAppSuiteOperability : std::uint8_t {
    Failure,    // "failure"    — перезапустить весь suite
    Degrade,    // "degrade"    — повторить это приложение, suite деградирует
    Not_impact, // "not_impact" — повторить это приложение, состояние suite без изменений
};
enum class ProcessType : std::uint8_t {
    Daemon,  // "daemon"  — непрерывный, должен отчитываться о готовности
    Oneshot, // "oneshot" — самозавершающийся, exit 0 — успех
};
```

### Подобъекты платформы и целостности

```cpp
struct ResourceGroupConfig {     // "resource_groups"
    std::string name{};          // уникальное имя группы
    std::uint64_t memory_limit_mb{0};   // RLIMIT_AS (0 = без лимита)
    runtime::CpuSet cpus{};         // набор CPU по умолчанию
    std::string working_dir{};   // рабочая директория ребёнка ("" = наследовать)
    std::uint64_t cpu_quota_us{0};      // квота cgroup cpu.max (0 = без лимита)
    std::uint64_t cpu_period_us{100000}; // период cgroup cpu.max
    std::uint64_t memory_max_mb{0};     // бюджет cgroup memory.max (0 = без лимита)
};
struct TrustedPlatformConfig {   // "trusted_platform"
    bool require_executable_digest{false};
    bool require_non_root{false};
};
struct SettingsDigest {          // "settings_digests"
    std::string path{};          // абсолютный путь файла настроек
    std::string sha256{};        // 64-символьный hex-дайджест
};
struct FunctionGroupPortMapping { // "function_group_port_mapping"
    std::string requester_id{};  // идентичность авторизованного запросчика
    std::string function_group{}; // группа, которую он может переключать
};
```

---

## Валидация, до любого запуска

`validate_suite_manifest` — чистая функция: без I/O, без fork. Она по порядку
отвергает неверную версию, отсутствующие обязательные поля, пустой массив
`apps`, дублирующиеся пары `(app, instance)`, небезопасные идентификаторы,
относительные `run_dir`/`artifacts_path`, неверные пути настроек, неизвестные
значения impact или log-level, отрицательные счётчики и офлайн-наборы CPU.
Плохой манифест — это чистый `InvalidArgument` до запуска хоть одного процесса.

---

## Примеры

### 1. Минимальный одиночный daemon

Одно долгоживущее приложение, отчитывается о готовности, impact по умолчанию
`degrade`.

```json
{
  "version": 1,
  "suite_id": "minimal",
  "run_id": "run-1",
  "run_dir": "/var/run/nexigen/minimal",
  "artifacts_path": "/var/log/nexigen/minimal",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "sensor",
      "instance": "1",
      "command": "/opt/nexigen/sensor",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "args": ["--config", "/etc/nexigen/sensor.json"] }
      ],
      "type": "daemon",
      "reporting": true,
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 2. Daemon + oneshot со стартом в порядке зависимостей

Oneshot запускается после того, как daemon отчитался `Running`.

```json
{
  "version": 1,
  "suite_id": "setup",
  "run_dir": "/var/run/nexigen/setup",
  "artifacts_path": "/var/log/nexigen/setup",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "server",
      "instance": "1",
      "command": "/opt/nexigen/server",
      "function_group": "app",
      "type": "daemon",
      "reporting": true,
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "migrate",
      "instance": "1",
      "command": "/opt/nexigen/migrate",
      "function_group": "app",
      "type": "oneshot",
      "reporting": false,
      "startup_configs": [
        {
          "state": "Running",
          "args": ["--once"],
          "dependencies": [
            { "process": "server", "state": "Running" }
          ]
        }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
```

### 3. Политика рестарта и влияния

Три приложения с тремя уровнями влияния, плюс per-app бюджет рестарта.

```json
{
  "version": 1,
  "suite_id": "policy",
  "run_dir": "/var/run/nexigen/policy",
  "artifacts_path": "/var/log/nexigen/policy",
  "suite_restart_attempts": 2,
  "suite_restart_delay_s": 5,
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "critical",
      "instance": "1",
      "command": "/opt/nexigen/critical",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "restart_attempts": 1, "restart_delay_s": 2 }
      ],
      "impact_on_app_suite_operability": "failure"
    },
    {
      "app": "best-effort",
      "instance": "1",
      "command": "/opt/nexigen/best-effort",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "restart_attempts": 5, "restart_delay_s": 3 }
      ],
      "impact_on_app_suite_operability": "not_impact"
    }
  ]
}
```

### 4. State-dependent startup

Один и тот же бинарь запускается с разными аргументами и окружением в
зависимости от состояния Function Group, в котором его запускают.

```json
{
  "version": 1,
  "suite_id": "stateful",
  "run_dir": "/var/run/nexigen/stateful",
  "artifacts_path": "/var/log/nexigen/stateful",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "telemetry", "states": ["Off", "Running", "Degraded"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "collector",
      "instance": "1",
      "command": "/opt/nexigen/collector",
      "function_group": "telemetry",
      "startup_configs": [
        {
          "state": "Running",
          "args": ["--mode", "full"],
          "env": { "NEXIGEN_COLLECT_SCOPE": "all" }
        },
        {
          "state": "Degraded",
          "args": ["--mode", "reduced"],
          "env": { "NEXIGEN_COLLECT_SCOPE": "essential" }
        }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 5. Least privilege, RT priority, resource groups, trusted platform

Ребёнок сбрасывается на непривилегированный аккаунт, resource group с бюджетом
cgroup и политика доверия, требующая дайджестов исполняемых файлов.

```json
{
  "version": 1,
  "suite_id": "hardened",
  "run_dir": "/var/run/nexigen/hardened",
  "artifacts_path": "/var/log/nexigen/hardened",
  "resource_groups": [
    {
      "name": "bounded",
      "cpu_quota_us": 50000,
      "cpu_period_us": 100000,
      "memory_max_mb": 512,
      "memory_limit_mb": 1024
    }
  ],
  "trusted_platform": { "require_executable_digest": true, "require_non_root": true },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "uid": 1000,
      "gid": 1000,
      "resource_group": "bounded",
      "executable_digest": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
      "allow_rt_priority": false,
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

### 6. Целостность настроек + гейт базы времени

Suite проверяет файлы настроек и ставит гейт старта на базу времени.

```json
{
  "version": 1,
  "suite_id": "integrity",
  "run_dir": "/var/run/nexigen/integrity",
  "artifacts_path": "/var/log/nexigen/integrity",
  "settings_digests": [
    { "path": "/etc/nexigen/metrics.json", "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef" }
  ],
  "time_base": { "process": "nexigen-chronod" },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "telemetry",
      "instance": "1",
      "command": "/opt/nexigen/telemetry",
      "function_group": "app",
      "startup_configs": [
        { "state": "Running", "args": [] }
      ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

Когда `time_base.process` задан, а `time_base.segment` пуст, сегмент по
умолчанию равен `/nexigen-timebase-<suite_id>`; suite ставит гейт на
опубликованную базу демона времени, прежде чем считать приложение готовым.

---

## Карта кода

| Забота | Файл |
|---|---|
| Структуры манифеста | `include/nexigen/exec/suite/suite_manifest.hpp`, `app_spec.hpp`, `state_dependent_startup_config.hpp`, `execution_dependency.hpp`, `process_type.hpp`, `impact_on_app_suite_operability.hpp` |
| Подобъекты платформы / целостности | `include/nexigen/exec/control/platform_controls.hpp`, `settings_digest.hpp` |
| Загрузка + валидация + JSON | `src/exec/suite/suite_manifest.cpp` |
| Реальный демо-манифест | `examples/suite/run_suite_demo.sh` |
