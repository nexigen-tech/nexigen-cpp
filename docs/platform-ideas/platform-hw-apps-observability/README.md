# Platform&Hw&Apps Observability

**Статус:** `proposed`

**OpenSpec changes:**

- [`platform-daemon-observability`](../../../openspec/changes/archive/2026-12-24-platform-daemon-observability/proposal.md) — платформенная телеметрия демонов (заход 09, archived);
- [`run-scoped-platform-channels`](../../../openspec/changes/archive/2026-12-24-run-scoped-platform-channels/proposal.md) — prerequisite (archived): обязательный `run_id` и все каналы `Nexigen/<run_id>/...`;
- [`platform-status-snapshots`](../../../openspec/changes/archive/2026-12-24-platform-status-snapshots/proposal.md) — prerequisite (archived): статус-снимки, фаза приложения, PHM freshness/health, `SessionTail`, accounting cgroups;
- [`rootfg-daemon-runtime-placement`](../../../openspec/changes/archive/2026-12-24-rootfg-daemon-runtime-placement/proposal.md) — prerequisite (archived): единый runtime-контракт RootFG-демонов;
- [`retire-prometheus-exposition`](../../../openspec/changes/archive/2026-12-24-retire-prometheus-exposition/proposal.md) — prerequisite (archived): удаление Prometheus/OpenMetrics и HTTP-front из `metricsd` (визуализация только в платформе);
- [`metrics-observable-labels`](../../../openspec/changes/archive/2026-12-24-metrics-observable-labels/proposal.md) — breaking prerequisite (archived): bounded labels, `ObservableCounter`, gap/validity, `DescriptiveStatistics::last_value`, `.nxrec` v4/spool v2;
- [`nexigen-probe`](../../../openspec/changes/archive/2026-12-24-nexigen-probe/proposal.md) — опциональный привилегированный L2 probe (архивирован: `tools/probe-protocol`, placement/limits, терминальная интроспекция; выполняется до bridge);
- [`nexigen-metrics-bridge`](../../../openspec/changes/archive/2026-12-25-nexigen-metrics-bridge/proposal.md) — suite-managed unprivileged bridge L1/L2 → `MetricFrame` (единственный probe-клиент, выполняется до observer);
- [`logging-file-retention-placement`](../../../openspec/changes/logging-file-retention-placement/proposal.md) — prerequisite для observe (активен): retention файлов в `FileLogger`/`FileSink` и optional `worker_thread` в `FileLoggerConfig`/`ConsoleLoggerConfig`;
- [`nexigen-observe`](../../../openspec/changes/nexigen-observe/proposal.md) — read-only консоль наблюдаемости (L1/L2 через `Metrics`-подписку, без прямого probe-клиента), собственное логирование/UI-консоль и placement/limits.

## Постановка задачи

Нужна сквозная наблюдаемость всей системы nexigen — от платформы и аппаратуры
(HW, тайм-база, шины и датчики) до приложений — как единая управляемая модель,
а не набор разрозненных подсистем и локальных соглашений.

Идея охватывает:

- общий контракт наблюдаемости для трёх уровней: платформа, аппаратура (HW),
  приложения;
- единую идентификацию и корреляцию событий, метрик, трасс и диагностик между
  уровнями (включая привязку к run/session/app/устройству);
- границы владения телеметрией и правила встраивания на каждом уровне;
- эксплуатационные сценарии: сбор, запись, просмотр, диагностика деградаций и
  отказов на стыке «платформа ↔ HW ↔ приложение».

Границы идеи: не заменяет существующие контракты `logging`, `metrics`,
`tracing`, `diagnostics`, а определяет, как они складываются в общую
наблюдаемость системы. Платформенная часть (заходы 01–08) вынесена в
OpenSpec change; заход 10 спроектировал `nexigen-observe` и отдельные
prerequisite changes. HW L1/L2, приложения и сквозная корреляция остаются в
идее для следующих заходов.

`nexigen-hub` исключён из рассмотрения: планируется его глобальная переработка,
поэтому текущие файловые потоки и ограничения hub не задают требований к
модели наблюдаемости.

## Что выяснено в коде/спеках

- В проекте уже зафиксирован контракт встраивания телеметрии по модулям:
  [`docs/observability-embedding.md`](../../observability-embedding.md) — runtime
  владеет телеметрией, data-plane модули возвращают структурированные
  результаты; сценарии `OBS-BOOT`, `OBS-COLD`, `OBS-EDGE`, `OBS-HOT-ERR`,
  `OBS-HOT-MET`, `OBS-SUM`, `OBS-SNAP`, `OBS-SPAN`.
- Решение закреплено в
  [`docs/adr/0005-observability-embedding.md`](../../adr/0005-observability-embedding.md):
  четыре подсистемы `logging`, `metrics`, `tracing`, `diagnostics` с
  раздельными гарантиями и правилом «один владелец на событие».
- Приложения: `TelemetryCore` владеет логгером, метриками и трассировкой;
  `RunIdentity` (`NEXIGEN_RUN_ID`/`RUN_DIR`/`INSTANCE_ID`/`INSTANCE_DIR`)
  используется для путей и имён сервисов, но не попадает в wire-кадры;
  `LogFrame`/`MetricFrame`/`SpanFrame` несут `app_id` и `pid`; `LogFrame`
  `context_id` зарезервирован и равен `0`.
- `TraceHeader` (32 B) и `TraceContext` описаны в `tracing/trace-propagation`,
  но в общем транспорте не интегрированы: используются вручную только в
  примерах и тестах. `EventHeader` (80 B) несёт HW-происхождение времени
  (`domain_id`, `native_ticks`, `hardware_sequence`/`event_code`,
  `ingest_timestamp_ns`), но не содержит trace/span и `pid`.
- HW: `HardwareEvent<T>` и `EventHeader` сохраняют аппаратные метаданные; CAN и
  CANopen дают события/метрики/OBS-логи (`canopen.<bus>`); тайм-база публикует
  домены, статус и историю. Эти поверхности не сведены в единый HW-уровень.
  `DiagnosticSource` пока знает только `Chrono`/`Metrics`/`Tracing`.
- Платформенные демоны разобщены: `exec` пишет `execution_manager.jsonl` и
  публикует метрики с `app_id = EXEC`; `sm` пишет audit-файл, а `SmMetrics` не
  публикует в metrics-транспорт; `phmd` ведёт fault log и публикует
  `Nexigen/PHM/SecurityEvent` (не через `EventHeader`/run-scoped контур);
  `chronod` публикует time base в shared memory + `chrono.jsonl` и (при
  `record_session_path`) отдельную сессию `chronod`.
- `nexigen-recd` пишет одну `.nxrec`-сессию из run-scoped iceoryx2
  `Log`/`Metrics`/`Tracing`/`Events`; каналы — `(app_id, stream)`. Сейчас
  `recd` не использует `TimeBaseClient`/`append_time_base`/`append_time_snapshot`
  и пишет только `TimeSync` по `sample_utc_offset()`.
- RootFG-процессы сейчас получают только явные `args`/`env` и `NEXIGEN_*`
  (`NEXIGEN_RUN_ID`, `NEXIGEN_APP_NAME`, `NEXIGEN_INSTANCE_ID`,
  `NEXIGEN_INSTANCE_DIR`), без автоматических `--settings`/`--app-id`/`--app-name`
  и app-снимка настроек; `app_id` (`CHRN`/`RECD`/`SM01`/`PHMD`) в процесс не
  передаётся (`docs/exec-suite.md`).
- Для обычных приложений EM уже генерирует env-изолированный снимок из
  `settings_path` (`logging.json`, `metrics.json`, `tracing.json`,
  `chrono.json`, `supervision.json`) с `settings_digests` и передаёт
  `--settings`/`--app-id`/`--app-name`; `time_base.segment` резолвится EM и
  пишется в `chrono.json`, но для `chronod` в примере дублируется вручную в
  `startup_configs[].args`.
- Демоны имеют собственные конфиги: `chronod --settings` (`TimeBaseDaemonConfig`),
  `sm --config` (`SmManifest`), `phmd --manifest` (`PhmManifest`), `recd` —
  только CLI (хотя `RecorderDaemonConfig` уже сериализуется в JSON);
  `exec` использует `<settings_path>/logging.json` для `execution_manager.jsonl`,
  а его метрики имеют жёсткий `app_id = EXEC` и не проверяются на уникальность
  по suite.
