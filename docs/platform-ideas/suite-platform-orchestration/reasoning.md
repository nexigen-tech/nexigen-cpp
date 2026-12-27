# Результаты рассуждений

## 1. Проблема текущих настроек sink'ов

Тип sink'а в приложении выбирается compile-time политикой
(`Application<Policy>`: `FilePolicy`, `ConsolePolicy`, `NullPolicy`,
`Iceoryx2Policy`), но настройки подсистем устроены по-разному:

- `logging.json`: файловые `log_root_directory` и `max_file_size_bytes` лежат
  в общем `LoggerOptions` рядом с `initial_log_level`, ёмкостями,
  `worker_poll_interval_us` и `spam_protection`. `FilePolicy` их читает,
  `ConsolePolicy`/`Iceoryx2Policy`/`NullPolicy` игнорируют. Сгенерированный
  `logging.json` пишет объект `sink`, но загрузчик логирования его не читает —
  поле существует без семантики. У файлового логгера уже есть отдельный
  `FileLoggerConfig` с `base_dir` и `max_file_size_bytes`.
- `metrics.json`: `Settings::sink` жёстко типизирован как
  `JsonFileMetricSinkConfig`; `ConsoleMetricSink`/`Iceoryx2MetricSink` его
  игнорируют.
- `tracing.json`: `Settings::sink` — `JsonFileTraceSinkConfig`, но в
  `TracerProviderConfig` есть одноимённые `max_spans_per_window`/`window_ns`,
  и в `JsonFileTraceSinkConfig` они тоже есть. Непонятно, какой лимит за что
  отвечает.

Вывод: настройки провайдера знают о конкретном sink'е, а sink-специфичные
поля существуют и валидируются для политик, которые их не используют.

## 2. Выбор формы sink-настроек

Рассмотрены три варианта:

1. **Суффиксы полей** (`max_file_size_bytes_for_file_sink`).
   Быстрый, но плохой целевой вариант: плоский namespace разрастается,
   появляются суффиксы у env-переменных, не выражаются вложенные конфиги
   (`rotation`, `throttle`, транспортные параметры), несколько sink'ов и
   composite-политики. Годится только как временный алиас.
2. **Отдельные файлы под sink'и.**
   Логичнее суффиксов, но добавляет файлы на каждый sink, усложняет
   `AppSpec.settings_path` (он заменяет каталог, а не дополняет), генерацию
   snapshot'ов EM и композицию нескольких sink'ов. Оправдано для больших
   плагинных конфигураций, но избыточно для текущих встроенных sink'ов.
3. **Вложенные типизированные секции в существующих файлах подсистем** —
   выбранный вариант:

```json
{
  "provider_option": "...",
  "sinks": {
    "iceoryx2": { ... },
    "file": { ... }
  }
}
```

`sinks.iceoryx2` — основной профиль, `sinks.file` — опциональный. Типы и
загрузчики sink-настроек живут в модуле-владельце sink'а; политика читает
только свою секцию. Legacy-ключи и старый `sink` объект принимаются как
deprecated-алиасы с диагностикой, сериализация всегда пишет каноническую
вложенную форму.

## 3. Iceoryx2 как основной sink и recorder

Целевой профиль: приложения публикуют `LogFrame`/`MetricFrame`/`SpanFrame`
через `Iceoryx2Policy`, а `nexigen-recd` подписывается на сервисы и пишет одну
сессию `.nxrec`. File sink из типового suite-профиля убирается.

Найденные несоответствия:

- `Iceoryx2Policy` жёстко задаёт `nexigen/metrics/stream` и
  `nexigen/trace/stream`; `Iceoryx2MetricSinkConfig`/`Iceoryx2TraceSinkConfig`
  при этом уже используют `run_scoped_service(...)`, а recorder по умолчанию
  слушает `Nexigen/Metrics/nexigen`/`Nexigen/Tracing/nexigen` и при
  `--run-id` — `Nexigen/<run_id>/{Log,Metrics,Tracing}`. В результате
  run-scoped recorder не видит метрики/трейсы приложения.
- `Iceoryx2Policy` не читает настройки metrics/tracing и не применяет
  `sinks.iceoryx2` (`service_name`, throttle/buffer).
- `nexigen-recd` не отчитывается о готовности в EM; при `reporting: false` EM
  считает процесс Running сразу после fork, не дождавшись создания сессии и
  подписок.
- EM сейчас всегда добавляет прикладные `--settings`, `--app-id`,
  `--app-name`; строгие CLI демонов (`chronod`, `recd`) этого не ожидают.
- Типовой профиль не должен генерировать `sinks.file` и предсоздавать
  `app.jsonl`/`metrics.jsonl`/`traces.jsonl`; для iceoryx2-профиля остаются
  `stdout.log`/`stderr.log`, а телеметрия пишется recorder'ом.

## 4. Как это устроено в AUTOSAR Adaptive

В AUTOSAR Adaptive нет отдельной сущности «daemon» в списке EM:

- все процессы, включая платформенные сервисы (SM, PHM, UCM, time sync,
  логирование и т.д.), — обычные `Process` в Execution Manifest;
- EM запускает/останавливает процессы по состояниям Function Group;
- `MachineFG` — зарезервированная корневая Function Group для платформенного
  фундамента. EM владеет начальным `Off → Startup` и финальным `Off`, SM
  командует `Verify`/`Run`/`Shutdown`/`Restart`; прикладные группы не выходят
  из `Off`, пока `MachineFG` не в `Run`;
