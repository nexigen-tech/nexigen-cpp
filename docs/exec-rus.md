# Менеджер исполнения: супервизия набора приложений

`nexigen::exec` — это **Execution Manager (EM, менеджер исполнения)**, front-end
процесс *исполнения suite*. Он запускает, отслеживает, перезапускает,
останавливает и отчитывается о координированном наборе приложений nexigen
(о **Suite**), описанном одним декларативным JSON-манифестом. Бинарь —
`nexigen-exec` (в части тулинга также `nexigen-em`).

Статья описывает namespace целиком: двухпроцессную архитектуру, манифест,
модель процессов, жизненный цикл экземпляра, семантику супервизии,
Function Groups и состояние, политику рестарта, платформенные ограничения,
а также гарантии целостности и наблюдаемости.

---

## Задача: координированный набор процессов

Развёртывание nexigen — это не один бинарь, а набор real-time приложений
(база времени, менеджер состояний, монитор здоровья, прикладные процессы),
которые должны стартовать в порядке зависимостей, жить вместе и чисто
останавливаться. Вручную этим не управляют, а наивный shell-скрипт не умеет
перезапускать один упавший процесс, не разбираясь, «он упал или мы его
остановили», с переработкой PID и раздельными логами попыток.

Менеджер исполнения превращает это в декларативный контракт: опишите набор
в манифесте — и менеджер запустит, отсупервизирует и отчитается о нём.

---

## Два процесса: front-end и supervisor

Ключевое решение — разделение на **front-end**, принимающий команды, и
**detached supervisor**, владеющий детьми.

```cpp
// include/nexigen/exec/control/execution_manager.hpp
class ExecutionManager {
public:
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s = 0);
    [[nodiscard]] core::Status start_suite(const SuiteManifest& manifest, std::string& suite_dir_out);
    [[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
    [[nodiscard]] core::Status status(std::string_view instance_dir, std::string& state) noexcept;
};
```

`start` форкает detached supervisor, ждёт только пока pid ребёнка запишется в
`resource.json`, и возвращается — ребёнок продолжает работать. `start_suite`
делает то же для целого suite и возвращается, когда появится `suite.json`.
`stop` и `status` адресуют экземпляр **через его директорию, никогда — через
внутрипроцессное состояние**.

Последний пункт — несущий инвариант: `ExecutionManager` **stateless между
процессами**. Два вызова `nexigen-exec` (в двух разных процессах) координируют
один экземпляр исключительно через файлы на диске, а не через разделяемую
память или демона. Файлы на диске и есть источник истины.

```cpp
// include/nexigen/exec/suite/detail/suite_supervisor.hpp
void run_suite_supervisor(const SuiteManifest& manifest, const std::string& suite_dir,
                          int report_fd);
```

Супервизор крутит цикл опроса раз в 100 мс: сканирует живость детей, таймеры
рестарта, готовность зависимостей и файл запроса остановки, применяет
политику влияния и рестарта и в конце пишет `suite-state.json` и
`suite-exit.json`. Это только cold path — он форкает и сигналит процессы, но
никогда не исполняется в тике приложения, на producer, snapshot или в
callback стока.

---

## Манифест: декларируй, а не скриптуй

Suite описывается в манифесте. Здесь важен *suite manifest* — собственный
документ менеджера исполнения.

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct SuiteManifest {
    std::uint32_t version{0};
    std::string suite_id{};
    std::string execution_manager_name{};
    std::string run_id{};
    std::string run_dir{};
    std::string settings_path{};
    std::string artifacts_path{};
    std::optional<core::LogLevel> log_level{};
    std::uint32_t suite_restart_attempts{0};
    std::uint64_t suite_restart_delay_s{5};
    // ... resource groups, trusted platform, settings digests, cgroup root ...
    std::vector<FunctionGroupConfig> function_groups{};
    std::vector<AppSpec> apps{};
};
```

Каждое приложение — это один `AppSpec`:

```cpp
// include/nexigen/exec/instance/app_spec.hpp
struct AppSpec {
    std::string app{};                 // имя приложения
    std::string instance{};            // id экземпляра
    std::string command{};             // исполняемый файл + как его запускать
    std::string function_group{};      // Function Group, к которой относится
    std::vector<StateDependentStartupConfig> startup_configs{};
    runtime::CpuSet cpus{};               // запрос аффинности
    std::uint64_t idle_timeout_s{0};
    ImpactOnAppSuiteOperability impact{ImpactOnAppSuiteOperability::Degrade};
    ProcessType type{ProcessType::Daemon};
    bool reporting{true};
    // ... settings_path, log_level, resource_group, digest, uid/gid ...
};
```

Манифест парсится **и валидируется до запуска любого процесса** — валидатор
отвергает неверную версию, пустой массив `apps`, дублирующиеся пары
`(app, instance)`, небезопасные идентификаторы, относительные корни, неверные
наборы CPU и неизвестные значения impact/log-level. Валидация чистая: без
I/O и без запусков, так что плохой манифест — это чистый `InvalidArgument`
ещё до того, как что-либо запустилось.

---

## Модель процессов: `daemon` против `oneshot`

Каждый процесс манифеста объявляет, как он завершается, повторяя AUTOSAR
Adaptive `terminationBehavior`.

```cpp
// include/nexigen/exec/process/process_type.hpp
enum class ProcessType : std::uint8_t {
    Daemon,  ///< Непрерывный процесс; работает всю привязанную фазу.
    Oneshot, ///< Транзиентный процесс; завершается сам, exit 0 — успех.
};
```

- **`daemon`** должен жить и отчитываться о готовности; если он завершается
  без запроса остановки — это отказ.
- **`oneshot`** должен завершиться сам, и выход с `0` — успех.

Флаг `reporting` выбирает контракт готовности: *reporting*-процесс обязан
вызвать `ReportExecutionState(Run)`, прежде чем считаться Running, — именно
так старт в порядке зависимостей ставит гейт на состоянии `Running`, а не на
опросе файлов. Не-reporting процесс входит в Running сразу после создания.

---

## Жизненный цикл экземпляра: одна директория, три файла

Каждый экземпляр приложения живёт в детерминированной раскладке директорий.

```
<instance_dir>/
  resource.json        # метаданные старта (пишутся до «запущен»)
  exit.json            # метаданные завершения (пишутся после reap)
  settings/            # сгенерированные абсолютные пути настроек для потоков
