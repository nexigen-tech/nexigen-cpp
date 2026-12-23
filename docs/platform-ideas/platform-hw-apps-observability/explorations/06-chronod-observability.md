# Заход 06 — nexigen-chronod observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** рассмотреть один инфраструктурный компонент — `nexigen-chronod`:
состав логов/метрик/трасс, интеграцию spool/replay, вопрос отдельной
`.nxrec`-сессии `record_session_path` и согласование с поздней привязкой time
base в `recd`.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md` … `explorations/05-exec-observability.md`.
- `openspec list --json`: активных change нет.
- Входные решения заходов 02–05: COM-only инфраструктура; `chronod` — COM-only,
  получает `--app-id` (CHRN), `--telemetry-settings` (suite-level профиль),
  автоматический `--segment` из `time_base.segment`; собственный `--settings`
  остаётся `TimeBaseDaemonConfig`; `chronod` не использует
  `app::TelemetryCore` (циклический bootstrap time base), модуль `chrono`
  остаётся telemetry-free; `recd` после готовности делает позднюю привязку к
  time base через `TimeBaseReader` + `TimeBaseSessionBridge`; spool `chronod`
  и heartbeat `RecorderStatus` — по контрактам заходов 03–04; `nexigen-hub`
  исключён.

## Что проверено

- `tools/nexigen-chronod/main.cpp`: CLI `--settings`/`--segment`/`--history`/
  `--once`; демон напрямую использует `nexigen::chrono`, создаёт
  `TimeBaseSegment` (POSIX shared memory), `TimeBasePublisher`,
  `TimeBaseHistoryWriter` (`chrono.jsonl`), при `record_session_path` —
  отдельную `SessionWriter`-сессию `session_id="chronod"` и
  `TimeBaseSessionBridge`. Диагностика — только `stderr`/`stdout`.
- `TimeBasePublisher` публикует `TimeBaseBlock` каждые `publish_interval`
  (100 ms по умолчанию) под seqlock; блок содержит `status`, `sync_mode`,
  `domain_count`, `service_flags`, `generation`, `boot_token`,
  `utc_offset_ns`, `utc_unc_ns`, `heartbeat_ns`, `rows[]`, `last_snapshot`.
  Доступны `status()`, `sync_mode()`, `generation()`, `device_count()`,
  `missing_domain_count()`; массив строк читается из `TimeBaseBlock` через
  `TimeBaseReader`/сегмент.
- `TimeBaseStatus`: `NotReady`, `Ready`, `Degraded`, `Lost` (строки
  `not_ready`, `ready`, `degraded`, `lost`).
- `SyncMode`: `Standalone`, `PtpSynced`, `Holdover` (строки `standalone`,
  `ptp_synced`, `holdover`).
- `TimeBaseHistoryWriter::append` возвращает `bool`; внутри writer'а счётчиков
  `entries`/`failures` нет, publisher не отдаёт результат `append` наружу;
  для метрик истории нужен счётчик-обёртка `HistorySink` в `chronod` или
  небольшие telemetry-free счётчики в writer'е/публикаторе.
- `chrono::Provider` (для `TimeBaseClient`/снапшотов приложений) имеет
  счётчики `calibration_failed`/`acquire_exhausted`/`snapshot_failed`, но
  `chronod` как издатель time base его не использует; собственных метрик у
  `chronod` нет.
- `apply_daemon_runtime` применяет RT thread spec к основному потоку и делает
  `mlockall`; history/device/segment создаются до этого. Worker-потоки
  telemetry должны создаваться до `apply_daemon_runtime` (иначе они
  унаследуют RT-affinity основного потока и могут не попасть в locked set при
  `mlockall`), либо им нужно явно задать background affinity; `mlockall`
  failure остаётся non-fatal warning.
- `tools/nexigen-chronod/smoke_test.sh` сейчас проверяет отдельную сессию
  `chronod` (экспорт `TimeBase`/`TimeSnapshot`); `cli_test.sh`, `docs/architecture.md`,
  `docs/recorder.md`, `docs/articles/chrono.md` также упоминают
  `record_session_path`.
- `logging::Iceoryx2Logger` и `metrics::Iceoryx2MetricSink` сейчас сами
  создают `TransportHeader`/`publisher_id`/`sequence` и не имеют готового хука
  для перехвата сырых кадров перед публикацией; spool/replay требует общего
  адаптера/хука (этот же шов нужен и `exec`).

## Зафиксированные решения

### 1. Отдельная `.nxrec`-сессия `chronod` убирается

- `chronod` больше не создаёт `SessionWriter` и не использует
  `TimeBaseSessionBridge` для отдельной сессии `session_id="chronod"`.
- `chrono.jsonl` остаётся durable-историей коэффициентов time base.
- Общую `.nxrec`-сессию пишет `recd` через позднюю привязку (`TimeBaseReader` +
  `TimeBaseSessionBridge`); запись `TimeBase`/`TimeSnapshot` остаётся в
  `recorder`, а не в `chronod`.
- `record_session_path` в `TimeBaseDaemonConfig` помечается deprecated и
  игнорируется с однократным warning (или удаляется в OpenSpec change);
  обновляются `smoke_test.sh`, `cli_test.sh`, `docs/architecture.md`,
  `docs/recorder.md`, `docs/articles/chrono.md` и связанные спеки.

### 2. Полный каталог метрик `chronod`

Meter `chronod`/`1.0.0`, низкокардинальные имена без имён доменов; запись
через low-level `metrics::MetricProvider`/`Iceoryx2MetricSink` из
suite-level `metrics.json` (`sink` iceoryx2, zero-interval сбор на publish-тике
или холодном фоне, без обязательного отдельного RT-потока):

- `chronod.publish_total` — счётчик успешных публикаций поколений;
- `chronod.clock_read_failures_total` — счётчик пропущенных тиков из-за ошибки
  `Timestamp::now()`;
- `chronod.publish_latency_ns` — гистограмма длительности `publish()`;
- `chronod.time_base_status` — state gauge (`NotReady`/`Ready`/`Degraded`/`Lost`);
- `chronod.sync_mode` — state gauge (`Standalone`/`PtpSynced`/`Holdover`);
- `chronod.domains_bound` — gauge числа привязанных доменов (дополнительно
  может использоваться `domains_total`/`domains_missing`);
- `chronod.domain_bind_failures_total` — счётчик неудачных bind/absent
  доменов;
- `chronod.domain_uncertainty_ns` — гистограмма/максимум uncertainty по строкам
  `TimeBaseBlock`/`TimeBaseHistoryEntry`;
- `chronod.history_entries_total` и `chronod.history_write_failures_total` —
  счётчики через обёртку `HistorySink` в `chronod` (или telemetry-free
  счётчики в `TimeBaseHistoryWriter`/`TimeBasePublisher`);
- `chronod.telemetry_mirror_failures_total`,
  `chronod.telemetry_spool_dropped_total`,
  `chronod.telemetry_replay_records_total` — для mirror/replay.

Для `domain_uncertainty_ns` допускается чтение опубликованного блока через
`TimeBaseReader`/сегмент либо read-only accessor в `chrono` без телеметрии.
Для истории нужен явный счётчик-обёртка или расширение writer'а; это
фиксируется в OpenSpec change.

### 3. Трассы и события

- **T1 — спанов у `chronod` в v1 нет** (явное «none»): демон cold-path/RT-цикл
  публикации time base, request-scoped операций нет; `TracerProvider` worker и
  дополнительные RT/fork-нюансы не добавляются. `tracing.json` профиля для
  `chronod` игнорируется.
- Отдельный типизированный `Events`-поток `chronod` в v1 не вводится; статус и
  история time base уже публикуются в `TimeBaseBlock`/`chrono.jsonl`, логи — в
  `Log`. Будущие типизированные события — через `EventProducer<T>` +
  `EventHeader` + `SchemaAnnouncer` по контракту pass 04.

### 4. Логи

Логи пишутся через low-level logging sink из `logging.json` (app_id `CHRN`,
run-scoped `Log`) + spool/replay; до инициализации логгера — `OBS-BOOT` в
`stderr`. Каталог событий (edge/cold path, не каждый tick):

- жизненный цикл: `time_base_started`, `time_base_stopped`,
  `time_base_degraded`, `time_base_recovered`;
- домены/калибровка: `domain_bind_failed`, `domain_degraded`/`domain_absent`,
  `domain_locked`, `domain_holdover`, `domain_free_run`, `sync_mode_changed`;
- хранилище/история: `history_open_failed`, `history_write_failed`;
- runtime: `mlockall_failed`, `thread_spec_failed`, `segment_create_failed`;
- телеметрия: `telemetry_mirror_degraded` (один раз на эпизод),
  `telemetry_replay_completed records=...`,
  `telemetry_spool_overflow dropped=...`.

`chrono.jsonl` и общая сессия `recd` не дублируют `LogFrame`; отдельный файл
логов для `chronod` не заводится.

### 5. Spool, replay и runtime

- В `TimeBaseDaemonConfig` добавляются `telemetry_spool_path` (пусто →
  `<instance_dir>/telemetry-spool`) и `telemetry_spool_max_bytes` (default
  16 MiB).
- Формат spool, лимиты, кольцевое переполнение, heartbeat `RecorderStatus`
  (500 ms, TTL 2 s), replay по `spool_seq`, дедупликация `recd` по
  `(publisher_id, sequence)` — по решениям заходов 03–04. Replay — порциями в
  publish-цикле; новые записи во время replay пишутся в spool; live после
  опустошения; пропал heartbeat — снова spool.
- Нужен общий адаптер/хук между стандартными `Iceoryx2Logger`/
  `Iceoryx2MetricSink` и spool (перехват сырых кадров и `TransportHeader`,
  публикация только при доступном `recd`/через replay); тот же шов
  используется `exec` — фиксируется в OpenSpec change.
- Telemetry (логгер, metric provider/sink, spool) инициализируется до
  `apply_daemon_runtime`/`mlockall`, чтобы worker-стеки/буферы попали в
  `MCL_CURRENT` и не унаследовали RT-affinity основного потока; либо worker'ам
  явно задаётся background affinity. `mlockall` failure остаётся non-fatal.
- `chronod` остаётся COM-only executable: `--app-id`, `--telemetry-settings
  <suite-profile>`, `--segment` (генерируется EM), собственные `--settings`
  (`TimeBaseDaemonConfig`), `--history`, `--once`. Модуль `chrono` остаётся
  telemetry-free.
- В `--once` (smoke) telemetry/spool не поднимаются; публикуется одно
  поколение и пишется `chrono.jsonl`.

## Открытые вопросы (за пределами захода 06)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/device) и границы HW-наблюдаемости.
- Состав метрик/трасс `nexigen-sm` и `nexigen-phmd`, нормализация
  `PHM SecurityEvent`.
- Механика общего spool-адаптера для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (chronod/exec) — деталь дизайна OpenSpec change.

## Следующий шаг

Заход 07 — следующий компонент по согласованной последовательности:
`nexigen-sm` (публикация `SmMetrics`, audit-лог, переходы/события). Затем
`nexigen-phmd`.