- ADR 0004: `app_id` передаётся через argv `--app-id`, `NEXIGEN_APP_ID` не
  вводится, передача `app_id` через settings отклонена.
- Ограничения модулей: `chrono` (rank 2) не может включать
  `logging`/`metrics`/`tracing` (rank 3); `recorder` не линкует COM;
  `TelemetryCore::initialize` вызывает `attach_time_base`, поэтому `chronod`
  не может использовать `TelemetryCore` как издатель time base.
- Сборка: `nexigen-chronod` сейчас безусловная COM-free цель, `nexigen-recd` и
  остальные COM-демоны — под `NEXIGEN_ENABLE_COM`; матрица качества содержит
  восемь ячеек `debug/release/tsan/asan × nocom/com`.
- Предыдущая идея
  [`suite-platform-orchestration`](../suite-platform-orchestration/README.md)
  закрыла вопросы настроек sink'ов и основного профиля `iceoryx2` + recorder,
  но не ставила задачу единой наблюдаемости платформы, HW и приложений.
- Подробные разборы — в [`explorations/01-scope-and-gaps.md`](explorations/01-scope-and-gaps.md),
  [`explorations/02-platform-daemons.md`](explorations/02-platform-daemons.md)
  и [`explorations/03-rootfg-config-identity.md`](explorations/03-rootfg-config-identity.md).

## Принятые решения

Заход 02 (2026-12-23):

- **Инфраструктурные компоненты — COM-only.** `nexigen-exec`, `nexigen-recd`,
  `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd` рассматриваются как
  COM-компоненты; отдельные COM-free варианты/fallback-ветки их телеметрии не
  проектируются. `chronod` может безусловно использовать COM/iceoryx2-синки;
  модуль `chrono` остаётся telemetry-free, телеметрия подключается на уровне
  executable/адаптера без `app::TelemetryCore`.
- **Порядок запуска:** `nexigen-exec --launch--> recd -> chronod -> sm ->
  phmd -> apps[]`. `recd` — per-suite `RootFG`-процесс и запускается первым;
  `chronod` не блокируется недоступностью `recd` (см. fail-open захода 03);
  `sm`/`phmd` — после `chronod`; приложения стартуют после `RootFG:Run`.
- **Поздняя привязка time base в `recd`:** `recd` открывает сессию до
  появления `chronod` (MonotonicRaw + boot identity), затем подключается к
  опубликованной time base и пишет `TimeBase`/`TimeSnapshot` в ту же сессию;
  параметры attach задаются в секции `recorder`.
- **Телеметрия `exec`: файл + дублирование в `recd`.** Ранняя телеметрия до
  старта `recd` остаётся в `execution_manager.jsonl`; после запуска `recd`
  ранние записи реплеятся в `recd`, затем работает live-дублирование; файл
  остаётся durable-каналом, в том числе для диагностики сбоя `recd`.
- **Продюсеры пишут в общие run-scoped потоки `recd`:** `exec`, `chronod`,
  `sm`, `phmd` и приложения suite-профиля (через `Iceoryx2Policy`) публикуют
  стандартные кадры/события, которые записывает `recd`; `metricsd`/`traced`/
  `export` остаются потребителями.
- **`nexigen-hub` исключён** из рассмотрения до его глобальной переработки.

Заход 03 (2026-12-23):

- **Идентичность RootFG — argv (`A1`).** EM резолвит `app_id` из `suite.json`
  (`app_id` или имя `app`) и передаёт `--app-id <id>` **всем** RootFG-демонам
  (`chronod`, `recd`, `sm`, `phmd`); канал — argv по ADR 0004, без
  `NEXIGEN_APP_ID` и без `app_id` в settings. Спека `exec/app-suite` и
  strict-CLI парсеры/тесты обновляются.
- **`exec_manager`.** В `SuiteManifest` — поле `exec_manager` (default
  `exec_manager`) как `app_id` самого `nexigen-exec`; оно участвует в проверке
  уникальности по suite вместе с `app_id` приложений.
- **Общий suite-level telemetry-профиль (`B1`).** EM из `settings_path`
  генерирует один общий каталог telemetry-профиля (`logging.json`,
  `metrics.json`, `tracing.json`, env-изолированно); `exec` читает его
  напрямую, RootFG-демоны получают путь через новый общий флаг
  `--telemetry-settings <path>`. App-снимок для RootFG не создаётся; статические
  domain-конфиги демонов остаются отдельными (`chronod --settings`,
  `sm --config`, `phmd --manifest`).
- **`recd --config`.** `nexigen-recd` получает JSON-загрузчик `--config <path>`
  для `RecorderDaemonConfig` с precedence «config → CLI overrides»;
  `--telemetry-settings` ему не нужен (достаточно `--config` и общего
  `--app-id`).
- **Секция `recorder` и генерация `recd.json` (`C1`).** В `SuiteManifest`
  добавляется секция `recorder`; `recorder.process` обязателен и должен
  указывать на приложение в `RootFG`. EM резолвит `run_id` из
  `manifest.run_id` и производные run-scoped сервисы, генерирует
  `<instance_dir>/settings/recd.json` и запускает `recd --config <path>`.
  Параметры time-base attach для `recd` задаются в секции/полях `recorder`, а
  не в общем RootFG-профиле. Readiness — через `--app-name`/
  `NEXIGEN_APP_NAME`.
- **Автоматический `--segment` для `chronod`.** EM резолвит
  `time_base.segment` и сам передаёт `--segment <segment>` приложению из
  `time_base.process`; ручное дублирование в `startup_configs[].args`
  убирается.
- **Fail-open `recd` + `chronod` (вариант 4 + вариант 3).**
  - `recd` остаётся per-suite `RootFG`-процессом, но становится **опциональным
    для готовности RootFG**: `RootFG:Startup` и `chronod` не блокируются его
    недоступностью/неготовностью; `chronod` не имеет жёсткой зависимости
    `recd:running`; порядок запуска `recd` первым сохраняется как ordering.
  - `chronod` всегда публикует time base и ведёт телеметрию в локальный
    ограниченный spool; при доступном `recd` публикует live, после
    появления/перезапуска `recd` реплеит накопленное с границей replay→live и
    дедупликацией; потери только при переполнении spool; деградация видима.
  - Требуется обновление `exec/root-function-group`, `exec/app-suite`/
    `exec/state-client`.
- **Технические детали платформенной части (закрыты в возобновлённом заходе 03):**
  - `recorder`: секция и `process` обязательны; defaults `session_root =
    <artifacts_path>/<suite_id>/sessions`, `max_segment_bytes = 1 GiB`,
    `retention_bytes = 0`, `logs/metrics/traces = true`, `events/video = false`,
    `video_frame_buffer_bytes = 4 MiB`; service-имена генерируются из `run_id`;
    `time_base_segment` резолвится из `time_base.segment` и передаётся в
    `recd.json`; `recd` пишет raw history через `TimeBaseReader` +
    `TimeBaseSessionBridge` (без `TimeBaseClientConfig`), а
    `SessionWriter::bind_time_base_epoch` обновляет `session.json`.
  - Spool `chronod`: `<instance_dir>/telemetry-spool`, default `16 MiB`,
    кольцевой; бинарные записи `stream_kind | spool_seq | original
    TransportHeader | size | crc | raw frame`; переполнение удаляет старые
    записи и считает `dropped`; доступность `recd` определяется по run-scoped
    heartbeat/ready-сигналу (500 ms, TTL 2 s); replay в порядке `spool_seq`,
    новые записи во время replay дописываются в spool до опустошения; `recd`
    дедуплицирует по `(publisher_id, sequence)`.
  - Реплей `exec`: логи конвертируются из строк `execution_manager.jsonl`
    (`mono_ns` → `timestamp_ns`, `app_id = exec_manager`, pid = текущий pid EM,
    payload ≤ 211 байт); граница replay→live по `flush` + `cut` = размер
    файла (целые строки), replay-заголовки детерминированы для дедупликации;
    ранние метрики `exec` идут в локальный raw-frame spool (`MetricFrame` +
    `TransportHeader`) с replay после `recd` ready; будущие трассы — так же.
  - Optional `recd` в RootFG: `ExecutionStateTracker` помечает
    `recorder.process` как non-gating; `StateClient` запускает его первым
    best-effort, подтверждает `RootFG:Startup` без его готовности, ошибка
    `recd` не валит `RootFG`, EM может ретраить по restart-политике;
    зависимости других app от `recorder.process` запрещены валидацией.
  - COM-free: инфраструктурные executable-цели COM-only и не собираются в
    COM-free; глобальные COM-free ячейки библиотек и удаление COM-free из
    `quality/test-matrix.tsv` — отдельное решение.

