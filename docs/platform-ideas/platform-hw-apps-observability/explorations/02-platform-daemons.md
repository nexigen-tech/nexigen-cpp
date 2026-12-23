# Заход 02 — platform daemons observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** исследовать наблюдаемость платформенных демонов
(`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`,
`nexigen-phmd`) и выбрать модель их подключения к общей телеметрии,
совместимую с порядком запуска, границами модулей и контрактом `recd`.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md`.
- `openspec list --json`: активных change нет.
- Граница рассмотрения: `nexigen-hub` **исключён** из анализа по решению
  пользователя — планируется его глобальная переработка; текущие файловые
  потоки и ограничения hub не задают требований к модели платформенной
  наблюдаемости.
- Проверялись: `tools/nexigen-{exec,sm,phmd,chronod,recd,metricsd,traced,logd}`,
  `src/{exec,sm,phm,chrono,recorder,app}`, `include/nexigen/{exec,sm,phm,chrono,recorder,app,core,com}`,
  `docs/agents/architecture-rules.md`, `tools/CMakeLists.txt`,
  `docs/exec-suite.md`, `docs/exec-manifest.md`, `docs/architecture.md`,
  `quality/test-matrix.tsv`; спеки `exec/logging`, `sm/telemetry`, `sm/manifest`,
  `phm/health-channel`, `phm/recovery`, `chrono/time-base`,
  `recorder/telemetry-capture`, `metrics/metrics-daemon`,
  `logging/log-daemon`, `tracing/trace-daemon`;
  `docs/platform-ideas/suite-platform-orchestration/examples/suite.json`.

## Что проверено

- **`nexigen-exec`:** пишет `execution_manager.jsonl` через
  `logging::FileLogger` (`src/exec/control/execution_manager_logging.cpp`);
  метрики публикует через COM-free интерфейс `ExecutionManagerMetricSink`
  (`include/nexigen/exec/control/execution_manager_metric_sink.hpp`) и
  COM-адаптер с `app_id = "EXEC"` (`execution_manager_metric_sink_com.cpp`);
  логов/трасс в run-scoped iceoryx2 потоках нет. Сам `nexigen-exec` не задаёт
  себе `NEXIGEN_RUN_ID`, run_id передаётся в metric sink явно.
- **`nexigen-sm`:** audit-лог пишется отдельным plain-text файлом
  (`src/sm/transition_audit.cpp`); `SmMetrics` — атомарные счётчики
  (`include/nexigen/sm/sm_metrics.hpp`), но в `run_loop`
  (`tools/nexigen-sm/main.cpp`) не публикуются; тик
  `metrics_flush_interval_ms` используется для обработки запросов и
  health-checkpoint. Это расходится со спекой `sm/telemetry` о периодической
  публикации метрик.
- **`nexigen-phmd`:** fault log — текст с CRC-32C и монотонной
  последовательностью (`src/phm/fault_storage.cpp`); `SecurityEvent`
  публикуется через `com::Publisher` + `EventNotifier` на
  `Nexigen/PHM/Security`/`Nexigen/PHM/SecurityEvent`, не через
  `EventHeader`/`EventProducer` и не в run-scoped сервисе; своих метрик и трасс
  нет.
- **`nexigen-chronod`:** намеренно не использует `app::TelemetryCore`;
  публикует time-base в shared memory, историю в `chrono.jsonl`, при
  `record_session_path` открывает отдельную `.nxrec`-сессию `chronod` через
  `recorder::TimeBaseSessionBridge`; диагностика — `stderr`.
- **`nexigen-recd`:** пишет одну `.nxrec`-сессию из run-scoped iceoryx2
  `Log`/`Metrics`/`Tracing`/`Events`; `app_id` берётся из кадров,
  каналы — `(app_id, stream)`. `recd` создаёт сессию по `--session-root` и
  `--run-id`, читает `BootIdentity` и пишет `TimeSync` через
  `chrono::sample_utc_offset()`. `TimeBaseClient`/`append_time_base`/
  `append_time_snapshot` в `recd` **не подключены**; `StorageSettings`/
  `session.json::time_base_epoch` фиксируется при создании сессии.
- **RootFG-идентичность и настройки:** в `suite.json` платформенные демоны
  имеют `app_id` (`CHRN`, `RECD`, `SM01`, `PHMD`), но по контракту
  RootFG-процессы получают только явные `args`/`env` и `NEXIGEN_*`
  (`NEXIGEN_RUN_ID`, `NEXIGEN_APP_NAME`, `NEXIGEN_INSTANCE_ID`,
  `NEXIGEN_INSTANCE_DIR`); автоматические `--settings`, `--app-id`,
  `--app-name` и app-снимок настроек им не передаются
  (`docs/exec-suite.md`, ветка `is_root_function_group` в
  `src/exec/control/execution_manager.cpp`).
- **Сборка и layering:** `nexigen-chronod` сейчас безусловная COM-free цель
  (`tools/CMakeLists.txt`, линкует `nexigen_chrono` + `nexigen_recorder`), а
  `nexigen-recd` и остальные COM-демоны собираются внутри
  `if(NEXIGEN_ENABLE_COM)`. В `quality/test-matrix.tsv` восемь ячеек:
  `debug/release/tsan/asan × nocom/com`. Правила
  `docs/agents/architecture-rules.md`: `chrono` rank 2 не может включать
  `logging`/`metrics`/`tracing` rank 3; `recorder` не линкует COM.
- **`TelemetryCore` и time base:** `TelemetryCore::initialize` вызывает
  `attach_time_base` до создания логгера/метрик (`build_time_and_logging` в
  `include/nexigen/app/detail/telemetry_core_impl.hpp`, `src/app/telemetry_core.cpp`);
  следовательно, `chronod` не может использовать `TelemetryCore` как
  издатель time base.

## Найденные факты и разрывы

1. Платформенные демоны используют разные каналы: `exec` — файл + частично
   метрики; `sm` — файл + непublished-метрики; `phmd` — файл + отдельные
   события; `chronod` — shared memory + файл/отдельная сессия; `recd` —
   единственный общий потоковый writer.
2. В общей `.nxrec`-сессии нет телеметрии платформенных демонов: нет их
   логов, метрик, трасс и диагностик.
3. `chronod` стартует раньше `recd` по прежнему порядку зависимостей, поэтому
   даже при появлении sink'а ранние записи `chronod` не попадали бы в `recd`.
4. При старте `recd` до `chronod` сессия открывается без time base; в `recd`
   нет поздней привязки/записи `TimeBase`/`TimeSnapshot`, а
   `session.json::time_base_epoch` фиксируется заранее.
5. `exec` существует до `recd`; его ранняя телеметрия физически не может идти
   через `recd`.
6. RootFG-демоны не получают `app_id` из `suite.json` и не имеют общего
   telemetry-профиля настроек.
7. `SmMetrics` не публикуются, `PHM SecurityEvent` не вписан в
   `EventHeader`/run-scoped контур, трасс/спанов у платформенных демонов нет.
8. `nexigen-chronod` как COM-free цель не мог бы безусловно использовать
   iceoryx2-синки; это отдельный источник условности в сборке и коде.

## Обсуждённые варианты

### Все продюсеры пишут в `recd`

Рассмотрены два режима жизни `recd`:

- **per-suite `RootFG`-процесс** — один writer на сессию suite; EM запускает
  его первым. Достаточно для выбранного порядка, не требует мультисессионности
  и control-интерфейса. Ранний `exec` до старта `recd` остаётся на файле.
- **системный always-on `recd`** — решает захват событий до старта suite и
  переживание рестартов, но требует мультисессионного состояния, control-
  интерфейса `EM -> recd` (`start_session`/`stop_session`, валидация прав и
  лимитов), собственной наблюдаемости daemon'а. Для выбранной модели не
  требуется.

### Убрать COM-free у инфраструктурных компонентов

- Даёт `chronod`/`exec` безусловный доступ к COM/iceoryx2-синкам и `recd`,
  убирает двухрежимные fallback-ветки платформенной телеметрии.
- Не решает bootstrap `chronod`/time base, fail-open при недоступном `recd`,
  раннюю телеметрию `exec`, конфигурацию RootFG и недостающие сигналы SM/PHM.
- Требует отдельного решения по масштабу: касается инфраструктурных
  компонентов; полная правка COM-free матрицы/правил проекта — отдельный
  вопрос (см. открытые вопросы).

### Отдельный platform telemetry-сервис / `app::TelemetryCore` для всех

Отвергнуто: дублирует `recd`/`metricsd`/`traced`, нарушает layering, а
`TelemetryCore` для `chronod` создаёт циклический bootstrap через
`attach_time_base`.

## Зафиксированные решения

1. **Отказ от COM-free для инфраструктурных компонентов.** Платформенные
   демоны (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`,
   `nexigen-phmd`) рассматриваются как COM-компоненты; отдельные COM-free
   варианты/fallback-ветки для их телеметрии не проектируются. `nexigen-chronod`
   может безусловно использовать COM/iceoryx2-синки. Модульные границы при
   этом сохраняются: `chrono` остаётся telemetry-free, телеметрия `chronod`
   подключается на уровне executable/адаптера, без `app::TelemetryCore`.
