# Заход 07 — nexigen-sm observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** рассмотреть один инфраструктурный компонент — `nexigen-sm`:
публикацию `SmMetrics`, аудит-лог/логи, метрики, трассы, профиль и spool/replay
при опциональном `recd`.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md` … `explorations/06-chronod-observability.md`.
- `openspec list --json`: активных change нет.
- Входные решения заходов 02–06: COM-only инфраструктура; RootFG-демоны
  получают `--app-id` (SM01) и `--telemetry-settings` (suite-level профиль);
  `sm` стартует после `chronod`, `recd` опционален; spool/heartbeat
  `RecorderStatus` (500 ms, TTL 2 s), replay порциями и дедупликация `recd`
  по `(publisher_id, sequence)`; общий adapter/hook для стандартных
  `Iceoryx2Logger`/`Iceoryx2MetricSink`; трассы T1 — спанов у инфраструктурных
  демонов в v1 нет.

## Что проверено

- `tools/nexigen-sm/main.cpp`: `--config <sm.json>` (`SmManifest`),
  `--config-sha256`, `--audit-log` (default `/tmp/nexigen-sm-audit.log`),
  `--app-name`; `--app-id`/`--telemetry-settings` пока нет. Readiness в EM —
  через `RootLifecycleClient`/`ApplicationStateReporter` (`--app-name`/
  `NEXIGEN_APP_NAME`).
- `configure_realtime`: `mlockall(MCL_CURRENT|MCL_FUTURE)` best-effort warning,
  опциональный RT pin (`EASY_SM_RT_CPU_MASK`/`--priority`) и `SCHED_FIFO`
  основного потока; вызывается до создания `TransitionAudit` и транспорта.
- `TransitionAudit`
  (`include/nexigen/sm/transition_audit.hpp`,
  `src/sm/transition_audit.cpp`):
  - SPSC ring на 1024 записи, `record()` wait-free O(1), при переполнении
    `dropped_`;
  - worker `WorkerThread` с `effective_thread_spec(audit_thread, bg_thread)`
    пишет plain-text строки
    `<timestamp_ns> <group> <old>-><new> by <requester>: <result>`;
  - счётчики `recorded()`/`dropped()` есть, но не публикуются; при ошибке
    открытия файла worker продолжает работать, файл молча недоступен;
  - default `/tmp/nexigen-sm-audit.log` — вне suite-артефактов;
  - `serve_one_request` пишет запись на каждый TriggerIn-запрос; финальные
    исходы `drive_pending` (EM-ошибки/таймауты/форс в SafeState/Off) отдельными
    audit-записями сейчас не фиксируются (расхождение со спекой
    `sm/telemetry` «final transition»).
- `SmMetrics`: 5 атомарных полей (`last_transition_duration_us`,
  `arbitration_latency_us`, `rejected_requests_total`,
  `emergency_transitions_total`, `transition_timeouts_total`). Обновляются на
  арбитражном пути, но **никуда не публикуются**. `metrics_flush_interval_ms`
  (default 1000) сейчас фактически период WaitSet-тика/health-checkpoint, а не
  публикации метрик — расхождение со спекой `sm/telemetry` (background
  thread/publish).
- Логи: только `stderr`/`stdout` (`cannot open config`, `manifest rejected`,
  `audit thread not started`, `node creation failed`, `waitset creation
  failed`, `state publication failed`, `interval attach failed`, `LSM runtime
  creation failed`, `EM lifecycle unavailable`, `ready`/`stopping`).
- Control-plane: `Nexigen/SM/Health` (`CheckpointEmitter`, id 1 каждые
  `metrics_flush_interval_ms`) — PHM liveness; StatePublication/TriggerIn/
  EM StateCommand/Recovery — control-plane, не observability-события.
- `SmManifest`: группы, приоритеты, `metrics_flush_interval_ms`,
  `startup_timeout_ms`, `bg_thread`, `audit_thread`, `state_machines`; полей
  spool/telemetry пока нет.
- `run_loop` ждёт WaitSet с таймаутом 200 ms; tick guard задаётся
  `metrics_flush_interval_ms` (при 0 — 100 ms). При интервалах меньше 200 ms
  фактическая гранулярность публикации ограничена таймаутом ожидания.

## Зафиксированные решения

### 1. Аудит-лог и логи (вариант A)

- Сохраняется durable `sm-audit.log` (wait-free ring + worker
  `TransitionAudit`); default path — `<instance_dir>/sm-audit.log` при
  наличии `NEXIGEN_INSTANCE_DIR`, иначе прежний
  `/tmp/nexigen-sm-audit.log`; явный `--audit-log` имеет приоритет.
- Каждый `TransitionRecord` дополнительно зеркалируется стандартным
  `LogFrame` (`app_id = SM01`, компактное сообщение
  `event=transition group=... old=... new=... requester=... result=...`) через
  low-level logging sink из suite-профиля + общий spool/replay (как у
  `chronod`/`exec`). Из-за `LogFrame::payload` 211 байт сообщение компактно
  усекается; полные имена/поля остаются в durable audit-файле.
- `audit.dropped()` и ошибки открытия/записи файла отражаются в метрике
  `sm.audit_dropped_total` и warning-логе; переполнение ring не блокирует
  арбитраж.
- До инициализации логгера ошибки — `OBS-BOOT` в `stderr`; после — лог-поток/
  spool. Добавляются lifecycle/деградационные события: `sm_started`,
  `sm_stopping`, `em_lifecycle_unavailable`, `audit_open_failed`,
  `telemetry_mirror_degraded`, `telemetry_replay_completed`.
- `TransitionAudit` расширяется финальными исходами из `drive_pending`
  (EM-ошибки, таймауты, форс в SafeState/Off), чтобы audit покрывал «final
  transition» по спеке `sm/telemetry`.

### 2. Метрики `sm`

Meter `sm`/`1.0.0` через low-level `metrics::MetricProvider`/
`Iceoryx2MetricSink` из suite-профиля `metrics.json`; синхронный harvest/
publish на tick с `metrics_flush_interval_ms` (без нового RT-потока).

Существующие поля `SmMetrics`:

- `sm.last_transition_duration_us` — Gauge (последнее значение);
- `sm.arbitration_latency_us` — Gauge;
- `sm.rejected_requests_total` — Counter;
- `sm.emergency_transitions_total` — Counter;
- `sm.transition_timeouts_total` — Counter.

Новые агрегатные счётчики/self-observability:

- `sm.transition_requests_total` — Counter (каждый TriggerIn-запрос/
  audit-запись);
- `sm.transition_failures_total` — Counter (не-Success исходы:
  `RejectedByPriority`, `RejectedByUpdate`, `InvalidGraph`, `Timeout`,
  `ActionFailed`);
- `sm.audit_dropped_total` — Counter из `TransitionAudit::dropped()`;
- `sm.telemetry_mirror_failures_total`,
  `sm.telemetry_spool_dropped_total`,
  `sm.telemetry_replay_records_total`.

### 3. Трассы, события и control-plane

- **T1 — спанов у `sm` в v1 нет**; `tracing.json` не используется.
- Отдельный `Events`-поток `sm` в v1 не вводится: audit-запись относится к
  `logging`-контуру (плюс durable audit file), не к `Events`-датасету.
- `Nexigen/SM/Health` (`CheckpointEmitter`/`EventNotifier`) и каналы
  StatePublication/TriggerIn/EM StateCommand/Recovery остаются
  control-plane и не дублируются в observability-потоки (аналог
  `ProcessLifecycleEvent` у `exec`).
- Если позже понадобится типизированный audit в `Events`, он идёт только
  через `EventProducer<T>` + `EventHeader` + `SchemaAnnouncer` (контракт
  захода 04), без `Publisher` + `EventNotifier`.

### 4. Spool, профиль и runtime

- `sm` остаётся COM-only, получает `--app-id SM01` и
  `--telemetry-settings <suite-profile>`, сохраняет `--config`,
  `--audit-log`, `--app-name`; модуль `sm` остаётся telemetry-free,
  телеметрия подключается в executable/адаптере без `app::TelemetryCore`.
- В `SmManifest` добавляются опциональные `telemetry_spool_path` (пусто →
  `<instance_dir>/telemetry-spool`) и `telemetry_spool_max_bytes`
  (default 16 MiB) с JSON round-trip/валидацией/диагностикой; формат spool,
  heartbeat `RecorderStatus`, replay порциями и дедупликация — по заходам
  03–06.
- Telemetry runtime (логгер/метрики/spool) инициализируется до
  `configure_realtime`/`mlockall`/RT-пиннинга либо worker'ам явно задаётся
  `bg_thread`/background affinity, чтобы они не унаследовали RT-ядро и
  попали в `MCL_CURRENT`; `mlockall` failure остаётся non-fatal warning.
- Для логов/метрик используется общий platform telemetry adapter/spool из
  заходов 05–06 (включая перехват сырых кадров/`TransportHeader` у
  стандартных `Iceoryx2Logger`/`Iceoryx2MetricSink`).

### 5. Согласованность и обновляемые спеки/тесты

- Граница «лог vs `Events`» и исключение control-plane каналов из контракта
  `Events` должны быть явно записаны в OpenSpec change.
- `sm/manifest` обновляется полями spool; `sm/telemetry` — метриками,
  Gauges/Counter, синхронной публикацией на tick, расширением audit final
  outcomes и деградационными счётчиками.
- Обновляются тесты default audit path (`--audit-log`/env), поля `SmManifest`,
  поведение `metrics_flush_interval_ms` и таймаут WaitSet 200 ms (либо
  документируется минимальная гранулярность публикации).

## Открытые вопросы (за пределами захода 07)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/device) и границы HW-наблюдаемости.
- Состав метрик/трасс `nexigen-phmd` и нормализация `PHM SecurityEvent`.
- Механика общего spool-адаптера для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (chronod/exec/sm) — деталь дизайна OpenSpec change.

## Следующий шаг

Заход 08 — последний платформенный компонент по согласованной
последовательности: `nexigen-phmd` (fault log, `SecurityEvent` и перевод на
`EventProducer`/run-scoped `Events` с `SchemaAnnouncer`, метрики/трассы).