Заход 04 (2026-12-23) — `nexigen-recd`:

- **Self-observability:** durable self-log `<session_dir>/recorder.jsonl`
  (JSONL-события жизненного цикла/ошибок/деградации; открывается после
  создания сессии, ошибки до неё — `OBS-BOOT` в `stderr`; нужен accessor
  каталога сессии в `SessionWriter`); счётчики в `Recorder`; без self-recording
  `MetricFrame` в собственный поток. Аварийное завершение дополнительно видно
  по `session.json::clean_close=false`/`nexigen-export verify` и
  `execution_manager.jsonl`.
- **Heartbeat/ready:** `RecorderStatus` (POD, `core::Message`) живёт в модуле
  `nexigen::recorder` (`recorder_status.hpp`, при необходимости отдельный
  `recorder_state.hpp`), `contracts` не расширяется. Публикация через
  `com::Publisher<RecorderStatus>` + companion event:
  `Nexigen/<run_id>/RecorderStatus` (+ `...Event`) или fallback
  `Nexigen/RecorderStatus` (+ `...Event`) без `run_id`;
  `max_subscribers=4`, `history_size=1`; первый статус `Recording` после
  сессии/подписок/`WaitSet`/`TimeSync`, далее heartbeat каждые 500 ms, TTL
  2 s; readiness в EM остаётся через `ApplicationStateReporter`.
- **Ingestion/dedup/event contract:**
  - фреймы: таблица `(stream_kind, publisher_id)` в `recd`; baseline на первом
    sample; дубликаты (`sequence <= last`) пропускаются и считаются
    `duplicates_skipped`; gap при `sequence > last+1` (`IoxRingOverflow`);
    `RecordHeader.sequence = TransportHeader::sequence`; `lost_before()` больше
    не источник gap-маркеров `recd`; `dropped_counter` остаётся
    `StreamDiscontinuity`; replay сохраняет исходные `publisher_id`/`sequence`
    для дедупликации;
  - события: `EventProducer<T>` на run-scoped `Nexigen/<run_id>/Events` +
    `EventHeader` + обязательный `SchemaAnnouncer` на
    `Nexigen/<run_id>/Schema`; recd пишет schema-bearing `ComPayload`;
    generic envelope — legacy; дедупликация/gaps по
    `(service, app_id, producer_epoch)`; `event_ns` — canonical projection или
    `ingest_timestamp_ns`; битый короткий header пропускается;
  - `RecorderDaemonConfig::events` default `true` (и `recorder.events` в suite
    default `true`), добавлен флаг `--no-events`; `FlagOptions` расширяется;
    тесты/доки «No enabled stream» и schema-подписки обновляются.

Заход 05 (2026-12-23) — `nexigen-exec`:

- **Профиль:** EM генерирует `<artifacts_path>/<suite_id>/telemetry/` из
  `settings_path` (`logging/metrics/tracing.json`, env-изолированно) после
  `settings_digests` до detached supervisor; `exec` читает его; `stop`/`status`
  используют существующий профиль или fallback; одиночные CLI-команды —
  `<cwd>/.nexigen-exec/`. `execution_manager.jsonl` остаётся durable-каналом.
- **Логи:** supervisor — владелец replay/live; после heartbeat `recd`
  (`RecorderStatus Recording`, TTL 2 s) — `flush` + `cut` по целым строкам,
  replay строк `[0, cut)` как `LogFrame` (правила захода 03), затем live.
  Replay порциями на supervisor tick; live откладывается до догонки.
  Live-зеркало — `CompositeLogger<FileLogger, Iceoryx2Logger>` с
  `app_id=exec_manager`; `suspend/resume` расширяется на оба worker'а/handle'ы
  перед `fork`. CLI-записи до `cut` реплеятся, после `cut` — только durable.
  Добавляются `telemetry_mirror_degraded`/`telemetry_replay_completed`.
- **Метрики:** сохраняем существующие; добавляем агрегатные счётчики
  `exec.app_launch_total`, `exec.app_exit_total`, `exec.app_failure_total`,
  `exec.app_restart_scheduled_total`, `exec.state_transition_total`,
  `exec.state_transition_failure_total`, `exec.suite_restart_total`,
  `exec.suite_fail_total`, `exec.telemetry_mirror_failures_total`,
  `exec.telemetry_spool_dropped_total`; provider capacities расширяются,
  zero-interval/single-threaded сохраняется. Ранний spool метрик —
  `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` (16 MiB, общий
  формат с `chronod`), replay порциями после `recd` ready, `app_id=exec_manager`.
- **Трассы:** T1 — спанов у `exec` в v1 нет (явное «none»).
- **События:** `ProcessLifecycleEvent` остаётся PHM control-каналом
  (`Nexigen/PHM/ExecutionState`); отдельный `Events`-поток EM в v1 не вводится.

Заход 06 (2026-12-23) — `nexigen-chronod`:

- **Отдельная сессия `chronod` убирается:** `chronod` больше не создаёт
  `SessionWriter`/`TimeBaseSessionBridge`; `chrono.jsonl` остаётся durable
  history, общую сессию пишет `recd` через `TimeBaseReader` +
  `TimeBaseSessionBridge`. `record_session_path` в `TimeBaseDaemonConfig`
  deprecated/игнорируется с warning; обновляются `smoke_test.sh`,
  `cli_test.sh`, `docs/architecture.md`, `docs/recorder.md`,
  `docs/articles/chrono.md`.
- **Метрики:** meter `chronod`/`1.0.0`, полный низкокардинальный каталог:
  `chronod.publish_total`, `chronod.clock_read_failures_total`,
  `chronod.publish_latency_ns`, `chronod.time_base_status`,
  `chronod.sync_mode`, `chronod.domains_bound`,
  `chronod.domain_bind_failures_total`, `chronod.domain_uncertainty_ns`,
  `chronod.history_entries_total`, `chronod.history_write_failures_total`,
  `chronod.telemetry_mirror_failures_total`,
  `chronod.telemetry_spool_dropped_total`,
  `chronod.telemetry_replay_records_total`. Точные значения state gauge:
  `NotReady/Ready/Degraded/Lost` и
  `Standalone/PtpSynced/Holdover`. Для history counters нужен счётчик-обёртка
  `HistorySink` или telemetry-free счётчики в writer/публикаторе; uncertainty
  читается из `TimeBaseBlock`/accessor.
- **Трассы/события:** T1 — спанов у `chronod` в v1 нет; `tracing.json`
  игнорируется; отдельный `Events`-поток не вводится.
- **Spool/логи:** `TimeBaseDaemonConfig` получает `telemetry_spool_path`
  (пусто → `<instance_dir>/telemetry-spool`) и `telemetry_spool_max_bytes`
  (default 16 MiB); формат/replay/heartbeat/дедупликация — по заходам 03–04;
  нужен общий adapter/hook для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (общий с `exec`, фиксируется в OpenSpec change).
  Telemetry инициализируется до `apply_daemon_runtime`/`mlockall` (worker'ы
  не на RT-ядре и в locked set) либо worker'ам задаётся background affinity;
  `--once` без telemetry/spool. Self-observability: spool + общая сессия +
  `chrono.jsonl`, без отдельного файла логов; `OBS-BOOT` — в `stderr`.

Заход 07 (2026-12-23) — `nexigen-sm`:

- **Аудит/логи (вариант A):** durable `sm-audit.log` (default
  `<instance_dir>/sm-audit.log`, иначе `/tmp/nexigen-sm-audit.log`; явный
  `--audit-log` приоритетен) + зеркало каждого `TransitionRecord` в `LogFrame`
  (`app_id SM01`, компактное `event=transition ...`, усечение 211 байт) через
  logging-профиль и общий spool/replay; `audit_dropped_total`/warning при
  переполнении/ошибке файла; lifecycle/деградационные события. Audit
  расширяется финальными исходами из `drive_pending` (EM-ошибки/таймауты/
  форс SafeState/Off). Ошибки до логгера — `OBS-BOOT` stderr.
- **Метрики:** meter `sm`/`1.0.0`, синхронная публикация на tick с
  `metrics_flush_interval_ms` (без нового RT-потока): существующие
  `sm.last_transition_duration_us` (Gauge), `sm.arbitration_latency_us`
  (Gauge), `sm.rejected_requests_total`, `sm.emergency_transitions_total`,
  `sm.transition_timeouts_total` (Counter); новые
  `sm.transition_requests_total`, `sm.transition_failures_total`,
  `sm.audit_dropped_total`, `sm.telemetry_mirror_failures_total`,
  `sm.telemetry_spool_dropped_total`, `sm.telemetry_replay_records_total`.
- **Трассы/события:** T1 — спанов нет, `tracing.json` не используется;
  отдельный `Events`-поток не вводится — audit относится к `logging`-контуру;
  `Nexigen/SM/Health` и StatePublication/TriggerIn/EM-каналы остаются
  control-plane (не дублируются); будущий типизированный audit — только через
  `EventProducer` + `EventHeader` + `SchemaAnnouncer`.
- **Spool/профиль/runtime:** `sm` — COM-only, `--app-id SM01`,
  `--telemetry-settings <suite-profile>`, без `app::TelemetryCore`; в
  `SmManifest` добавляются `telemetry_spool_path` (пусто → instance_dir/
  telemetry-spool) и `telemetry_spool_max_bytes` (16 MiB); telemetry
  инициализируется до `configure_realtime`/`mlockall`/RT-пиннинга либо с
  `bg_thread` affinity; spool/replay/heartbeat/дедупликация — по заходам
  03–06.
- **Спеки/тесты:** обновить `sm/manifest` (spool-поля), `sm/telemetry`
  (метрики/тики/аудит), тесты default audit path и таймаута WaitSet 200 ms
  (минимальная гранулярность публикации).

Заход 08 (2026-12-23) — `nexigen-phmd`:

- **Fault log/логи (вариант A, единообразно с `sm`/`exec`):** durable
  `phmd-faults.log` (default `<instance_dir>/phmd-faults.log` при наличии env,
  иначе `/tmp/nexigen-phmd-faults.log`; явный `--fault-log` приоритетен;
  `--verify-fault-log` без telemetry) + зеркало `FaultRecord` в `LogFrame`
  (`app_id PHMD`, `event=fault kind=... process_index=... checkpoint_id=...
  timestamp_ns=...`) через logging-профиль и общий spool/replay; ошибки
  open/write и `dropped()` — warning-лог + `phmd.faults_dropped_total`/
  `phmd.fault_log_write_failures_total`; lifecycle/деградационные события.
  Ошибки до логгера — `OBS-BOOT` stderr.
- **`SecurityEvent`:** замена `Publisher`+`EventNotifier`
  (`Nexigen/PHM/Security*`) на `EventProducer<SecurityEvent>` на run-scoped
  `Nexigen/<run_id>/Events` + `EventHeader` + `SchemaAnnouncer` на
  `Nexigen/<run_id>/Schema` (helper descriptor'а в `phm`, `nexigen.pod.v1`/
  `jsonschema`, event_code — в OpenSpec change); legacy удаляется; при
  недоступном `recd` — S1: дополнительный warning-лог
  `event=security_event ...` через logging/spool (без event-spool и без
  потери). Один владелец — `phmd`.
- **Метрики (полный каталог):** meter `phmd`/`1.0.0`, синхронный harvest/
  publish на alive tick через low-level provider/sink: `supervision_ticks_total`,
  `processes_supervised`, `processes_expired`, `checkpoints_accepted_total`,
  `checkpoint_rejections_total`, `faults_total` + `faults_alive/logical/
  deadline/unknown_group_total`, `faults_dropped_total`,
  `fault_log_write_failures_total`, `recovery_dispatches_total`,
  `recovery_failures_total`, `recovery_rejected_total`,
  `recovery_ack_timeouts_total`, `watchdog_feeds_total`,
  `watchdog_triggers_total`, `security_events_total`,
  `security_event_publish_failures_total`, `telemetry_mirror_failures_total`,
  `telemetry_spool_dropped_total`, `telemetry_replay_records_total`.
- **Spool/runtime:** `PhmManifest` получает `telemetry_spool_path` (пусто →
  `<instance_dir>/telemetry-spool`) и `telemetry_spool_max_bytes` (16 MiB)
  единообразно с `SmManifest`; telemetry (включая `SchemaAnnouncer` worker)
  инициализируется до `configure_realtime`/RT-пиннинга или с `bg_thread`
  affinity; `phmd` COM-only, `--app-id PHMD`, `--telemetry-settings`,
  без `app::TelemetryCore`; `phm` telemetry-free.
- **Трассы/события:** T1 — спанов нет; `tracing.json` не используется;
  Events-поток только `SecurityEvent`; Claim/ClaimEvent, recovery/ack,
  EM-команды, ExecutionState-подписки и watchdog — control-plane.

Заход 10 (2026-12-23) — `nexigen-observe`:

- **Приложение:** `tools/nexigen-observe/` — read-only C++ backend + встроенный
  статический Web UI (English), HTTP JSON + SSE, только GET, loopback по
  умолчанию, token/TLS opt-in, headless `--snapshot-json`, offline-режим;
  независим от `nexigen-hub`; отдельный опциональный привилегированный
  `tools/nexigen-probe/` для L2 (PMU/cache misses/eBPF/resctrl и т.п.).
  v1 — один хост/backend, трассы — Phase 2; сбор 1 с, live ring 60 мин.
- **Live-статусы через `nexigen::com`:** `Field<T>` + `/Event` для
  `Nexigen/<run_id>/EM/Status` (`SuiteStatusSnapshot`, 1 Гц/TTL 3 с, до 256
  apps), `Nexigen/<run_id>/PHM/Status` (`PhmStatusSnapshot` с
  checkpoint-freshness), `Nexigen/<run_id>/SM/Status` (`SmStatusSnapshot`,
  заменяет per-group `SM/State/<group>`) и `RecorderStatus` (500 мс/TTL 2 с);
  `TimeBaseBlock` остаётся shared-memory исключением.
- **Фаза приложения:** отдельный `ApplicationPhase` (`Created`/`Initializing`/
  `Initialized`/`Running`/`Terminating`/`Terminated`/`Failed`) через
  `Publisher` + `EventNotifier` на `Nexigen/<run_id>/EM/State/<app>`;
  `ApplicationLifecycleEvent`; early lifecycle reporter до
  `TelemetryCore::initialize`; EM — владелец финального lifecycle/exit/restart,
  включает фазу в snapshot/лог; PHM `ProcessLifecycleState` не меняется.
- **Отдельного app heartbeat нет:** liveness = EM state/свежесть snapshot +
  `/proc` (`pid` + `start_ticks`) + PHM supervision/checkpoint-freshness
  (`checkpoints_accepted_total`, `last_checkpoint_id`,
  `last_checkpoint_mono_ns` на `CLOCK_MONOTONIC_RAW`, `suspended`);
  observer показывает источники раздельно и не вводит свой порог `stalled`.
- **Prerequisite-изменения:** `platform-daemon-observability` уже создан;
  отдельно созданы `run-scoped-platform-channels` (обязательный `run_id`,
  все каналы `Nexigen/<run_id>/...`, удаление старых имён),
  `platform-status-snapshots` (status-снимки/фаза/freshness, PHM health
  listeners + `health_state_changed`, `recorder::SessionTail`, accounting
  cgroups для всех apps) и `rootfg-daemon-runtime-placement`; также созданы
  `nexigen-observe` и `nexigen-probe`.