- `daemon`/`oneshot` — это `terminationBehavior` процесса, а не признак
  «инфраструктурный/прикладной»;
- готовность reporting-процесса передаётся через `ReportExecutionState(Run)`.

В nexigen это уже отражено: `MachineFG` переименован в `RootFG`, в design
`introduce-platformfg-process-model` корневая группа владеет платформенным
фундаментом (брокер, SM, PHM, EM, будущий DataRecorder), а в архиве
`machinefg-as-em-function-group` привязка реальных платформенных демонов
отложена до «platform manifest work». В историческом входном архиве
`initial_spec` (файл example_of_system_manifest.yaml; архив удалён из рабочего
дерева в change `sync-stale-docs`, восстановим из Git history и зафиксирован
в ADR 0125)
демоны уже описаны в общем списке процессов и привязаны к состояниям
`MachineState`.

Следствие: **не нужно добавлять `daemons[]`**. `chronod`, `recd`, `sm`, `phmd`
(и при необходимости `logd`/`metricsd`/`traced`) — обычные `apps[]` с
`function_group: "RootFG"`. `time_base.process: "chronod"` ссылается на
обычный app. `nexigen-exec` сам является супервизором и в `apps[]` не входит;
offline-утилиты (`nexigen-export`, viewers) — тоже.

## 5. Зависимости запуска инфраструктуры

Целевая цепочка внутри `RootFG:Startup`:

```text
chronod (без зависимостей)
  └─ recd           зависит от chronod:running (+ time-base gate)
       ├─ sm        зависит от recd:running
       └─ phmd      зависит от recd:running
```

Реализация:

- зависимости — существующие `startup_configs[].dependencies` внутри одной
  Function Group (валидация уже требует одну группу и одно состояние);
- одинаковые `startup_configs` для `Startup/Verify/Run/Shutdown`, чтобы
  `StateClient::stop_unneeded` не перезапускал процесс при смене состояния;
- `chronod` — `reporting: false`, его готовность проверяется через
  `time_base_ready(segment)`; это нужно добавить в COM-путь
  `StateClient::launch_ready_apps` (сейчас gate есть только в legacy
  `suite_supervisor::dependencies_ready`);
- `recd` — `reporting: true` + `ApplicationStateReporter` после создания
  сессии, подписок и `WaitSet`;
- `sm`/`phmd` уже умеют `--app-name`/readiness-репорт;
- `RootFG:Startup` подтверждается только после готовности всех RootFG-процессов;
  ошибка/таймаут инфраструктуры не допускает запуск прикладных групп;
- suite supervisor в COM-пути при наличии `RootFG` должен ставить в очередь
  только `RootFG:Startup` (сейчас `start_suite_apps` ставит все группы сразу),
  а `StateClient` должен отклонять не-off-like переходы не-RootFG групп до
  `RootFG:Run`;
- RootFG-процессы не получают автоматические `--settings`/`--app-id`/`--app-name`;
  им передаются явные `args`/`env` и reserved `NEXIGEN_*` identity-переменные.

## 6. Зависимости между Function Group (SM)

Межгрупповая зависимость — это не process-level `dependencies` EM, а политика
SM:

- `rt-simulation` стартует только при `RootFG == Run` — статический guard
  `FunctionGroup.start_requires: [{group: "RootFG", state: "Run"}]`;
- `verify-rt-simulation-result` стартует только при переходе `rt-simulation`
  в `Shutdown` — это guard `start_requires` на `rt-simulation:Shutdown` плюс
  **trigger после подтверждения EM** через `on_state` действие
  `RequestFunctionGroupState(verify-rt-simulation-result, Running)`.

Почему не в EM:

- EM управляет процессами в одном состоянии одной группы; межгрупповая
  оркестрация — ответственность SM (как в AUTOSAR);
- валидация EM сейчас прямо запрещает зависимости процессов между разными
  функциями-группами;
- `rootfg`-гейт для application-групп уже есть в `StateManager` (но не в
  `StateClient`/suite supervisor), и его нужно сохранить/продублировать как
  safety-инвариант.

Особенности:

- существующие `actions` LSM-перехода выполняются **до** смены состояния и до
  подтверждения EM; для строгого «после перехода в Shutdown» нужны
  post-transition/`on_state` действия после `StateResult::Success` (и не
  выполнять их при ошибке/таймауте);
- `RootFG` в `SmManifest` не перечисляется как обычная группа — он reserved и
  обслуживается `RootLifecycleClient`/`StateManager::root_fg_`;
- `verify-rt-simulation-result` стоит держать `application_group: true` с
  `Off` в начале, но нужно явно продумать, как её запуск во время `Shutdown`
  `rt-simulation` сочетается с глобальным `begin_shutdown()` (он принудительно
  уводит application-группы в `Off`).

## 7. Открытые вопросы и риски

- Нужно ли генерировать аргументы `nexigen-recd` (`--session-root`,
  `--run-id`) из манифеста или оставить их в `startup_configs[].args`?
- Как задавать `session_root` recorder'а и его retention/rotation в suite-профиле?
- Поведение `verify-rt-simulation-result` при глобальном shutdown, если она
  ещё выполняется.
- Согласование с активным change `unify-suite-settings-snapshot`: новая
  доработка строится на шестифайловом snapshot'е и не должна откатывать его
  поведение.
- После реализации — обновить примеры, документацию, Mermaid-схемы и статус
  идеи/OpenSpec change.