2. **Новый порядок запуска:**
   `nexigen-exec --launch--> recd -> chronod -> sm -> phmd -> apps[]`.
   `recd` — per-suite `RootFG`-процесс, запускается первым и должен отчитать
   готовность до старта `chronod`; `chronod` зависит от `recd:running`;
   `sm` и `phmd` — от `chronod:running`; приложения стартуют после
   `RootFG:Run`.
3. **Поздняя привязка time base в `recd`.** `recd` открывает сессию до
   появления `chronod` (MonotonicRaw + boot identity), затем после публикации
   time base подключается к нему и записывает `TimeBase`/`TimeSnapshot` в ту же
   сессию; вопрос фиксации `session.json::time_base_epoch` решается в рамках
   этой привязки. Отдельная сессия `chronod` (`record_session_path`) требует
   отдельного решения о сохранении/устранении дублирования.
4. **Телеметрия `exec`: файл + дублирование в `recd`.** Ранняя телеметрия
   `exec` до старта `recd` остаётся в `execution_manager.jsonl`; после запуска
   `recd` она дополнительно дублируется в `recd` (live-mirror в run-scoped
   потоки). Файл остаётся durable-каналом, в том числе для диагностики сбоя
   самого `recd`.
5. **Все продюсеры пишут в общие run-scoped потоки `recd`:** `exec`,
   `chronod`, `sm`, `phmd` и приложения suite-профиля (через
   `Iceoryx2Policy`) публикуют стандартные кадры/события, которые записывает
   `recd`. `metricsd`/`traced`/`export` остаются отдельными потребителями.