- **Единый runtime-контракт RootFG-демонов (`chronod`/`recd`/`sm`/`phmd`):**
  одинаковые `main_thread`/`bg_thread`/`lock_memory` (`ThreadSpec`: `name`,
  `cpus`, `policy` `other|fifo|rr`, `priority`, `mode`); дефолты
  `sm` `fifo/85` и `phmd` `fifo/80` (best_effort), `chronod`/`recd` — inherit;
  reference-конфиги `mode: required`; `background_cpus` передаётся RootFG
  (env `NEXIGEN_BACKGROUND_CPUS`, приоритет `bg_thread.cpus` > env >
  process baseline); `lock_memory` дефолты `chronod`/`sm` true,
  `phmd`/`recd` false; внешние лимиты через `suite.json` `resource_groups`
  (`RLIMIT_AS`, `cpu.max`, `memory.max`, `cpus`) + accounting cgroups,
  `allow_rt_priority` для RT; проверка `ThreadApplyReport` и одинаковые
  `required`/`best_effort` ошибки.
- **HW/история/API/UI:** L1 — read-only `/proc`/`/sys` (interrupts/softirqs,
  IRQ affinity, caches, cpufreq/cpuidle, thermal/hwmon/RAPL, EDAC/PCIe/NVMe/
  IIO/PTP/DMI и т.п.); L2 — `nexigen-probe`; L3 — Phase 2. Без второго TSDB:
  bounded live ring + read-through `.nxrec` (`SessionTail`)/логов/`metricsd`;
  Prometheus/OpenMetrics удаляется (`retire-prometheus-exposition`), всё
  отображение — в нативной платформенной консоли; SSE `entity_delta`, `metric_batch`,
  `log_batch`, `event`, `app_phase`, `gap`, `resync_required`; JSON-API
  `/api/v1/...` с `schema_version`/`generated_mono_ns`/`time_base` и сериями
  `t_mono_ns`/`t_utc_ns`/`values`/`gaps`.
- Подробный протокол —
  [`explorations/10-observability-console.md`](explorations/10-observability-console.md).

Заход 12 (2026-12-24) — host metrics bridge и удаление Prometheus:

- **Визуализация только в платформе:** Prometheus/OpenMetrics удаляется;
  `nexigen-metricsd` остаётся history-only (`metrics_history.jsonl`), HTTP-front
  и `MetricAggregator` удаляются (`retire-prometheus-exposition`).
- **Bounded labels:** `MetricLabels` в `contracts` (8 labels, ключ ≤15,
  значение ≤127, канонический порядок, reserved `app/meter/metric/version/pid/
  unit`); `MetricFrame` становится breaking (~5664 B), `.nxrec` format v4,
  spool payload 8192/version 2.
- **Наблюдаемые метрики и gap:** добавлены
  `ObservableCounter<uint64_t/double>`, `MetricValidity`/`MetricGapReason` +
  `gap_start/end/lost_count` в `MetricRecord`, `DescriptiveStatistics::last_value`
  (`Cumulative`/`ResetOnRead`, SingleThreaded точен, MT — документированный
  порядок слотов); explicit `Iceoryx2MetricSink::publish_frame/publish_batch`
  для gap/reset-кадров.
- **`nexigen-metrics-bridge`:** новый suite-managed unprivileged bridge
  (`metrics_bridge` в `SuiteManifest`, generated `metrics_bridge.json`,
  non-gating RootFG, запуск только после `RecorderStatus::Recording`); L1 из
  `/proc`/`/sys` (default sampling 1000 мс, 100–2000; publish 5000 мс,
  1000–60000), L2 от probe как единственный probe-клиент. Meter `host`/1,
  labels `source/entity/cgroup/device`, база+opt-in detail, `max_series=128`
  (lazy cap), gauges через `DescriptiveStatistics<ResetOnRead>` с
  `last_value` + window stats, счётчики через `ObservableCounter`, probe
  health через `StateGauge`; `ProbeBatch` coalesce latest с записью всех
  точек в stats; gap-кадры с reason/bounds/lost; self-логи/self-метрики
  (`bridge.*`) только через COM в `Log`/`Metrics` + общий spool/replay, без
  своего self-log файла. При 128 сериях и 0.2 Гц худший `.nxrec` ≈ 520 МБ/ч.
- **Observer:** прямой probe-клиент series убирается; observer read-only
  подписывается на `Nexigen/<run_id>/Metrics` + `MetricsEvent`, `TimeSeries`
  расширяется optional `min/max/stddev/count` arrays (`values` = `last_value`),
  gap-кадры → `SeriesGap`, TTL = `max(3 × metrics_bridge.publish_interval_ms,
  5 s)` (fallback 15 с); его локальный L1-коллектор остаётся для деталей/
  предупреждений/inventory, числовые серии идут от bridge.
- Созданы changes `metrics-observable-labels` и `nexigen-metrics-bridge`;
  активные `nexigen-probe`/`nexigen-observe` обновлены под bridge/Metrics-only.
- Подробный протокол —
  [`explorations/12-metrics-bridge-and-observable-labels.md`](explorations/12-metrics-bridge-and-observable-labels.md).

Заход 13 (2026-12-24) — `nexigen-probe`: placement/limits и терминальная
интроспекция:

- **Per-role placement probe-потоков:** `ProbePlacementConfig` с `default` и
  overrides для `main`, `pmu`/`resctrl`/`ebpf`/`nvme`/`gpu`, `dispatcher`,
  `endpoint`, `offline_writer`; `CpuSet`+`ThreadSpec`, `BestEffort`/`Required`;
  все потоки `SCHED_OTHER` priority 0 (без RT, чтобы работал `cpu.max`).
- **Resource limits:** `memory_limit_bytes` → `RLIMIT_AS` до preallocation,
  `max_open_files` → `RLIMIT_NOFILE` до открытия дескрипторов; лимиты
  проверяются против allocation/fd-плана и inherited hard limit. Cgroup v2
  `expected_path`/`cpu.max`/`memory.max`/`pids.max` только читаются read-only
  из унаследованной cgroup (её настраивает systemd/launcher); probe никогда не
  пишет cgroup. `ProbePlacementStatus`/`ProbeResourceLimitsStatus` входят в
  `ProbeHealthStatus`.
- **Терминальная интроспекция:** read-only режимы `--status` (с агрегатами
  клиентов), `--clients`, `--metrics`, `--values`, `--watch`; фильтры
  `--source/--metric/--entity/--cgroup/--device`, `--format json|table`;
  запросы идут через тот же Unix socket/token/`SO_PEERCRED`, не поднимают
  источники и не требуют root; `--watch` — JSON-lines до SIGINT.
- **Протокол:** `ProbeRequestKind` расширен `ListMetrics`, `ListClients`,
  `QueryValues` (read-only), `ProbeRequest` — `cursor`/`limit`; новые bounded
  типы `ProbeMetricCatalog(Entry)`, `ProbeClientList/Status`,
  `ProbeValueSnapshot/MetricValue`; `ProbeHealthStatus` дополнен client
  aggregates. `ListClients` помечает query-соединение `self_query`.
- **Latest-values cache:** dispatcher-owned preallocated таблица последних
  значений/гэпов (hard cap 8192 × 360 B ≈ 2.95 MiB worst case, входит в
  memory plan) питает `QueryValues` и `Resync`; `QueryValues` страницами до 64
  записей, не запускает sampling и не выдумывает значения; overflow виден в
  health.
- Изменения внесены в `openspec/changes/nexigen-probe/` (proposal/design/specs/
  tasks, `openspec validate --strict` passes). Подробности —
  [`explorations/13-probe-placement-and-terminal-introspection.md`](explorations/13-probe-placement-and-terminal-introspection.md).

Заход 14 (2026-12-25) — `nexigen-metrics-bridge`: метрики, логирование и время
на инфраструктуре nexigen:

- **Проверены фактические API:** `MetricProvider`/`MetricProviderConfig`
  (дефолтные capacities, `collect_interval=0`, `publish_unchanged`,
  `collect_now()` с `chrono::Timestamp::now()` + `TimeBaseClock`),
  `Iceoryx2MetricSinkConfig`/`Iceoryx2MetricSink` (`start`, `publish_frame/
  publish_batch`, `com::Node`), `logging::load_logging_settings`/`Settings`,
  `metrics::load_metrics_settings`, `Iceoryx2Logger::initialize(cfg, meter,
  spool)`, `TelemetrySpoolConfig`, `chrono::TimeBaseClock::attach/detach`,
  `Timestamp`/`StampSource`, `SuiteManifest.time_base_segment` и генерация
  `logging.json`/`metrics.json` в telemetry profile.
