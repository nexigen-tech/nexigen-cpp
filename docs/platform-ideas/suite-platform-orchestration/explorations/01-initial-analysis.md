# Заход 01 — первичная проработка идеи

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** разобрать текущее состояние настроек телеметрии, запуска
инфраструктурных демонов и зависимостей Function Groups; выбрать целевую
схему sink-настроек, модель RootFG-процессов и способ выражения межгрупповых
зависимостей; зафиксировать целевые примеры манифестов и определить разрывы в
коде.

## Контекст и вход

- Исходная постановка: один suite, два приложения, все параметры запуска и их
  описания со ссылками на исходники.
- Далее обсуждены: настройки приложений (`settings_path`, snapshot-файлы),
  несоответствие файловых полей в logging/metrics/tracing, основной sink
  iceoryx2 + `nexigen-recd`, запуск демонов через `nexigen-exec`, модель
  AUTOSAR Adaptive Platform (`MachineFG`/`RootFG`) и зависимости запуска
  Function Groups.
- Проверялись исходники и документация: `src/exec`, `include/nexigen/exec`,
  `src/sm`, `include/nexigen/sm`, `include/nexigen/{logging,metrics,tracing}`,
  `include/nexigen/app/policies`, `tools/nexigen-recd`,
  `docs/exec-suite.md`, `docs/architecture.md`, архивы `openspec/changes`,
  исторический входной архив `initial_spec` (файл
  example_of_system_manifest.yaml; удалён из рабочего дерева в change
  `sync-stale-docs`, восстановим из Git history и зафиксирован в ADR 0125).
- В рабочем дереве обнаружен незавершённый (не заархивированный) change
  `unify-suite-settings-snapshot` с шестифайловым snapshot настроек.

## Что проверено

- `logging::LoggerOptions` смешивает общие поля и файловые
  `log_root_directory`/`max_file_size_bytes`; `logging_document` пишет `sink`,
  который загрузчик логирования не читает.
- `metrics::Settings` и `tracing::Settings` жёстко типизируют `sink` как
  файловый конфиг; в tracing одноимённые `max_spans_per_window`/`window_ns`
  есть и у провайдера, и у файлового sink'а.
- `Iceoryx2Policy` жёстко задаёт `nexigen/metrics/stream` и
  `nexigen/trace/stream`, тогда как recorder работает с
  `Nexigen/<run_id>/{Log,Metrics,Tracing}` и unscoped-дефолтами
  `Nexigen/{Log,Metrics,Tracing}/nexigen`.
- `nexigen-exec` сейчас запускает только `manifest.apps`; демоны в примерах
  стартуют вручную из shell-скриптов, `nexigen-chronod` в примерах не
  запускается.
- В COM-пути `StateClient::launch_ready_apps` нет time-base gate; gate есть
  только в legacy-пути suite supervisor.
- `start_suite_apps` ставит в очередь начальные состояния всех Function
  Groups сразу, а гейт `RootFG == Run` реализован только в `StateManager` SM.
- `nexigen-recd` не отчитывается о готовности; `chronod` COM-free и не имеет
  readiness-репортера.
- В `SmManifest`/LSM нет `start_requires` и post-transition действий; текущие
  `actions` перехода выполняются до смены состояния и подтверждения EM.
- В архиве `machinefg-as-em-function-group` привязка реальных платформенных
  демонов отложена; в design `introduce-platformfg-process-model` корневая
  группа уже описана как владелец платформенного фундамента.

## Рассмотренные варианты и решения

### Настройки sink'ов

- **Суффиксы полей** (`max_file_size_bytes_for_file_sink`): отвергнуто как
  целевое решение (плоский namespace, дублирование для env/docs, не
  выражает вложенные конфиги и несколько sink'ов); допустимо только как
  временный алиас.
- **Отдельные файлы на sink**: отвергнуто для текущего масштаба (много файлов
  на приложение, усложнение `settings_path`, snapshot'ов и composite);
  оставлено возможным для больших плагинных конфигураций.
- **Вложенные типизированные секции `sinks.<kind>` в существующих файлах** —
  выбрано: общие параметры провайдера наверху, `sinks.iceoryx2` основной,
  `sinks.file` опциональный; legacy-алиасы с диагностикой.

### Модель запуска инфраструктуры

- **Отдельная секция `daemons[]`** — отвергнуто: AUTOSAR-модель и уже
  заложенный `RootFG` используют обычные процессы.
- **Демоны как `apps[]` с `function_group: "RootFG"`** — выбрано:
  `chronod` → `recd` → `sm`/`phmd` через `startup_configs[].dependencies`;
  `RootFG`-процессы не получают прикладные `--settings`/`--app-id`/`--app-name`;
  `RootFG:Startup` подтверждается только после готовности инфраструктуры;
  прикладные группы не стартуют до `RootFG:Run`.

### Зависимости Function Groups

- **Process-level зависимости EM между группами** — отвергнуто: валидация
  требует одну группу и одно состояние, это дублировало бы политику SM.
- **SM guards + post-transition actions** — выбрано:
  `FunctionGroup.start_requires` для статических условий
  (`rt-simulation` требует `RootFG:Run`) и `on_state` действия после
  подтверждения EM (`verify-rt-simulation-result` запускается при переходе
  `rt-simulation` в `Shutdown`). Текущие LSM actions выполняются до
  подтверждения EM, поэтому для `on_state` нужна отдельная семантика.

### Основной профиль телеметрии

- iceoryx2 — основной sink для логов/метрик/трасс; данные пишет
  `nexigen-recd` в одну сессию.
- file sink исключён из типового suite-профиля (остаётся опциональным для
  локальной отладки); EM не генерирует file-sink поля и не предсоздаёт
  `app.jsonl`/`metrics.jsonl`/`traces.jsonl` в типовом профиле.

## Открытые вопросы

- Генерировать ли аргументы `nexigen-recd` (`--session-root`, `--run-id`) из
  манифеста или оставить в `startup_configs[].args`?
- Как задавать `session_root`, retention и rotation recorder'а в
  suite-профиле?
- Поведение `verify-rt-simulation-result` при глобальном shutdown, если она
  ещё выполняется.
- Точный порядок согласования с `unify-suite-settings-snapshot`: новая
  доработка строится на его шестифайловом snapshot'е.

## Следующий шаг

- Идея и целевые примеры зафиксированы в
  `docs/platform-ideas/suite-platform-orchestration/`.
- Создан OpenSpec change `suite-platform-orchestration` (на момент захода —
  статус `proposed`; позже реализован и заархивирован как
  `openspec/changes/archive/2026-12-23-suite-platform-orchestration`).
- Следующие заходы — по мере реализации/уточнения открытых вопросов; статус
  идеи обновлён на `implemented` после архивирования change.