6. **Граница рассмотрения:** `nexigen-hub` исключён; его будущая переработка
   не задаёт ограничений на формат/потоки платформенной наблюдаемости.

## Открытые вопросы

- Масштаб отказа от COM-free: только инфраструктурные компоненты или полное
  удаление COM-free ячеек/веток из `quality/test-matrix.tsv`, правил и CI?
- Поведение `chronod` при недоступном/неготовом `recd`: жёсткая зависимость
  (time base не стартует) или fail-open (time base работает, телеметрия
  деградирует/пишется локально)?
- Нужно ли после запуска `recd` досылать/реплеить в него ранние записи из
  `execution_manager.jsonl`, или дублируются только новые записи после
  готовности `recd`?
- Как `exec` передаёт RootFG-демонам `app_id` (`CHRN`/`RECD`/`SM01`/`PHMD`),
  telemetry-настройки и параметры `recd` (`--run-id`, `--session-root`,
  retention, enabled streams)?
- Точный механизм поздней привязки `recd` к time base: прямой
  `TimeBaseClient::attach` в `recd` + `append_time_base`/`append_time_snapshot`
  или отдельный поток `TimeBasePayload` от `chronod`; как обновлять
  `time_base_epoch` в манифесте сессии.
- Сохранять ли отдельную `.nxrec`-сессию `chronod` (`record_session_path`) или
  считать основной общую сессию `recd`.
- Как нормализовать `PHM SecurityEvent` (EventHeader/run-scoped event service
  или лог/диагностика), кто владелец метрик `SM`/`PHM` и нужны ли платформенным
  демонам трассы/спаны.
- Канал наблюдаемости самого `recd` (его старт/ошибки/рестарты не могут идти
  через его собственный вход).

## Следующий шаг

Заход 03: зафиксировать контракт конфигурации/идентичности платформенных
демонов (что генерирует EM, что приходит через env/args, что в daemon-конфигах)
и механику поздней привязки time base в `recd`; после этого можно оформлять
OpenSpec change (Promote) по выбранной модели.