- **Metrics:** meter `host`/1 — каталог, `bridge`/1 — `bridge.*` self-серии и
  счётчики logger; `MetricProviderConfig` capacities выводятся из каталога +
  `max_series` + `bridge.*`, валидируются и fail-fast до sink start; порядок
  `com::Node` → `Iceoryx2MetricSink` → `MetricProvider` → meters/instruments →
  `Iceoryx2Logger`; `collect_now()` и explicit gap frames только на collector
  thread; ошибки capacities/sink/publish видны и не теряются молча.
- **Logging:** `logging.json`/`metrics.json` из `--telemetry-settings` грузятся
  через `load_logging_settings`/`load_metrics_settings`; `Iceoryx2LoggerConfig`
  получает profile level/throttle/spam, run-scoped `Nexigen/<run_id>/Log`,
  `app_id`, worker spec/background pool; `Iceoryx2Logger::initialize(cfg,
  bridge_meter, spool)`; runtime-логи только через logging (без private file),
  pre-sink ошибки — OBS-BOOT stderr.
- **Spool:** `TelemetrySpoolConfig` (path/max_bytes/effective `worker_thread`)
  открывается до sink/logger; ошибка open — warning/`bridge.spool.errors_total`
  и live-продолжение; счётчики appended/replayed/dropped идут в `bridge.*`;
  shutdown flush/quiesce и закрытие.
- **Time:** EM пишет `time_base_segment` и `telemetry_settings_path` в
  `metrics_bridge.json`; bridge вызывает `TimeBaseClock::attach` (ошибка/пустой
  сегмент — монотонный режим + `utc_resolved=false`, retry <=1 Hz до
  первого успеха, detach; см. заход 15);
  L1/окна/гэпы — только `chrono::Timestamp`/`StampSource` в
  `CLOCK_MONOTONIC_RAW`; probe `t_mono_ns` и gap bounds сохраняются; никаких
  `CLOCK_REALTIME`/`steady_clock`/fabricated UTC.
- Изменения внесены в `openspec/changes/nexigen-metrics-bridge/` (proposal,
  design D4b–D4d, delta-спеки и tasks), `openspec validate --strict` passes.
  Подробности —
  [`explorations/14-metrics-bridge-infrastructure-metrics-logging-time.md`](explorations/14-metrics-bridge-infrastructure-metrics-logging-time.md).

Заход 15 (2026-12-25) — `nexigen-metrics-bridge`: уведомления EM и PHM
`health_service`:

- **EM phases:** ранее EM вёл только supervisor lifecycle optional RootFG
  процесса; явных фаз приложения не было. Добавлен
  `app::ApplicationLifecycleReporter` на `com::Node` с generated
  `run_id`/`app_id`/`app_name`/`em_state_service`
  (`Nexigen/<run_id>/EM/State/<app>`): `Created` → `Initializing` →
  `Initialized` → `Running` → `Terminating` → best-effort `Terminated`,
  при fatal — `Failed` с bounded reason; периодического heartbeat нет.
  Ошибки reporter считаются/логируются (`bridge.em_report_failures_total`)
  и не блокируют shutdown/telemetry; EM обновляет
  `SuiteStatusSnapshot.phase`/`app_phase` без gating RootFG.
- **PHM health:** добавлены generated `phm_checkpoint_service`
  (`Nexigen/<run_id>/PHM/<app_id>`) и `phm_health_service`
  (`<checkpoint>/health`), `phm::SupervisedEntity` без claim-канала,
  health `Ok`/`Warning`/`Error` (`Critical` в v1 не эмитится, health
  информационный и не запускает recovery), health refresh на publish
  tick и checkpoint id `1` с фиксированного 1 Hz таймера collector
  WaitSet независимо от publish interval (без нового потока), изоляция
  ошибок отправки (`bridge.phm.health_report_errors_total`/
  `checkpoint_errors_total`) и self-метрики `bridge.phm.health_state`.
  `PhmManifest` пример: checkpoint `1`, explicit `RestartProcess`, без
  `expected_uid`/claim, `safety_critical: false`, без SafeState/watchdog.
- **Закрытые параметры контракта (заход 15):**
  - capacities: одна `F_kind`-таблица + `max_series` headroom для
    statistics/observable/states, `max_meters=2`, fixed counters/gauges,
    zero histograms; startup memory plan включает ≈5 MiB при 128 и
    ≈32–34 MiB при 1024;
  - time base: startup attach для непустого сегмента, retry <=1 Hz до
    первого успеха, пустой сегмент — no-op; без detach/re-attach для
    unresolved; probe `t_utc_ns`/`utc_valid_bits` игнорируются в v1.
- **Конфиг/связи:** `metrics_bridge.json` получает валидированные
  `run_id`/`app_name`/`em_state_service`/`phm_checkpoint_service`/
  `phm_health_service` внутри run scope; bridge дополнительно линкует
  downward `nexigen_app`/`nexigen_phm` без новых модулей/заголовков.
  Артефакты обновлены в `openspec/changes/nexigen-metrics-bridge/`
  (proposal/design D3a/D4a/D4b/D4d/D7/D8, delta-спеки и tasks).
  Подробности —
  [`explorations/15-metrics-bridge-em-phm-reporting.md`](explorations/15-metrics-bridge-em-phm-reporting.md).

Заход 16 (2026-12-25) — `nexigen-observe`: стек технологий реализации:

- **Backend:** C++23 + CMake 4.2, `-fno-exceptions`, `core::Result`/`Status`,
  `nlohmann/json` 3.12.0 (`JSON_NOEXCEPTION=1`); tool-local static libraries
  и executable под `NEXIGEN_BUILD_OBSERVE` (Linux + COM); без нового
  module/rank/устанавливаемых заголовков, без линковки `nexigen_hub` и
  `nexigen_probe_protocol`.
- **Live/IO:** read-only `nexigen::com` (`FieldListener`, `Subscriber<MetricFrame>`,
  events), `chrono::TimeBaseReader`, `recorder::SessionTail`/`SessionReader`,
  собственные bounded-парсеры `/proc`/`/sys` с injectable roots.
- **HTTP/SSE:** собственный tool-local epoll HTTP/1.1 + SSE сервер с
  bounded-очередями/лимитами, GET-only, auth и optional TLS; без
  `cpp-httplib`/Boost.Beast/Boost.Asio.
- **TLS:** system OpenSSL 3 auto-detect (`find_package(OpenSSL 3 QUIET)`) →
  `NEXIGEN_OBSERVE_HAS_TLS` только для `nexigen_observe_http`; TLS runtime
  opt-in через cert/key, без OpenSSL — HTTP-only сборка и явный startup
  failure при TLS-флагах; TLS-тесты условны по наличию OpenSSL.
- **Web UI:** vanilla ES2022 JS + HTML/CSS, без Node/React/Vue/TypeScript;
  vendored **uPlot 1.6.32** (MIT, commit `e995b061...`, pinned SHA-256) и
  Python asset embedder; `fetch` streaming для SSE с Bearer-заголовком.
- **Данные/тесты:** preallocated RAM ring/seqlock + read-through
  `.nxrec`/JSONL, без второго TSDB; CTest, fixtures, golden JSON,
  allocation traps, ASan/TSan и существующие quality gates.
- Подробности —
  [`explorations/16-observe-implementation-stack.md`](explorations/16-observe-implementation-stack.md).

Заход 17 (2026-12-25) — `nexigen-observe`: собственное логирование и placement/limits:

- **Файл и retention:** `ObserveLog` пишет JSONL через `logging::FileLogger`
  (`app="observe"`, `RotationSchedule::None`, size-сегменты `observe.N.jsonl`,
  default 64 MiB, retention `max_files=8`/`max_total_bytes=512 MiB`,
  oldest-first удаление на writer-потоке, активный файл не удаляется).
  Retention и optional `worker_thread` для `FileLoggerConfig`/
  `ConsoleLoggerConfig` добавляет отдельный prerequisite
  [`logging-file-retention-placement`](../../../openspec/changes/logging-file-retention-placement/proposal.md).