```

`resource.json` фиксирует идентичность старта и — критично — защиту от
переработки PID:

```cpp
// include/nexigen/exec/resource/resource_metadata.hpp
struct ResourceMetadata {
    std::string run_id{};
    std::string app_name{};
    std::string instance_id{};
    std::string instance_dir{};
    std::int32_t pid{0};
    std::int32_t ppid{0};
    std::string start_time_rfc3339{};
    std::uint64_t start_time_mono_ns{0};
    std::uint64_t proc_start_ticks{0};  // /proc/<pid>/stat starttime — якорь идентичности
};
```

`proc_start_ticks` — это `starttime` из Linux `/proc/<pid>/stat`, записанный,
пока менеджер ещё владел ребёнком. Поскольку переработанный pid получает
*новый* starttime, менеджер может отличить «это запущенный мной процесс» от
«это посторонний процесс, переиспользовавший pid». Это фундамент гейта
идентичности для stop/status.

`exit.json` фиксирует исход одного reaped-ребёнка:

```cpp
// include/nexigen/exec/process/exit_metadata.hpp
struct ExitMetadata {
    std::optional<std::int32_t> exit_code{};   // null, когда убит сигналом
    std::optional<std::int32_t> signal{};      // null при обычном выходе
    std::uint64_t uptime_s{0};
    TerminatedBy terminated_by{TerminatedBy::Unknown};
};
```

Оба файла пишутся **атомарно** (временный файл переименовывается на место),
поэтому конкурентный читатель видит либо предыдущий документ, либо полностью
новый — никогда «разорванную» запись.

---

## Супервизия: `start`, `stop`, `status`

**`start`** разбит на три фазы — validation, layout, launch — согласно спеке.
Он создаёт раскладку экземпляра, генерирует настройки, вызывает `setsid`,
затем `execvp`, чтобы ребёнок работал в новой сессии и группе процессов, и
пишет `resource.json` только после успешного exec-handshake. Неудачный exec
делает старт *видимо* неудачным: при отказе `resource.json` не пишется.

**`stop`** — последовательность «мягко, затем силой»:

```cpp
// include/nexigen/exec/control/execution_manager.hpp  (doc-комментарий)
// Шлёт SIGTERM группе процессов ребёнка, ждёт до `grace_s`, затем SIGKILL.
// Пишет/дополняет `exit.json` ... Якорь идентичности (`proc_start_ticks`)
// проверяется до любого сигнала: переработанный pid не сигналится, а
// экземпляр финализируется с `terminated_by: "unknown"`.
[[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
```

`stop` идемпотентен: экземпляр, у которого уже есть `exit.json`, не трогается,
и он не пошлёт сигнал переработанному pid.

**`status`** выводит жизненный цикл из файлов и `/proc`:

- `running` — pid ребёнка жив, и его живые start-ticks совпадают с якорем;
- `stopped` — менеджер остановил его намеренно;
- `exited` — он завершился сам;
- `unknown` — записи об этом экземпляре нет.

---

## Function Groups и состояние

Над супервизией одного процесса стоит модель состояний. **Function Group**
(функциональная группа) — это именованный набор приложений с набором
допустимых состояний. Два процесса делят этот словарь, но владеют разными
половинами:

- **State Manager (SM, менеджер состояний)** (`nexigen-sm`) владеет
  *арбитражем*: графами состояний, переходами и решением, в каком состоянии
  должна быть группа.
- **Execution Manager** владеет *исполнением*: отображением группы на её
  процессы и фактическим запуском/остановкой.

Приёмник на стороне EM — state client:

```cpp
// include/nexigen/exec/state/state_client.hpp
// Приёмник команд SetState от State Manager на стороне EM: request-response
// сервер на обычном канале плюс аварийный канал (`<channel>Emergency`),
// зарезервированный для PHM SafeState-команд, которые serve_once разбирает
// первыми — SafeState всегда опережает стоящие в очереди обычные переходы.
```

Собственное представление групп у EM — function-group registry, который
хранит, какие приложения привязаны к какой группе и текущее состояние группы.

Сама готовность сообщается приложением через клиент **application-state**, по
событийному паттерну iceoryx2, так что отчёт `Running` может гейтить
зависимость, а не опрашивать файлы.

EM также публикует **process lifecycle events** в монитор здоровья (PHM):

```cpp
// include/nexigen/exec/process/process_lifecycle.hpp
enum class ProcessLifecycleState : std::uint8_t {
    Running,     // готовность подтверждена (или отчёт не нужен)
    Terminating, // EM начал намеренную остановку
    Terminated,  // процесс был reaped
    Failed,      // бюджет рестарта исчерпан
};
```

Эти fixed-size POD позволяют PHM отличить «намеренную остановку» от «отказа
Alive», чтобы намеренная остановка не сообщалась как неисправность.

---

## Политика рестарта и влияния

Что происходит при аварийной смерти приложения — декларируется, а не
хардкодится. Значение `ImpactOnAppSuiteOperability` говорит, что аварийное
завершение одного приложения делает со suite:

- **`failure`** — перезапустить весь suite;
- **`degrade`** — повторить это приложение и пометить suite как деградированный;
- **`not_impact`** — повторить его и оставить состояние suite без изменений.

Манифест несёт общий бюджет рестарта (`suite_restart_attempts`), а каждый
запуск экземпляра — это новая **attempt** (попытка) со своей директорией
артефактов: рестарт начинает следующую попытку, а не дописывает предыдущую,
поэтому логи и потоки никогда не смешиваются между попытками.

---

## Платформенные ограничения и least privilege

Менеджер — не просто обёртка над `fork`/`exec`; он применяет платформенные
ограничения к каждому ребёнку до exec:

- членство в **cgroup v2** и **resource groups** (именованные лимиты);
- **аффинность CPU** (`AppSpec::cpus`);
- **сброс учётных данных** — `uid`/`gid` с `setgid`/`setuid`, `0` запрещён;
- **capabilities** — `CAP_SYS_NICE` по умолчанию убирается из bounding set
  ребёнка, а `allow_rt_priority: true` возвращает её (несовместимо с ненулевым
  `uid`, поскольку сброс снимает capability).

---

## Целостность

Два гейта целостности срабатывают до любого запуска:

1. **Проверка манифеста** — манифест можно загрузить против SHA-256-дайджеста,
   так что подделанный или устаревший манифест падает с `SecurityError` и
   ничего не запускает.
2. **Дайджесты настроек** — каждый перечисленный файл настроек проверяется
   против своего SHA-256 до старта любого приложения, а исполняемый файл может
   нести дайджест, сверяемый с политикой trusted platform.

---

## Ключевые инварианты

- **Только cold path** — каждый путь `nexigen::exec` это fork/wait/kill
  управляющего потока или JSON-файловый I/O; ничто из этого не исполняется в
  тике приложения, на producer, snapshot или в callback стока.
- **Stateless между процессами** — экземпляры адресуются через директорию;
  файлы — источник истины.
- **Детерминированная раскладка** — у каждого экземпляра, попытки и файла
  метаданных фиксированный, задокументированный путь.
- **Атомарные метаданные** — `resource.json` и `exit.json` пишутся через
  temp-then-rename, читатель никогда не видит «разорванный» документ.
- **Защита от переработки PID** — `proc_start_ticks` отличает «запущенный мной
  процесс» от «процесса, переиспользовавшего pid».

---

## Карта кода

| Забота | Заголовок / исходник |
|---|---|
| Управляющая поверхность супервизора | `include/nexigen/exec/control/execution_manager.hpp`, `src/exec/control/execution_manager.cpp` |
| Цикл супервизора suite | `include/nexigen/exec/suite/detail/suite_supervisor.hpp`, `src/exec/suite/suite_supervisor.cpp` |
| Манифест + спецификация приложения | `include/nexigen/exec/suite/suite_manifest.hpp`, `include/nexigen/exec/instance/app_spec.hpp` |
| Модель завершения процессов | `include/nexigen/exec/process/process_type.hpp` |
| Раскладка экземпляра + метаданные | `include/nexigen/exec/instance/instance_settings.hpp`, `resource_metadata.hpp`, `exit_metadata.hpp` |
| Приёмник состояний | `include/nexigen/exec/state/state_client.hpp` |
| Отображение Function Groups | `include/nexigen/exec/control/function_group_registry.hpp` |
| Lifecycle-события PHM | `include/nexigen/exec/process/process_lifecycle.hpp` |
| Идентичность запуска | `include/nexigen/app/run_identity.hpp` |
| Платформенные ограничения | `include/nexigen/exec/control/platform_controls.hpp`, `cgroup_budget.hpp`, `resource_metadata.hpp` |
