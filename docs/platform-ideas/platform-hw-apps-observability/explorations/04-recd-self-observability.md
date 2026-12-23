# Заход 04 — nexigen-recd self-observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** рассмотреть один инфраструктурный компонент — `nexigen-recd`:
self-observability, heartbeat/ready-контракт и ingestion/dedup/event contract.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md`,
  `explorations/02-platform-daemons.md`, `explorations/03-rootfg-config-identity.md`.
- `openspec list --json`: активных change нет.
- Входные решения заходов 02–03: `recd` — per-suite `RootFG`-процесс,
  первый в порядке запуска, опционален для готовности RootFG; EM генерирует
  `recd.json` из секции `recorder`; `recd --config`; поздняя привязка time base
  через `TimeBaseReader` + `TimeBaseSessionBridge`; `chronod` использует
  heartbeat `recd` с TTL 2 s для replay spool; `nexigen-hub` исключён из
  рассмотрения.
- Проверялись: `tools/nexigen-recd/main.cpp`,
  `include/nexigen/recorder/{recorder_daemon_config,session_writer,session_manifest,time_base_session_bridge,event_gap_tracker,record_shard}.hpp`,
  `src/recorder/{recorder_daemon_config_json,time_base_session_bridge}.cpp`,
  `include/nexigen/com/pubsub/{transport_header,subscriber,publisher,sample}.hpp`,
  `include/nexigen/com/event/{event_header,event_producer}.hpp`,
  `include/nexigen/contracts/*.hpp`, `src/contracts/CMakeLists.txt`,
  `openspec/specs/recorder/telemetry-capture/spec.md`,
  `openspec/specs/contracts/shared-contracts/spec.md`,
  `docs/recorder.md`, `docs/agents/architecture-rules.md`.

## Что проверено

- `recd` — однопоточный цикл `WaitSet` + 100 ms maintenance timer; readiness в
  EM через `ApplicationStateReporter` (`--app-name`/`NEXIGEN_APP_NAME`) только
  после создания сессии, подписок и `WaitSet`.
- Собственная диагностика `recd` сейчас — только `stderr`; отдельного
  self-лога/статуса/счётчиков нет. `session.json::clean_close` и exit code уже
  дают сигнал аварийного завершения; EM пишет старт/падение/рестарт процесса
  в `execution_manager.jsonl`.
- `SessionWriter` создаёт каталог сессии и сегменты, но не имеет публичного
  accessor'а пути каталога сессии; `SessionReader`/`nexigen-export` читают
  сегменты по манифесту, а не перечисляют каталог.
- Фреймы `log`/`metric`/`trace`:
  - `drain_logs/drain_metrics/drain_traces` используют
    `(*got)->lost_before()` и `LogFrame::dropped_counter` для `GapMarker`;
  - в `RecordHeader.sequence` сейчас передаётся `ts` (timestamp), а не
    `TransportHeader::sequence`; дедупликации по `(publisher_id, sequence)` нет;
  - `Subscriber::observe_sequence` считает `lost_before` по `publisher_id` с
    фиксированной таблицей на 16 publisher'ов.
- События:
  - `RawSubscriber` ожидает `EventHeader` в user header; payload пишется
    verbatim; канал — по `app_id` из заголовка или имени сервиса;
  - `SchemaAnnouncer`-схемы дают schema-bearing канал; без анонса —
    generic envelope (`EventHeader` + payload) с однократным warning;
  - `EventGapTracker` — один трекер на подписчик-сервис, не на
    `(app_id, producer_epoch)`; дубликаты sequence не отбрасываются;
  - `event_ns = header.timestamp_ns`; для hardware-события без
    `has_canonical_projection` там может быть `0`;
  - sample с user header короче `EventHeader` обрывает drain-цикл (`break`).
- `RecorderDaemonConfig::events` default `false`; в CLI `recd` нет флага
  `--no-events`, а `FlagOptions` — фиксированный `std::array<FlagOption, 8>`.
- `contracts` (rank 1) сейчас содержит 18 заголовков, зависит только от
  `core`, и его спека перечисляет потребителей `exec/sm/phm/app/tracing`.

## Зафиксированные решения

### 1. Self-observability `recd`

- **Durable self-log: `<session_dir>/recorder.jsonl`.**
  - JSONL-файл рядом с `session.json`/`.nxrec` внутри каталога сессии;
  - открывается сразу после успешного создания сессии, пишется/flush'ится по
    событию на cold path, закрывается при штатном останове;
  - события: `starting`, `session_created`, `ready`, `degraded`/`heartbeat_lost`,
    `time_base_attached`, `stream_error`, `stopping`, `stopped`, `error`;
    поля включают `mono_ns`, `session_id`, `run_id`, `pid`, `level`, `event`,
    `detail`;
  - для доступа к каталогу в `SessionWriter` добавляется публичный accessor
    каталога сессии;
  - ошибки до создания сессии/открытия файла идут по `OBS-BOOT` в `stderr`
    (EM сохраняет `stdout.log`/`stderr.log`), после создания сессии
    дублируются в `recorder.jsonl`;
  - `recorder.jsonl` не входит в `.nxrec`-формат и не мешает
    `nexigen-export` (reader/export идут по `session.json` и сегментам).
- **Live-статус:** heartbeat/статус (см. п. 2) с состоянием, `session_id`,
  счётчиками и `time_base_attached`.
- **Счётчики:** в `Recorder` заводятся счётчики (records_written,
  duplicates_skipped, gaps_written, io_errors, time_base_attached) для
  heartbeat и `recorder.jsonl`.
- **Без self-recording loop:** собственные `MetricFrame` `recd` в общий
  `Metrics`-поток не публикует; heartbeat-статуса и `recorder.jsonl`
  достаточно. Аварийное завершение дополнительно видно по
  `session.json::clean_close=false`, `nexigen-export verify` и
  `execution_manager.jsonl`.

### 2. Heartbeat / ready контракт

- **Тип `RecorderStatus` — в модуле `nexigen::recorder`** (не в `contracts`):
  - `include/nexigen/recorder/recorder_status.hpp` — фиксированный POD,
    trivially copyable, удовлетворяет `core::concepts::Message`;
  - при необходимости enum состояния — отдельный
    `include/nexigen/recorder/recorder_state.hpp`
    (`Starting`/`Recording`/`Stopping`/`Error`), по правилу «один top-level
    тип — один header»;
  - `to_string`/`std::formatter`/`to_json`/`from_json` — в compiled unit
    модуля `recorder`; заголовок добавляется в `src/recorder/CMakeLists.txt`;
  - `contracts` не расширяется: его спека/счётчик 18 заголовков/install-тесты
    не меняются; `recd` и `chronod` уже зависят от `recorder`.
- **Поля `RecorderStatus`:** `version`, `state`, `session_id` (фиксированный
  буфер), `heartbeat_seq`, `started_mono_ns`, `stream_mask`,
  `records_written`, `duplicates_skipped`, `gaps_written`, `io_errors`,
  `time_base_attached`.
- **Сервисы:**
  - с `run_id`: `Nexigen/<run_id>/RecorderStatus` (pub-sub) + companion
    wake-event `Nexigen/<run_id>/RecorderStatusEvent`;
  - без `run_id` (fallback): `Nexigen/RecorderStatus` +
    `Nexigen/RecorderStatusEvent`.
  - Публикация через `com::Publisher<contracts/……>` — фактически
    `com::Publisher<recorder::RecorderStatus>` + `com::EventNotifier` с
    `max_subscribers` 4 (расширяемо) и `history_size=1`.
- **Период/семантика:** первый статус `Recording` публикуется только после
  создания сессии, подписок, `WaitSet` и `TimeSync`; затем heartbeat каждые
  500 ms из maintenance-цикла (без отдельного потока); TTL «доступен» — 2 s;
  при остановке/ошибке — финальный `Stopping`/`Error` best-effort; restart
  `recd` создаёт новый `session_id`; readiness в EM через
  `ApplicationStateReporter` остаётся отдельным механизмом.

### 3. Ingestion / dedup / event contract

**Фреймы `log`/`metric`/`trace`:**
- `recd` ведёт собственную таблицу последовательностей по ключу
  `(stream_kind, publisher_id)` (достаточной ёмкости, не 16 слотов
  `Subscriber`):
  - первый sample нового `publisher_id` — baseline, gap не пишется;
  - `header.sequence <= last_sequence` — дубликат/повтор replay, sample
    пропускается, увеличивается `duplicates_skipped`;
  - `header.sequence > last_sequence + 1` — `GapMarker` `IoxRingOverflow` с
    `first_lost_sequence = last+1`, `lost_count = seq-last-1`, затем запись
    кадра;
  - `RecordHeader.sequence = TransportHeader::sequence`,
    `RecordHeader.publisher_id = TransportHeader::publisher_id` (больше не
    timestamp вместо sequence);
  - `LogFrame::dropped_counter` остаётся отдельным `StreamDiscontinuity`-gap по
    `(app_id, pid)`;
  - `lost_before()` из `Subscriber` перестаёт быть источником gap-маркеров
    для `recd` (чтобы не было двойных gap'ов и зависимости от 16-слотовой
    таблицы).
- Replay `chronod`/`exec` сохраняет исходные `publisher_id`/`sequence`, поэтому
  таблица `recd` дедуплицирует повторные replay-записи; новый publisher —
  новая baseline.

**События (`Events`):**
- Контракт структурированных событий: только `com::EventProducer<T>` на
  run-scoped `Nexigen/<run_id>/Events` с `EventHeader` и обязательным
  анонсом схемы типа через `SchemaAnnouncer` на `Nexigen/<run_id>/Schema` до
  первого события; `recd` пишет `ComPayload` (EventHeader + payload) verbatim
  в schema-bearing канал.
- Generic envelope для неанонсированного типа остаётся legacy/fail-safe с
  warning; платформенные демоны на него не рассчитывают. `PHM SecurityEvent`
  через `com::Publisher` + `EventNotifier` переводится на
  `EventProducer`/run-scoped `Events` в проходе по `PHMD`.
- Дедупликация/gaps событий — по ключу `(service, app_id, producer_epoch)`
  (вместо одного `EventGapTracker` на subscriber):
  - новый `producer_epoch` — baseline без gap;
  - `sequence_id <= last_sequence` — дубликат, sample пропускается;
  - `sequence_id > last_sequence + 1` — `GapMarker` `IoxRingOverflow`;
  - `RecordHeader.sequence = header.sequence_id`,
    `publisher = header.producer_epoch`.
- Время события: если `header.has_canonical_projection()` — `event_ns =
  header.timestamp_ns`; иначе `event_ns = header.ingest_timestamp_ns`
  (native hardware ticks/domain сохраняются в `EventHeader`).
- Sample с user header короче `EventHeader` пропускается с однократным
  warning, а не обрывает drain-цикл.

**Default `events = true` и CLI:**
- `RecorderDaemonConfig::events` default меняется с `false` на `true`
  (и в `recorder` секции suite-профиля default `events` также `true`).
- В `nexigen-recd` добавляется флаг `--no-events`; `FlagOptions` расширяется
  с 8 до 9 элементов (или переделывается на общий контейнер).
- Проверка «хотя бы один поток включён» остаётся; для отказа от всех потоков
  теперь нужен и `--no-events`; тесты/сценарии `No enabled stream is rejected`
  обновляются.
- При заданном `run_id` и `events=true` `recd` всегда подписывается на
  `Nexigen/<run_id>/Events` и schema-канал даже без publisher'ов (сервисы
  создаются); при пустом `run_id` и пустом `event_services` подписчиков на
  события не создаётся — это поведение фиксируется в доках/тестах.

## Открытые вопросы (за пределами захода 04)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/device) и границы HW-наблюдаемости.
- Состав метрик/трасс `exec`/`chronod`/`sm`/`phmd` и нормализация
  `PHM SecurityEvent` (в проходе `phpd`).
- Сохранять ли отдельную `.nxrec`-сессию `chronod` (`record_session_path`).
- Детали точных имён/полей `RecorderStatus` (версия/раскладка/JSON) —
  техническая деталь реализации OpenSpec change.

## Следующий шаг

Заход 05 — следующий инфраструктурный компонент по согласованной
последовательности: `nexigen-exec` (каталог событий/метрик/трасс EM, файл vs
`recd`, ранний replay). После прохода по компонентам — при готовности —
Promote в OpenSpec change.