- **Каталог логов:** `logging.directory` (default `./logs/observe`) — явное
  исключение из read-only контракта: путь нормализуется/валидируется вне
  monitored run/session/artifact путей и `/proc`/`/sys`/`/proc/irq`/
  `/sys/fs/cgroup`, symlink отклоняется; другие наблюдаемые пути остаются
  нетронутыми.
- **Консоль observe:** не stdout/stderr `ConsoleLogger`, а bounded
  in-memory ring (`ObserveConsoleRing`: 8 shards × 256 slots × 1024 B,
  ≈2 MiB, wait-free per-role shards/seqlock) + UI-страница **Console**,
  `GET /api/v1/observe/logs` и SSE `observe_log` (фильтр уровня,
  пауза/автоскролл, gap/resync, без clear/delete). `stdout` остаётся чистым
  для `--snapshot-json`, ошибки до старта логгера — в `stderr`.
- **Конфиг/placement/limits:** `--config <path>` (JSON `ObserveConfig`,
  precedence `CLI > config > defaults`) с секциями `logging`, `threads`,
  `resources`; роли `main`/`collector`/`http`/`file_logger`
  (`runtime::ThreadSpec`, `BestEffort`/`Required`; без отдельных
  `console_logger`/`log_retention` потоков); lowering-only
  `RLIMIT_AS`/`RLIMIT_NOFILE` после проверки стартового плана (~40.5 MiB
  default, fd-план) и inherited hard limits; read-only аудит inherited
  cgroup v2; `allow_rt_priority=false` по умолчанию, `FIFO`/`RR` запрещены при
  конечной inherited `cpu.max`; cgroup не пишется.
- Обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
  и delta-спеки `tools/nexigen-observe`/`observe/http-api`/`observe/web-ui`;
  создан prerequisite change `logging-file-retention-placement`.
- Подробности —
  [`explorations/17-observe-logging-and-placement.md`](explorations/17-observe-logging-and-placement.md).

Заход 18 (2026-12-25) — `nexigen-observe`: адаптивность UI и сохранение настроек:

- **Целевые экраны:** desktop/laptop, полная поддержка CSS viewport ≥1024 px
  с HiDPI/`devicePixelRatio` и browser zoom; ниже 1024 — best-effort
  деградация; отдельного mobile/tablet/touch-дизайна нет. Breakpoints
  `compact` 1024–1279 (sidebar свёрнут/overlay, 1 колонка), `standard`
  1280–1599 (2 колонки), `wide` ≥1600 (до 3 колонок); CSS Grid/Flex,
  container queries, `clamp()`/`rem`/`100dvh`, системные шрифты.
- **uPlot/таблицы:** `ResizeObserver` на контейнерах графиков + throttled
  `requestAnimationFrame` `setSize` без перезагрузки данных; горизонтальный
  скролл только внутри таблиц/кода; sticky headers; `prefers-reduced-motion`.
- **Темы:** `auto|dark|light` через семантические CSS-переменные; `auto`
  следует `prefers-color-scheme`; ранний внешний embedded-скрипт
  (CSP-совместимый, без inline) применяет тему до первой отрисовки; uPlot
  перерисовывается при смене темы.
- **Настройки:** client-only `localStorage` ключ `nexigen.observe.ui.v1`,
  версионированный JSON (theme, density, sidebar.mode, charts.columns,
  tables.page_size, console.min_level/autoscroll), валидация/per-field
  fallback, memory-fallback при недоступном storage, debounce-запись,
  `storage` event между вкладками, `Reset to defaults`. Auth token и секреты
  в `localStorage` не пишутся; серверный `ObserveConfig`/API остаются
  read-only, без write-API.
- **State/prefs:** страница/suite/app/панель/фильтры/период — в URL
  hash/history (deep-link); в `localStorage` только устойчивые preferences
  (URL > prefs > auto/default). Добавляется top-level страница **Settings**
  (Appearance/Layout/Console/Connection/Reset), изменения применяются сразу;
  drag-and-drop/dock-редактор и resizable-панели в v1 не вводятся.
- Обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
  и delta-спеки `observe/web-ui`/`tools/nexigen-observe`.
- Подробности —
  [`explorations/18-observe-ui-responsiveness-and-settings.md`](explorations/18-observe-ui-responsiveness-and-settings.md).

Заход 19 (2026-12-25) — `nexigen-observe`: 4K, масштабирование UI и live-индикаторы:

- **4K/scale:** добавлен `ultrawide` breakpoint ≥2560 CSS px (до 4 колонок,
  sidebar 260–300 px); в профиль настроек добавлен `ui.scale` (`auto` или
  0.8–2.0, шаг 0.05). Масштаб применяется через root font scale/`rem`/`em`/
  CSS-переменные (без `transform: scale()`): шрифты, отступы, контролы,
  таблицы, sidebar, встроенные inline SVG-иконки (`currentColor`, `1em`);
  uPlot перерисовывает размеры шрифтов/линий без перезагрузки данных.
  `auto` при `devicePixelRatio <= 1.0` и ширине ≥2560 px даёт
  `clamp(width/2560, 1.0, 1.5)` (3840 → 1.5, 3200 → 1.25), при DPR > 1 —
  1.0 (без двойного масштабирования поверх OS/browser zoom).
- **Header-индикаторы:** постоянно видимый индикатор stream-состояния
  браузер↔observe (`connecting/connected/reconnecting/disconnected/
  unauthorized/offline`), сводка read-only источников (EM/PHM/SM/Recorder/
  Metrics/TimeBase/Host L1/Bridge/Probe) с fresh/stale/absent/unavailable/
  conflict и last-update age (server mono/UTC, UTC-unresolved → mono),
  offline/snapshot без фиктивного «connected».
- **Счётчики обновлений:** клиентские totals/rate (5-секундное окно;
  `performance.now()` только для метринга, не для времени событий) для
  `log_records`/`log_batches`, `metric_frames`/`metric_points`,
  `status/events`/`entity_deltas`, `observe_logs`, `gaps`, `resyncs`,
  `reconnects`; не персистятся, не сбрасываются при reconnect, gap/resync
  учитываются отдельно, при отсутствии источника — `—`/unavailable; DOM
  обновляется throttled, `aria-live` только на смену состояния.
- **API:** `GET /api/v1/overview` получает аддитивный read-only массив
  `sources` (id/state/fresh/last_update_mono_ns/nullable utc/age/TTL);
  write/control endpoint'ы не добавляются.
- Подробности —
  [`explorations/19-observe-ui-scaling-and-live-indicators.md`](explorations/19-observe-ui-scaling-and-live-indicators.md).

## Открытые вопросы

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/`span_id`/
  device), границы HW-наблюдаемости и владельцы сводных сигналов.
- Механика общего spool-адаптера для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (chronod/exec/sm/phmd) — деталь дизайна OpenSpec change.
- Технические детали реализации fork-safety `CompositeLogger`, порогов
  replay-порций, `SecurityEvent` schema/event_code — в OpenSpec change.
- Детали, ранее открытые в заходе 10, закрыты в changes: PHM `health_service`
  (опциональное поле, default `<service_name>/health`), claim gating остаётся
  явным opt-in по `expected_uid`, `HealthState::Error/Critical` не меняют
  recovery/watchdog policy, layouts новых POD-снимков, формат
  `NEXIGEN_BACKGROUND_CPUS` и run-scoped accounting hierarchy зафиксированы в
  design `platform-status-snapshots`/`rootfg-daemon-runtime-placement`.
- Для `nexigen-probe` контракт placement/resource limits и терминальной
  интроспекции зафиксирован (заход 13); точная формула оценки размера
  latest-values cache из configured selectors и детали `--format table`/
  JSON-полей CLI уточняются при реализации.
- Для `nexigen-metrics-bridge` контракты metrics/logging/time (заход 14) и
  EM/PHM/остальные параметры (заход 15) закрыты: capacities `F_kind +
  max_series`, time-base retry `<=1 Hz` до первого успеха, no-`Critical` +
  explicit `RestartProcess`, ignored probe UTC, checkpoint `1 Hz`;
  implementation-time остаётся измерить финальный `F_kind`/registry block
  против `RLIMIT_AS` и оформить `PhmManifest` пример в
  `docs/metrics-bridge.md`.
