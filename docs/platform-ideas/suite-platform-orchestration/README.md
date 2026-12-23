# Suite platform orchestration

**Статус:** `implemented`

**OpenSpec change:**
[`openspec/changes/archive/2026-12-23-suite-platform-orchestration/`](../../../openspec/changes/archive/2026-12-23-suite-platform-orchestration/proposal.md)

## Постановка задачи

Для suite-платформы нужен единый AUTOSAR-подобный профиль запуска и
телеметрии:

1. **Настройки sink'ов.** Тип sink'а выбирается в коде приложения
   compile-time политикой (`Iceoryx2Policy`, `FilePolicy`, `ConsolePolicy`,
   `NullPolicy`), но текущие файлы настроек смешивают общие параметры
   провайдера и поля файлового sink'а. `logging.json` содержит файловые
   `log_root_directory`/`max_file_size_bytes` на верхнем уровне, а
   `metrics.json`/`tracing.json` — один файловый `sink`; в tracing
   rate-limit'ы продублированы на уровне провайдера и sink'а. Нужна
   типизированная схема: общие параметры провайдера на верхнем уровне,
   sink-специфичные параметры — во вложенных секциях `sinks.<kind>`.
2. **Основной sink — iceoryx2, запись — recorder.** Логи, метрики, трассы и
   данные должны публиковаться через iceoryx2 и записываться `nexigen-recd` в
   одну сессию. Типовой suite-профиль не должен генерировать file sink и
   файловые телеметрические потоки; file sink остаётся опциональным для
   локальной отладки.
3. **Инфраструктурные демоны — процессы RootFG.** `nexigen-exec` должен
   запускать `nexigen-chronod`, `nexigen-recd`, `nexigen-sm`, `nexigen-phmd`
   как обычные процессы `apps[]`, привязанные к `RootFG`, с зависимостями
   запуска:
   - `chronod` — первым;
   - `recd` — только после успешного запуска `chronod`;
   - `sm` и `phmd` — только после успешного запуска `recd`;
   - прикладные Function Groups не стартуют, пока вся инфраструктура не
     успешно запущена (`RootFG == Run`).
4. **Зависимости запуска Function Groups.** Нужно уметь декларативно
   привязывать запуск целой группы к состоянию другой группы:
   - `rt-simulation` стартует только при `RootFG == Run`;
   - `verify-rt-simulation-result` стартует только при переходе
     `rt-simulation` в `Shutdown` (после подтверждения EM).
   Это уровень State Management (SM): guards `start_requires` и
   post-transition действия `on_state`, а не process-level зависимости EM.

## Что уже выяснено о текущем коде

- `nexigen-exec` сейчас запускает только `manifest.apps`; `chronod`, `logd`,
  `metricsd`, `traced`, `recd` в примерах стартуют вручную из shell-скриптов,
  а `nexigen-chronod` в примерах вообще не запускается.
- `Iceoryx2Policy` жёстко задаёт `nexigen/metrics/stream` и
  `nexigen/trace/stream`, что не совпадает с run-scoped именами recorder;
  `Iceoryx2MetricSinkConfig`/`Iceoryx2TraceSinkConfig` при этом уже умеют
  `run_scoped_service`.
- `StateClient::launch_ready_apps` в COM-пути проверяет только состояние
  процесса-зависимости и не применяет time-base gate; gate есть только в
  legacy-пути suite supervisor.
- `start_suite_apps` в COM-пути ставит в `pending_states` начальные состояния
  **всех** Function Groups сразу, обходя гейт `RootFG == Run`, который сейчас
  реализован только в `StateManager` у SM.
- `nexigen-recd` не отчитывается о готовности в EM; `chronod` не имеет
  readiness-репортера (COM-free), поэтому его готовность должна проверяться
  через time-base gate.
- В рабочем дереве уже есть незавершённый (не заархивированный) change
  `unify-suite-settings-snapshot` с шестифайловым snapshot настроек; новая
  доработка должна строиться поверх него.

## Принятые решения

- **Схема настроек:** вложенные типизированные секции `sinks` в существующих
  `logging.json`/`metrics.json`/`tracing.json`; суффиксы полей и отдельные
  файлы на каждый sink отклонены как целевое решение. Legacy-поля и старый
  `sink` объект принимаются как deprecated-алиасы.
- **Основной профиль:** `sinks.iceoryx2` основной; `sinks.file` опционален и
  в типовом профиле отсутствует; `Console`/`Null` — тесты и примеры.
- **Модель процессов:** платформенные демоны — обычные `apps[]` в `RootFG`,
  без отдельной секции `daemons[]`; зависимости между ними — существующие
  `startup_configs[].dependencies` внутри одной группы. RootFG-процессы не
  получают прикладные `--settings`/`--app-id`/`--app-name`.
- **Межгрупповые зависимости:** только в `SmManifest`/SM:
  `FunctionGroup.start_requires` (guards) и `LightweightStateMachineConfig.on_state`
  (действия после подтверждения EM). EM остаётся исполнителем процессов
  внутри одной Function Group и дополнительно enforced инвариант `RootFG:Run`
  для прикладных групп.
- **Готовность:** `chronod` — time-base gate; `recd` — readiness-репорт после
  создания сессии, подписок и `WaitSet`; `sm`/`phmd` уже умеют
  `--app-name`/`ApplicationStateReporter`.

## Открытые вопросы

- Генерировать ли аргументы `nexigen-recd` (`--session-root`, `--run-id`) из
  манифеста или оставить в `startup_configs[].args`?
- Как задавать `session_root`, retention и rotation recorder'а в
  suite-профиле?
- Поведение `verify-rt-simulation-result` при глобальном shutdown, если она
  ещё выполняется.
- Точный порядок согласования с активным change
  `unify-suite-settings-snapshot`.

## Артефакты этой идеи

- [`reasoning.md`](reasoning.md) — подробные результаты рассуждений,
  альтернативы и найденные несоответствия в коде.
- [`explorations/01-initial-analysis.md`](explorations/01-initial-analysis.md) —
  протокол первого захода (первичная проработка идеи).
- [`sequence.md`](sequence.md) — последовательность запуска, переходов
  состояний и остановки.
- [`examples/suite.json`](examples/suite.json) — целевой манифест suite с
  RootFG-инфраструктурой, `rt-simulation` и `verify-rt-simulation-result`.
- [`examples/sm.json`](examples/sm.json) — целевой конфиг State Manager с
  `start_requires` и `on_state` (поля `start_requires`/`on_state` пока не
  реализованы в текущем `nexigen-sm`; это схема из OpenSpec change).
- [`examples/logging.json`](examples/logging.json),
  [`examples/metrics.json`](examples/metrics.json),
  [`examples/tracing.json`](examples/tracing.json) — примеры вложенных
  sink-секций с `sinks.iceoryx2` (целевая схема из OpenSpec change; текущие
  загрузчики ещё читают плоские поля/`sink`).

## Следующий шаг

- Реализация по задачам архивного OpenSpec change
  [`suite-platform-orchestration`](../../../openspec/changes/archive/2026-12-23-suite-platform-orchestration/tasks.md)
  завершена (change в архиве).
- Следующие заходы проработки (по мере уточнения открытых вопросов) —
  добавлять в `explorations/NN-<topic>.md`, не перезаписывая прошлые.
- При уточнении/повторном открытии идеи обновлять статус и ссылки в `README.md`
  идеи и в индексе.
