# Заход 08 — nexigen-phmd observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** рассмотреть последний платформенный компонент —
`nexigen-phmd`: fault log/логи, `SecurityEvent` и перевод на
`EventProducer`/run-scoped `Events` с `SchemaAnnouncer`, метрики, spool/replay
при опциональном `recd` и согласование с заходами 02–07.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md` …
  `explorations/07-sm-observability.md`.
- `openspec list --json`: активных change нет.
- Входные решения заходов 02–07: COM-only инфраструктура; RootFG-демоны
  получают `--app-id` (PHMD) и `--telemetry-settings` (suite-level профиль);
  `phmd` стартует после `sm`; `recd` опционален; spool/heartbeat
  `RecorderStatus` (500 ms, TTL 2 s), replay порциями и дедупликация `recd`
  по `(publisher_id, sequence)`; общий adapter/hook для стандартных
  `Iceoryx2Logger`/`Iceoryx2MetricSink`; трассы T1 — спанов у инфраструктурных
  демонов в v1 нет; `sm` использует durable audit-файл + зеркало `LogFrame`
  (`sm-audit.log` → `<instance_dir>/sm-audit.log`), `SmManifest` spool-поля
  `telemetry_spool_path`/`telemetry_spool_max_bytes` (16 MiB), telemetry
  инициализируется до `configure_realtime`/RT-пиннинга или с `bg_thread`.

## Что проверено

- `tools/nexigen-phmd/main.cpp`: CLI `--manifest <phm.json>`
  (`PhmManifest`), `--manifest-sha256`, `--core`, `--priority`, `--fault-log`
  (default `/tmp/nexigen-phmd-faults.log`), `--app-name`, `--verify-fault-log`
  (офлайн-скан); `--app-id`/`--telemetry-settings` пока нет.
  Readiness в EM — через `ApplicationStateReporter` (`--app-name`/
  `NEXIGEN_APP_NAME`).
- `configure_realtime`: pin (`core_mask`) + `SCHED_FIFO`; `mlockall` здесь не
  вызывается; вызывается до открытия транспорта/`FaultStorage`.
- `FaultStorage` (`include/nexigen/phm/fault_storage.hpp`,
  `src/phm/fault_storage.cpp`):
  - SPSC ring на 1024 записи, `record()` wait-free; worker `WorkerThread` с
    `effective_thread_spec(fault_storage_thread, bg_thread)`;
  - plain-text строки `<kind> <process_index> <checkpoint_id> <timestamp_ns>
    <seq> <crc32c>`; `--verify-fault-log` классифицирует intact/corrupted/
    truncated/legacy;
  - счётчики `recorded()`/`dropped()` не публикуются; ошибка открытия файла
    не фатальна и молча теряет персистенцию; default path вне suite-артефактов;
  - `FaultRecord`: `FaultKind` (`AliveFailure`/`LogicalFailure`/
    `DeadlineFailure`/`UnknownGroup`), `process_index`, `checkpoint_id`,
    `timestamp_ns`.
- `SecurityEvent` (`include/nexigen/phm/security_event.hpp`,
  `security_event_kind.hpp`): `kind` (`ClaimRejected`), `process[bounded]`,
  `pid`, `uid`; `core::concepts::Message`. Сейчас публикуется через
  `com::Publisher<SecurityEvent>` на `Nexigen/PHM/Security` + `EventNotifier`
  `Nexigen/PHM/SecurityEvent` — не `EventProducer`/`EventHeader`, не
  run-scoped и без `SchemaAnnouncer` (расхождение с event-контрактом захода
  04).
- Логи: только `stderr`/`stdout` (`manifest invalid`, `configure_realtime`
  errors, `node/waitset creation failed`, `claim channel unavailable`,
  `cannot open watchdog device`, `recovery rejected/not acknowledged ->
  watchdog`, `process expired -> recovery dispatched`, `fault storage thread
  not started`, `watchdog device=...`, `supervising N process(es)`,
  `stopping`, вывод `--verify-fault-log`). Своего лог-потока/метрик/трасс нет.
- Control-plane: `Nexigen/PHM/Claim` + `Nexigen/PHM/ClaimEvent`,
  `RecoveryClient`/EM StateCommand, `ExecutionState`-подписки, watchdog
  device — не observability-события.
- По заходам 03–07 `phmd` — COM-only, получает `--app-id PHMD` и
  `--telemetry-settings`; `PhmManifest` пока без spool-полей; `phm` модуль
  остаётся telemetry-free.

## Зафиксированные решения

### 1. Fault log и логи (единообразно с `sm`/`exec`)

- Сохраняется durable `phmd-faults.log` с CRC/sequence/verify; default path —
  **`<instance_dir>/phmd-faults.log`** при наличии `NEXIGEN_INSTANCE_DIR`,
  иначе прежний `/tmp/nexigen-phmd-faults.log`; явный `--fault-log` имеет
  приоритет; `--verify-fault-log` остаётся офлайн-режимом без telemetry.
- Каждый `FaultRecord` дополнительно зеркалируется стандартным `LogFrame`
  (`app_id = PHMD`, компактное
  `event=fault kind=... process_index=... checkpoint_id=... timestamp_ns=...`)
  через low-level logging-профиль из suite-профиля + общий spool/replay;
  durable fault-файл остаётся первичным.
- `faults.dropped()`/ошибки открытия/записи файла отражаются warning-логом и
  метриками (`phmd.faults_dropped_total`,
  `phmd.fault_log_write_failures_total`); ошибка open больше не молчит.
- До инициализации логгера — `OBS-BOOT` в `stderr`; после — `Log`/spool.
  Lifecycle/деградационные события: `phmd_started`, `phmd_stopping`,
  `manifest_rejected`, `process_expired`, `recovery_dispatched`,
  `recovery_rejected`, `recovery_ack_timeout`, `watchdog_triggered`,
  `watchdog_device_unavailable`, `fault_log_open_failed`,
  `security_event_publish_failed`, `telemetry_mirror_degraded`,
  `telemetry_replay_completed`.

### 2. `SecurityEvent` → `EventProducer` + `SchemaAnnouncer`

- `com::Publisher<SecurityEvent>` + `EventNotifier` на
  `Nexigen/PHM/Security*` заменяются на `com::EventProducer<SecurityEvent>` на
  run-scoped `Nexigen/<run_id>/Events` с `EventHeader` и обязательным
  `com::SchemaAnnouncer` на `Nexigen/<run_id>/Schema` до первого события
  (контракт захода 04).
- Добавляется публичный helper/заголовок descriptor'а `SecurityEvent` в `phm`
  (например `security_event_schema.hpp`) с `nexigen.pod.v1` (или `jsonschema`)
  описанием полей `kind`/`process`/`pid`/`uid`, CRC и полным набором
  conversion/format/mandates 9–11; `recd` записывает schema-bearing
  `ComPayload`, `nexigen-export` декодирует поля.
- Канонический `event_code` для PHM security event фиксируется в OpenSpec
  change; `SecurityEventKind::ClaimRejected` остаётся в payload.
- Legacy-сервисы `Nexigen/PHM/Security*` больше не владельцы события; один
  владелец — `phmd` (`EventProducer`); обновляются `phm/identity`, тесты
  `identity_test.sh`/smoke и доки.
- **При недоступном `recd` (единообразно с `sm`/`exec`, вариант S1):**
  дополнительно пишется warning-лог `event=security_event kind=... process=...
  pid=... uid=...` через logging-профиль + spool/replay; отдельный event-spool
  (S2) не вводим, потерю SecurityEvent (S3) не принимаем. Типизированное
  событие идёт в `Events`, warning-log — durable/воспроизводимый след того же
  владельца (`phmd`).

### 3. Метрики `phmd` (полный каталог)

Meter `phmd`/`1.0.0`, low-cardinality, через low-level
`metrics::MetricProvider`/`Iceoryx2MetricSink` из suite-профиля
`metrics.json`; синхронный harvest/publish на alive tick (`min_cycle_ms` /
WaitSet tick), без нового RT-потока:

- `phmd.supervision_ticks_total` — Counter;
- `phmd.processes_supervised`, `phmd.processes_expired` — Gauge;
- `phmd.checkpoints_accepted_total`, `phmd.checkpoint_rejections_total` —
  Counter;
- `phmd.faults_total` — Counter; per-kind:
  `phmd.faults_alive_total`, `phmd.faults_logical_total`,
  `phmd.faults_deadline_total`, `phmd.faults_unknown_group_total`;
- `phmd.faults_dropped_total`, `phmd.fault_log_write_failures_total` —
  Counter;
- `phmd.recovery_dispatches_total`, `phmd.recovery_failures_total`,
  `phmd.recovery_rejected_total`, `phmd.recovery_ack_timeouts_total` — Counter;
- `phmd.watchdog_feeds_total`, `phmd.watchdog_triggers_total` — Counter;
- `phmd.security_events_total`, `phmd.security_event_publish_failures_total` —
  Counter;
- `phmd.telemetry_mirror_failures_total`,
  `phmd.telemetry_spool_dropped_total`,
  `phmd.telemetry_replay_records_total` — Counter.

### 4. Spool, профиль, runtime и трассы

- В `PhmManifest` добавляются те же опциональные поля, что в `SmManifest`:
  `telemetry_spool_path` (пусто → `<instance_dir>/telemetry-spool`) и
  `telemetry_spool_max_bytes` (default 16 MiB) с JSON round-trip/валидацией/
  диагностикой; формат spool, heartbeat `RecorderStatus`, replay порциями и
  дедупликация `recd` — по заходам 03–04.
- Telemetry runtime (логгер, metrics provider/sink, spool, `EventProducer`,
  `SchemaAnnouncer` с его worker-потоком) инициализируется **до**
  `configure_realtime`/RT-пиннинга (`SCHED_FIFO`/core pin) либо worker'ам явно
  задаётся `bg_thread`/background affinity; `FaultStorage` сохраняет
  `effective_thread_spec(fault_storage_thread, bg_thread)`.
  `configure_realtime` failure остаётся фатальным как сейчас; `mlockall` в
  `phmd` сейчас не вызывается (если появится — те же требования к
  `MCL_CURRENT`).
- `phmd` — COM-only, получает `--app-id PHMD`, `--telemetry-settings
  <suite-profile>`, сохраняет `--manifest`, `--fault-log`, `--app-name`,
  `--core`, `--priority`; без `app::TelemetryCore`; модуль `phm` остаётся
  telemetry-free.
- **Трассы:** T1 — спанов у `phmd` в v1 нет; `tracing.json` не используется.
- **Events/control-plane:** `Events`-поток `phmd` — только `SecurityEvent`
  (`EventProducer` + `SchemaAnnouncer`); fault-журнал относится к
  `logging`-контуру. `Claim`/`ClaimEvent`, recovery/ack, EM StateCommand,
  `ExecutionState`-подписки и watchdog device остаются control-plane и не
  дублируются в observability-потоки.
- `--verify-fault-log` — офлайн-режим без telemetry/spool.

### 5. Обновляемые спеки/доки/тесты

- `phm/recovery` (fault storage/log mirror, счётчики), `phm/identity`
  (SecurityEvent через EventProducer/SchemaAnnouncer, legacy удалён),
  `phm/manifest` (spool-поля), при необходимости новый/расширенный
  observability-раздел `phm`;
- `tools/nexigen-phmd/identity_test.sh` и другие тесты/доки, упоминающие
  `Nexigen/PHM/Security*`, default fault path и watchdog/verify вывод.

## Открытые вопросы (за пределами захода 08)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/app_id/pid/device) и границы HW-наблюдаемости.
- Механика общего spool-адаптера для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (chronod/exec/sm/phmd) — деталь дизайна OpenSpec
  change.
- Точные `SecurityEvent` schema descriptor/event_code, реализация fork-safety
  `CompositeLogger`, пороги replay-порций — в OpenSpec change.

## Следующий шаг

Все пять инфраструктурных компонентов (`recd`, `exec`, `chronod`, `sm`,
`phmd`) разобраны. Дальше — заход 09 по оставшимся широким вопросам
(корреляция/HW-границы/владельцы сводных сигналов) либо переход к Promote
платформенной части в OpenSpec change.