- Для `nexigen-observe` стек реализации зафиксирован (заход 16): C++23,
  tool-local epoll HTTP/SSE, vanilla JS + uPlot 1.6.32, optional OpenSSL 3,
  read-only com/shm/recorder, без второго TSDB; остаются только штатные
  implementation-time проверки/тесты.
- Для `nexigen-observe` логирование и placement/limits закрыты (заход 17):
  файл через `logging::FileLogger` (size-ротация 64 MiB, retention
  8 файлов/512 MiB, отдельный проверяемый `logging.directory`), UI-консоль
  через bounded 2 MiB ring + `GET /api/v1/observe/logs`/SSE `observe_log`,
  `--config` JSON с `logging`/`threads`/`resources`, роли
  `main`/`collector`/`http`/`file_logger`, lowering-only `RLIMIT_AS`/
  `RLIMIT_NOFILE`, read-only cgroup audit и RT-opt-in; prerequisite change
  `logging-file-retention-placement` создан и должен примениться до observe.
- Для `nexigen-observe` адаптивность UI и настройки закрыты (заход 18):
  desktop/laptop ≥1024 CSS px + HiDPI/zoom, breakpoints/sidebar/auto-grid,
  ResizeObserver для uPlot, темы `auto|dark|light` (CSP-совместимый ранний
  theme-init), client-only `localStorage` профиль `nexigen.observe.ui.v1`
  (theme/density/sidebar/charts/tables/console), URL state отдельно от
  preferences, top-level страница Settings без write-API и без секретов в
  `localStorage`. 4K/масштабирование и live-индикаторы закрыты (заход 19):
  `ultrawide` ≥2560 px, `ui.scale` (`auto`/0.8–2.0) через rem/em/CSS-токены
  и inline SVG-иконки, header-индикатор stream/source-состояния, клиентские
  счётчики обновлений логов/метрик/событий с totals/rate, аддитивный
  read-only `sources` в `/api/v1/overview`.

## Артефакты идеи

- [`reasoning.md`](reasoning.md) — актуальный синтез фактов, вариантов,
  решений и открытых вопросов.
- [`explorations/01-scope-and-gaps.md`](explorations/01-scope-and-gaps.md) —
  протокол захода 01 (общий scope и разрывы).
- [`explorations/02-platform-daemons.md`](explorations/02-platform-daemons.md) —
  протокол захода 02 (наблюдаемость платформенных демонов, решения по `recd`,
  порядку запуска, COM-only и телеметрии `exec`).
- [`explorations/03-rootfg-config-identity.md`](explorations/03-rootfg-config-identity.md) —
  протокол захода 03 (идентичность и конфигурация RootFG-демонов, генерация
  `recd.json`, общий telemetry-профиль, fail-open `chronod`).
- [`explorations/04-recd-self-observability.md`](explorations/04-recd-self-observability.md) —
  протокол захода 04 (self-observability `recd`, heartbeat/ready,
  ingestion/dedup/event contract).
- [`explorations/05-exec-observability.md`](explorations/05-exec-observability.md) —
  протокол захода 05 (наблюдаемость `nexigen-exec`: логи/replay/live-зеркало,
  метрики и spool, трассы, профиль).
- [`explorations/06-chronod-observability.md`](explorations/06-chronod-observability.md) —
  протокол захода 06 (наблюдаемость `nexigen-chronod`: каталог метрик/логов,
  отказ от отдельной сессии, spool/replay, трассы).
- [`explorations/07-sm-observability.md`](explorations/07-sm-observability.md) —
  протокол захода 07 (`nexigen-sm`: аудит/логи, `SmMetrics`, spool, справка о
  control-plane и границе log vs Events).
- [`explorations/08-phmd-observability.md`](explorations/08-phmd-observability.md) —
  протокол захода 08 (`nexigen-phmd`: fault log/логи, `SecurityEvent` →
  `EventProducer`, метрики, spool).
- [`explorations/09-promote-platform-change.md`](explorations/09-promote-platform-change.md) —
  протокол promotion платформенной части в OpenSpec change
  `platform-daemon-observability`.
- [`explorations/10-observability-console.md`](explorations/10-observability-console.md) —
  протокол захода 10 (`nexigen-observe`: read-only консоль, live-статусы через
  `com`, app phase/liveness, HW L1/L2, API/UI, prerequisite changes и единый
  runtime-контракт RootFG-демонов).
- [`explorations/11-promote-changes.md`](explorations/11-promote-changes.md) —
  протокол promotion захода 10: создание prerequisite changes и changes
  `nexigen-observe`/`nexigen-probe`, проверка и границы изменений.
- [`explorations/12-metrics-bridge-and-observable-labels.md`](explorations/12-metrics-bridge-and-observable-labels.md) —
  протокол захода 12: удаление Prometheus, bounded labels/ObservableCounter/
  gap/last_value, `nexigen-metrics-bridge`, observer Metrics-only/TTL/stats и
  созданные/обновлённые OpenSpec changes.
- [`explorations/13-probe-placement-and-terminal-introspection.md`](explorations/13-probe-placement-and-terminal-introspection.md) —
  протокол захода 13: placement/resource limits `nexigen-probe` и read-only
  терминальная интроспекция (status/clients/metrics/values/watch, новые query
  kinds и latest-values cache).
- [`explorations/14-metrics-bridge-infrastructure-metrics-logging-time.md`](explorations/14-metrics-bridge-infrastructure-metrics-logging-time.md) —
  протокол захода 14: привязка `nexigen-metrics-bridge` к `nexigen::metrics`
  (`MetricProviderConfig`/`Iceoryx2MetricSink`/meters), `nexigen::logging`
  (`load_logging_settings`/`Iceoryx2Logger`/profile/spool) и `nexigen::chrono`
  (`TimeBaseClock`/`Timestamp`/`StampSource`, probe timestamps/gap bounds).
- [`explorations/15-metrics-bridge-em-phm-reporting.md`](explorations/15-metrics-bridge-em-phm-reporting.md) —
  протокол захода 15: EM lifecycle phases через
  `app::ApplicationLifecycleReporter` и PHM health/checkpoint через
  `phm::SupervisedEntity`/`health_service`, generated run-scoped каналы и
  self-метрики.
- [`explorations/16-observe-implementation-stack.md`](explorations/16-observe-implementation-stack.md) —
  протокол захода 16 (`done`): стек реализации `nexigen-observe` — C++23,
  tool-local epoll HTTP/SSE, vanilla JS + vendored uPlot 1.6.32, optional
  OpenSSL 3 auto-detect, read-only `nexigen::com`/shm/recorder, без второго
  TSDB и Node-сборки.
- [`explorations/17-observe-logging-and-placement.md`](explorations/17-observe-logging-and-placement.md) —
  протокол захода 17 (`done`): логирование `nexigen-observe` (файл,
  size-ротация/retention, UI-консоль/ring) и placement/limits потоков;
  prerequisite change `logging-file-retention-placement`.
- [`explorations/18-observe-ui-responsiveness-and-settings.md`](explorations/18-observe-ui-responsiveness-and-settings.md) —
  протокол захода 18 (`done`): адаптивность Web UI observe к разрешениям/
  масштабу и сохранение пользовательских настроек.
- [`explorations/19-observe-ui-scaling-and-live-indicators.md`](explorations/19-observe-ui-scaling-and-live-indicators.md) —
  протокол захода 19 (`done`): 4K-экраны, управляемое масштабирование
  шрифтов/иконок и live-индикаторы/счётчики обновлений.

## Следующий шаг

`retire-prometheus-exposition`, `metrics-observable-labels`, `nexigen-probe`
и `nexigen-metrics-bridge` реализованы и архивированы. Активные changes по
порядку: сначала prerequisite `logging-file-retention-placement` (retention
в `FileLogger` + `worker_thread` в `FileLoggerConfig`/`ConsoleLoggerConfig`),
затем `nexigen-observe` (read-only `Metrics`-подписка без прямого
probe-клиента, собственное логирование/UI-консоль и placement/limits; стек
зафиксирован в заходе 16, логирование и limits — в заходе 17). Оставшиеся
широкие вопросы (корреляция уровней platform/HW/apps, границы
HW-наблюдаемости, владельцы сводных сигналов, глобальная матрица COM-free)
остаются в идее на следующие заходы.
