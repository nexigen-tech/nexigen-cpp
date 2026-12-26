# Результаты рассуждений

## 1. Проблема / текущее состояние

Наблюдаемость в nexigen строится по модулям и уровням, а не как единая
система:

- **Контракт встраивания телеметрии.** `docs/observability-embedding.md` и
  ADR 0005 задают правила для `logging`, `metrics`, `tracing`,
  `diagnostics`: runtime владеет телеметрией, data-plane модули её не знают,
  у события один владелец метрики и не более одного владельца лога,
  горячий путь wait-free, ошибки — значения.
- **Приложения.** `TelemetryCore` создаёт логгер, метрики и трассировку;
  `RunIdentity` читается из env и влияет на пути/имена сервисов, но не
  попадает в wire-кадры. `LogFrame`/`MetricFrame`/`SpanFrame` несут `app_id`
  и `pid`; `LogFrame::context_id` зарезервирован и всегда `0`; trace/span
  ID есть только в `SpanFrame`.
- **Транспорт и трассировка.** `TraceHeader`/`TraceContext` определены в
  `tracing/trace-propagation`, но в общем транспорте не интегрированы: их
  вручную используют только примеры и тесты. `EventHeader` несёт HW-происхождение
  времени (`domain_id`, `native_ticks`, `domain_epoch`, `hardware_sequence`,
  `hardware_event_code`, `ingest_timestamp_ns`), но не имеет `pid`, `trace_id`
  и `span_id`.
- **HW.** `HardwareEvent<T>` и `EventHeader` сохраняют аппаратные метаданные;
  CAN/CANopen дают события, метрики `canopen.<bus>` и OBS-логи; тайм-база
  публикует домены/статус/историю. Поверхности разрознены; `DiagnosticSource`
  ограничен `Chrono`/`Metrics`/`Tracing`.
- **Платформенные демоны.** `nexigen-exec` пишет свой
  `execution_manager.jsonl` и публикует метрики с `app_id = EXEC`;
  `nexigen-sm` ведёт отдельный audit-файл, а `SmMetrics` не публикует в
  metrics-транспорт; `nexigen-phmd` ведёт fault log и публикует
  `Nexigen/PHM/SecurityEvent` через `Publisher`+`EventNotifier` (не
  `EventHeader`/run-scoped); `nexigen-chronod` публикует time base в shared
  memory + `chrono.jsonl` и (при `record_session_path`) отдельную сессию
  `chronod`.
- **`nexigen-recd`.** Пишет одну `.nxrec`-сессию из run-scoped iceoryx2
  `Log`/`Metrics`/`Tracing`/`Events` (каналы по `(app_id, stream)`). Сейчас
  `recd` использует `BootIdentity` и `sample_utc_offset()`/`TimeSync`, но не
  подключает `TimeBaseClient` и не пишет `TimeBase`/`TimeSnapshot`; его
  `session.json::time_base_epoch` фиксируется при создании сессии.
- **RootFG/настройки.** RootFG-процессы сейчас получают только явные
  `args`/`env` и `NEXIGEN_*` (`RUN_ID`, `APP_NAME`, `INSTANCE_ID`,
  `INSTANCE_DIR`), без `--settings`/`--app-id`/`--app-name` и app-снимка
  настроек; `app_id` (`CHRN`/`RECD`/`SM01`/`PHMD`) из `suite.json` в процесс
  не передаётся. Для не-RootFG EM уже генерирует env-изолированный снимок
  шести файлов из `settings_path` и передаёт `--settings`/`--app-id`/
  `--app-name`. Собственные конфиги демонов: `chronod --settings`
  (`TimeBaseDaemonConfig`), `sm --config` (`SmManifest`), `phmd --manifest`
  (`PhmManifest`), `recd` — CLI-only (хотя `RecorderDaemonConfig` уже
  сериализуется в JSON); `time_base.segment` резолвится EM для приложений, но
  `chronod` в примере получает `--segment` вручную.
- **Идентичность `exec`.** EM не входит в `apps[]`; `execution_manager_name`
  (default `nexigen-exec`) используется для его файла, метрики жёстко имеют
  `app_id = "EXEC"` и не участвуют в проверке уникальности по suite.
- **ADR 0004.** `app_id` передаётся argv `--app-id`; `NEXIGEN_APP_ID` не
  вводится; передача `app_id` через settings отклонена.
- **Модули/сборка.** `chrono` (rank 2) не может включать
  `logging`/`metrics`/`tracing` (rank 3); `recorder` не линкует COM.
  `TelemetryCore::initialize` вызывает `attach_time_base`, поэтому `chronod`
  не может использовать `TelemetryCore` как издатель time base.
  `nexigen-chronod` сейчас COM-free цель, остальные COM-демоны — под
  `NEXIGEN_ENABLE_COM`.
- **Потребители.** `nexigen-recd` (общая `.nxrec`-сессия), `nexigen-metricsd`
  (Prometheus + JSONL), `nexigen-traced`, `nexigen-export`. `nexigen-hub`
  исключён из рассмотрения: планируется его глобальная переработка, его
  текущие файловые потоки не задают требований.

Вывод: есть зрелые локальные контракты и фундамент времени/записи, но нет
единой модели идентичности, корреляции, владения и сбора наблюдаемости трёх
уровней, платформенные демоны не сведены в общий контур, а RootFG-демоны не
получают identity/telemetry-конфигурацию.

## 2. Разрывы

1. **Единая идентичность.** `run_id`/`instance_id` отсутствуют в кадрах
   телеметрии; RootFG-демоны не получают `app_id`; HW-устройства не имеют
   общего идентификатора наблюдаемости.
2. **Сквозная корреляция.** Нет `trace_id`/`span_id` в логах, метриках и
   `EventHeader`; `TraceHeader` не прикрепляется общим транспортом.
3. **Платформенный контур.** Демоны используют разные каналы (файлы, метрики,
   события) или не публикуют телеметрию вовсе; их телеметрии нет в общей
   `.nxrec`-сессии.
4. **Порядок запуска и time base.** При обратном порядке `recd` открывает
   сессию до появления time base; поздней привязки `TimeBaseClient`/
   `TimeBase`/`TimeSnapshot` в нём нет, а `time_base_epoch` фиксируется при
   создании сессии.
5. **Ранняя телеметрия `exec`.** `exec` существует до `recd`, поэтому его
   ранние события могут идти только в durable-файл с последующим реплеем.
6. **Конфигурация RootFG.** Нет общего telemetry-профиля и генерации
   `recd.json` из манифеста; RootFG-демоны не получают `app_id`; `time_base`
   segment дублируется вручную; `exec` не имеет настраиваемого `app_id`.
7. **Недостающие сигналы демонов.** `SmMetrics` не публикуются;
   `PHM SecurityEvent` не вписан в `EventHeader`/run-scoped контур; трасс/спанов
   у платформенных демонов нет.
8. **HW-уровень.** Нет единого словаря HW-событий/метрик/деградаций и их связи
   с платформой и приложениями.
9. **Диагностика.** `DiagnosticSource` не покрывает platform/HW/прикладные
   подсистемы; канал наблюдаемости самого `recd` и bootstrap-диагностика не
   решены.

## 3. Рассмотренные варианты

### Общая рамка: сквозной контракт поверх существующих подсистем

Выбрана эволюционная рамка без нового platform/HW telemetry-сервиса: заменить
существующие подсистемы нельзя (дублирование `recd`/`metricsd`/`traced`,
нарушение layering/bootstrap), точечные доработки без общей модели не
закрывают стыки.

### Платформенные демоны: все пишут в `recd`

- **Per-suite `RootFG`-процесс `recd`** — выбранный путь: один writer на
  сессию suite, EM запускает первым, не требует мультисессионного сервиса.
- **Системный always-on `recd`** — даёт захват событий до старта suite и
  переживание рестартов, но требует мультисессионности, control-интерфейса
  `EM -> recd`, изоляции прав/лимитов и собственной наблюдаемости daemon'а;
  для выбранного порядка не требуется.
- **Отдельный platform telemetry-сервис** — отвергнут (дублирование).
- **Все демоны на `app::TelemetryCore`** — отвергнут для `chronod`:
  `TelemetryCore::initialize` вызывает `attach_time_base`, что создаёт
  циклический bootstrap; кроме того, RootFG не получает app-снимок настроек.

### COM-only для инфраструктуры

Отказ от COM-free у инфраструктурных компонентов упрощает транспортную часть:
`chronod`/`exec` могут безусловно использовать COM/iceoryx2-синки, `recd`
всегда собирается, исчезают двухрежимные fallback-ветки. Не решает bootstrap
`chronod`, fail-open, раннюю телеметрию `exec`, конфигурацию RootFG и
недостающие сигналы SM/PHM.

### Идентичность RootFG-демонов (заход 03)

- **A1 — argv `--app-id` всем RootFG (выбран):** EM резолвит `app_id` из
  `suite.json` и передаёт его всем RootFG-демонам; соответствует ADR 0004,
  один авторитетный канал, переиспользует валидацию уникальности. Требует
  обновления `exec/app-suite` и strict-CLI парсеров/тестов.
- **A2 — `NEXIGEN_APP_ID` в env:** противоречит ADR 0004/process-supervision.
- **A3 — compile-time теги:** второй источник правды, ломает смену `app_id`;
  только standalone fallback.
- **A4 — `app_id` в settings/профиле:** ADR 0004 отдельно отклонял.

### Telemetry-настройки RootFG (заход 03)

- **B1/B3 в форме B1 (выбран):** переиспользовать существующие
  `logging.json`/`metrics.json`/`tracing.json` с env-изолированной загрузкой;
  EM создаёт один общий suite-level каталог профиля; `exec` читает его
  напрямую, RootFG-демоны получают путь через общий флаг
  `--telemetry-settings`; статические domain-конфиги остаются отдельными.
- **B2 — секция `telemetry` в каждом daemon-конфиге:** дублирование sink-схем
  и риск расхождения.
- **B3 в отдельном формате:** новый формат и дублирование существующих схем.
- **B4 — только узкие env-overrides:** недостаточно для структурных настроек.

### Конфигурация `recd` (заход 03)

- **C1 (выбран):** секция `recorder` в `SuiteManifest` по аналогии с
  `time_base`; `recorder.process` обязателен и указывает на RootFG-приложение;
  EM резолвит `run_id`/сервисы и генерирует `recd.json` из
  `RecorderDaemonConfig`; `recd` получает `--config` (новый загрузчик,
  precedence «config → CLI overrides»).
- **C2 — операторский `settings_path/recorder.json` + подстановки:** возможен
  как источник defaults, но process/session/retention — suite-run policy.
- **C3 — CLI-аргументы в `startup_configs[].args`:** дублирование и
  расхождение с EM.

### Fail-open `chronod` при недоступном `recd` (заход 03)

- **1 — hard-fail:** проблема `recd` блокирует time base и suite; противоречит
  observability fail-open.
- **2 — деградация без буфера:** `chronod` работает без телеметрии, гэпы за
  окно недоступности.
- **3 — локальный ограниченный spool + replay:** сохраняет телеметрию за окно
  недоступности/рестарта `recd` с ограниченными потерями; сложнее (формат,
  лимиты, граница replay→live, дедупликация).
- **4 — `recd` опционален для готовности RootFG + fail-open 2/3:** позволяет
  suite стартовать без `recd`, требует изменить семантику RootFG-готовности и
  зависимостей.
- **Выбрано: 4 + 3.**

## 4. Принятые решения

Заход 01:

- идея заведена в статусе `exploring` без OpenSpec change;
- `nexigen-hub` позже исключён из рассмотрения (план глобальной переработки).

Заход 02 (2026-12-23):

1. **Инфраструктурные компоненты — COM-only:** `nexigen-exec`,
   `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd` — COM-компоненты;
   отдельные COM-free варианты/fallback-ветки их телеметрии не проектируются.
   `chronod` может использовать COM/iceoryx2-синки; `chrono` остаётся
   telemetry-free, телеметрия подключается в executable/адаптере без
   `app::TelemetryCore`.
2. **Порядок запуска:** `nexigen-exec --launch--> recd -> chronod -> sm ->
   phmd -> apps[]`; `recd` — per-suite `RootFG`-процесс, запускается первым
   (ordering), но не блокирует `chronod` (см. fail-open захода 03); `sm`/`phmd`
   — после `chronod`; приложения — после `RootFG:Run`.
3. **Поздняя привязка time base в `recd`:** `recd` открывает сессию до
   `chronod` (MonotonicRaw + boot identity), затем подключается к
   опубликованной time base и пишет `TimeBase`/`TimeSnapshot` в ту же сессию;
   параметры attach задаются в секции `recorder`, а не в общем RootFG-профиле.
4. **Телеметрия `exec`: файл + реплей + live-дублирование:** ранняя телеметрия
   до старта `recd` остаётся в `execution_manager.jsonl`; после запуска `recd`
   ранние записи реплеятся в `recd`, затем работает live-дублирование; файл
   остаётся durable-каналом, в том числе для диагностики сбоя `recd`.
5. **Общие потоки `recd`:** `exec`, `chronod`, `sm`, `phmd` и приложения
   suite-профиля (через `Iceoryx2Policy`) публикуют стандартные кадры/события
   в run-scoped потоки, которые записывает `recd`; `metricsd`/`traced`/`export`
   остаются потребителями.
6. **`nexigen-hub` исключён** из рассмотрения до глобальной переработки.

Заход 03 (2026-12-23):

7. **Идентичность RootFG — argv (`A1`):** EM резолвит `app_id` из
   `suite.json` (`app_id` или `app`) и передаёт `--app-id <id>` **всем**
   RootFG-демонам (`chronod`, `recd`, `sm`, `phmd`); канал argv по ADR 0004,
   без `NEXIGEN_APP_ID` и без `app_id` в settings. Спека `exec/app-suite` и
   strict-CLI тесты обновляются; расхождение про `NEXIGEN_APP_NAME` в
   `exec/process-supervision` приводится в порядок.
8. **`exec_manager`:** в `SuiteManifest` — поле `exec_manager` (default
   `exec_manager`) как `app_id` `nexigen-exec`; оно участвует в проверке
   уникальности по suite вместе с `app_id` приложений.
9. **Общий suite-level telemetry-профиль (`B1`):** EM из `settings_path`
   генерирует один общий каталог с `logging.json`, `metrics.json`,
   `tracing.json` (env-изолированно); `exec` читает его напрямую, RootFG
   получает путь через `--telemetry-settings`. App-снимок для RootFG не
   создаётся; статические domain-конфиги демонов остаются отдельными.
10. **`recd --config`:** `nexigen-recd` получает JSON-загрузчик `--config`
    для `RecorderDaemonConfig` с precedence «config → CLI overrides»;
    `--telemetry-settings` ему не нужен (достаточно `--config` и `--app-id`).
11. **Секция `recorder` и `recd.json` (`C1`):** в `SuiteManifest` — секция
    `recorder`; `recorder.process` обязателен и указывает на RootFG-приложение.
    EM резолвит `run_id` из `manifest.run_id` и производные run-scoped сервисы,
    генерирует `<instance_dir>/settings/recd.json` и запускает
    `recd --config <path>`; readiness — `--app-name`/`NEXIGEN_APP_NAME`.
12. **Автоматический `--segment` для `chronod`:** EM резолвит
    `time_base.segment` и передаёт `--segment <segment>` приложению из
    `time_base.process`; ручное дублирование в `startup_configs[].args`
    убирается.
13. **Fail-open (вариант 4 + вариант 3):**
    - `recd` остаётся обязательным полем `recorder.process` в RootFG, но
      становится опциональным для готовности RootFG: `RootFG:Startup` и
      `chronod` не блокируются его недоступностью; `chronod` не имеет жёсткой
      зависимости `recd:running`; порядок запуска `recd` первым сохраняется
      как ordering;
    - `chronod` всегда публикует time base и ведёт телеметрию в локальный
      ограниченный spool; при доступном `recd` публикует live, после
      появления/перезапуска `recd` реплеит накопленное с границей replay→live
      и дедупликацией; потери только при переполнении spool; деградация
      видима;
    - обновляются `exec/root-function-group`, `exec/app-suite`/
      `exec/state-client`.

Заход 03 (возобновление, технические детали):

14. **Поля/defaults `recorder`:** секция и `process` обязательны; defaults
    `session_root = <artifacts_path>/<suite_id>/sessions`,
    `max_segment_bytes = 1 GiB`, `retention_bytes = 0`,
    `logs/metrics/traces = true`, `events/video = false`,
    `video_frame_buffer_bytes = 4 MiB`; `service_*` не входят в манифест и
    генерируются из `run_id`; `app_name` — из `spec.app`;
    `time_base_segment` резолвится из `time_base.segment`.
    `recd` переиспользует `TimeBaseReader` + `TimeBaseSessionBridge` на
    100 ms тике (без `TimeBaseClientConfig`), а новый
    `SessionWriter::bind_time_base_epoch` обновляет `session.json` при первой
    привязке; `RecorderDaemonConfig` получает поле `time_base_segment`.
15. **Spool `chronod`:** `<instance_dir>/telemetry-spool`, default `16 MiB`
    (`TimeBaseDaemonConfig`: `telemetry_spool_path`,
    `telemetry_spool_max_bytes`), кольцевой; запись —
    `magic/version | stream_kind | spool_seq | original TransportHeader |
    payload_size | payload_crc32c | raw frame`; при переполнении удаляются
    старые записи и считается `dropped`, при replay публикуется
    предупреждение/метрика `chronod.telemetry_spool_dropped_total`.
    Доступность `recd` — по run-scoped heartbeat/ready-сигналу (500 ms, TTL
    2 s); replay в порядке `spool_seq` с дозаписью новых событий до
    опустошения и затем live; `recd` дедуплицирует по
    `(publisher_id, sequence)`; сбой посреди replay даёт узкое окно дублей,
    отсекаемое правилом, потеря записей в окно смерти `recd` видна через gaps.
16. **Реплей `exec`:** логи `execution_manager.jsonl` → `LogFrame`
    (`mono_ns` → `timestamp_ns`, `app_id = exec_manager`, pid = текущий pid
    EM, `thread_id`/level из JSON, payload ≤ 211 байт, `context_id = 0`);
    граница replay→live — `flush` + `cut` = размер файла (целые строки),
    replay-заголовки детерминированы (`publisher_id` replay-канала,
    `sequence` = номер строки) для дедупликации. Ранние метрики `exec` пишутся
    в локальный raw-frame spool (`MetricFrame` + `TransportHeader`) и
    реплеятся после готовности `recd`; будущие трассы — по той же схеме.
17. **Optional `recd` в RootFG:** `ExecutionStateTracker` помечает
    `recorder.process` как non-gating; `StateClient` запускает его первым
    best-effort, подтверждает `RootFG:Startup` по обязательным app, ошибка
    `recd` не переводит `RootFG` в `Undefined`/failed, EM может ретраить по
    restart-политике; валидация запрещает другим app зависеть от
    `recorder.process` и запрещает `recorder.process` зависеть от других app;
    при остановке/`RootFG:Off` optional-процесс останавливается.
18. **COM-free:** инфраструктурные executable-цели COM-only и не собираются в
    COM-free (`nexigen-chronod` перестаёт быть unconditionally built);
    глобальные COM-free ячейки библиотек и удаление COM-free из
    `quality/test-matrix.tsv`/CI остаются отдельным решением.

Заход 04 (2026-12-23) — `nexigen-recd`:

19. **Self-observability `recd`:** durable self-log
    `<session_dir>/recorder.jsonl` (JSONL-события жизненного цикла/ошибок/
    деградации; открывается после создания сессии, ошибки до неё — `OBS-BOOT`
    в `stderr`; в `SessionWriter` добавляется accessor каталога сессии);
    счётчики в `Recorder`; собственные `MetricFrame` в общий поток не
    публикуются (достаточно heartbeat-статуса + self-log); аварийное
    завершение видно по `session.json::clean_close=false`,
    `nexigen-export verify` и `execution_manager.jsonl`.
20. **Heartbeat/ready:** `RecorderStatus` — POD в модуле `nexigen::recorder`
    (`recorder_status.hpp`; enum состояния — отдельным `recorder_state.hpp`),
    `contracts` не расширяется. Поля: `version`, `state`, `session_id`,
    `heartbeat_seq`, `started_mono_ns`, `stream_mask`, `records_written`,
    `duplicates_skipped`, `gaps_written`, `io_errors`, `time_base_attached`.
    Публикация через `com::Publisher<RecorderStatus>` + companion event:
    `Nexigen/<run_id>/RecorderStatus` (+ `...RecorderStatusEvent`), fallback
    `Nexigen/RecorderStatus` (+ `...Event`) без `run_id`; `max_subscribers=4`,
    `history_size=1`; первый `Recording` после сессии/подписок/`WaitSet`/
    `TimeSync`, затем heartbeat каждые 500 ms из maintenance-цикла, TTL 2 s;
    readiness в EM остаётся через `ApplicationStateReporter`.
21. **Ingestion/dedup/event contract:**
    - фреймы: `recd` ведёт таблицу `(stream_kind, publisher_id)`; первый
      sample baseline; `sequence <= last` — дубликат, sample пропускается и
      считается `duplicates_skipped`; `sequence > last+1` — `GapMarker`
      `IoxRingOverflow`; `RecordHeader.sequence = TransportHeader::sequence`
      (не timestamp); `LogFrame::dropped_counter` — отдельный
      `StreamDiscontinuity`; `lost_before()` больше не источник gap-маркеров
      `recd`; replay сохраняет исходные `publisher_id`/`sequence`;
    - события: контракт — `EventProducer<T>` на run-scoped
      `Nexigen/<run_id>/Events` + `EventHeader` + обязательный
      `SchemaAnnouncer` на `Nexigen/<run_id>/Schema`; recd пишет schema-bearing
      `ComPayload` verbatim; generic envelope — legacy с warning; дедупликация/
      gaps по `(service, app_id, producer_epoch)` (новый epoch — baseline,
      дубликаты пропускаются, gap — `IoxRingOverflow`); `event_ns` — canonical
      projection или `ingest_timestamp_ns`; sample с коротким header
      пропускается, а не обрывает drain-цикл; `PHM SecurityEvent` переводится
      на `EventProducer` в проходе по `PHMD`;
    - `RecorderDaemonConfig::events` default меняется на `true` (и
      `recorder.events` в suite); добавляется `--no-events`, `FlagOptions`
      расширяется; тесты/доки «No enabled stream» и schema-подписки обновляются.

Заход 05 (2026-12-23) — `nexigen-exec`:

22. **Профиль:** EM генерирует `<artifacts_path>/<suite_id>/telemetry/`
    (`logging.json`/`metrics.json`/`tracing.json`, env-изолированно) после
    `settings_digests` до detached supervisor; `exec` читает его; `stop`/
    `status` используют существующий профиль или fallback; одиночные
    CLI-команды — `<cwd>/.nexigen-exec/`. `execution_manager.jsonl` остаётся
    обязательным durable-каналом; имя/путь файлового лога EM не меняются.
23. **Логи/replay/live:** supervisor — единственный владелец replay/live.
    После heartbeat `recd` — `flush` + `cut` по целым строкам, replay строк
    `[0, cut)` как `LogFrame` (правила захода 03), затем live. Replay
    ограниченными порциями на supervisor tick; live откладывается до
    догонки; новые записи во время replay остаются в файле. Live-зеркало —
    `CompositeLogger<FileLogger, Iceoryx2Logger>` с `app_id = exec_manager`;
    `suspend/resume` расширяется на оба worker'а и транспортные handle'ы перед
    `fork`. CLI-записи до `cut` реплеятся, написанные позже — только durable.
    Добавляются `event=telemetry_mirror_degraded` и
    `event=telemetry_replay_completed`.
24. **Метрики:** сохраняются `exec.cpu.throttled_usec.<group>` и
    `exec.supervisor.tick_jitter_us`; добавляются агрегатные счётчики
    `exec.app_launch_total`, `exec.app_exit_total`, `exec.app_failure_total`,
    `exec.app_restart_scheduled_total`, `exec.state_transition_total`,
    `exec.state_transition_failure_total`, `exec.suite_restart_total`,
    `exec.suite_fail_total`, `exec.telemetry_mirror_failures_total`,
    `exec.telemetry_spool_dropped_total`. `ExecutionManagerMetrics` расширяет
    регистрацию/ёмкости provider, сохраняя zero-interval/single-threaded;
    ранний spool метрик —
    `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` (16 MiB, общий
    формат с `chronod`), replay порциями после heartbeat `recd`, затем live;
    `app_id` из `exec_manager`, настройки из suite-профиля `metrics.json`.
25. **Трассы:** T1 — спанов у `exec` в v1 нет (явное «none»); контрольные
    события `ProcessLifecycleEvent` остаются PHM control-каналом
    (`Nexigen/PHM/ExecutionState`), отдельный `Events`-поток EM в v1 не
    вводится.

Заход 06 (2026-12-23) — `nexigen-chronod`:

26. **Отдельная сессия `chronod` убирается:** `chronod` не создаёт
    `SessionWriter`/`TimeBaseSessionBridge`; `chrono.jsonl` остаётся durable
    history, общую сессию пишет `recd` (поздняя привязка `TimeBaseReader` +
    `TimeBaseSessionBridge`). `record_session_path` в `TimeBaseDaemonConfig`
    deprecated и игнорируется с warning; обновляются `smoke_test.sh`,
    `cli_test.sh`, `docs/architecture.md`, `docs/recorder.md`,
    `docs/articles/chrono.md` и спеки.
27. **Метрики `chronod`:** meter `chronod`/`1.0.0`, полный низкокардинальный
    каталог: `chronod.publish_total`, `chronod.clock_read_failures_total`,
    `chronod.publish_latency_ns`, `chronod.time_base_status`,
    `chronod.sync_mode`, `chronod.domains_bound`,
    `chronod.domain_bind_failures_total`, `chronod.domain_uncertainty_ns`,
    `chronod.history_entries_total`, `chronod.history_write_failures_total`,
    `chronod.telemetry_mirror_failures_total`,
    `chronod.telemetry_spool_dropped_total`,
    `chronod.telemetry_replay_records_total`. Точные значения state gauge:
    `NotReady/Ready/Degraded/Lost` и `Standalone/PtpSynced/Holdover`. Для
    history counters — обёртка `HistorySink` в `chronod` или telemetry-free
    счётчики в writer/публикаторе; uncertainty — из `TimeBaseBlock`/accessor.
28. **Трассы/события:** T1 — спанов у `chronod` в v1 нет; `tracing.json`
    игнорируется; отдельный `Events`-поток не вводится.
29. **Spool/логи/runtime:** `TimeBaseDaemonConfig` получает
    `telemetry_spool_path` (пусто → `<instance_dir>/telemetry-spool`) и
    `telemetry_spool_max_bytes` (default 16 MiB); формат/replay/heartbeat/
    дедупликация — по заходам 03–04; нужен общий adapter/hook для стандартных
    `Iceoryx2Logger`/`Iceoryx2MetricSink` (общий с `exec`). Telemetry
    инициализируется до `apply_daemon_runtime`/`mlockall` (worker'ы не на
    RT-ядре и в locked set) либо worker'ам задаётся background affinity;
    `mlockall` failure non-fatal; `--once` без telemetry/spool.
    Self-observability: spool + общая сессия + `chrono.jsonl`, без отдельного
    файла логов; `OBS-BOOT` в `stderr`.

Заход 07 (2026-12-23) — `nexigen-sm`:

30. **Аудит/логи (вариант A):** durable `sm-audit.log` (default
    `<instance_dir>/sm-audit.log`, иначе `/tmp/nexigen-sm-audit.log`; явный
    `--audit-log` приоритетен) + зеркало `TransitionRecord` в `LogFrame`
    (`app_id SM01`, компактное `event=transition ...`, усечение 211 байт)
    через logging-профиль и общий spool/replay; `sm.audit_dropped_total` и
    warning при переполнении/ошибке файла; lifecycle/деградационные события
    (`sm_started`, `sm_stopping`, `em_lifecycle_unavailable`,
    `audit_open_failed`, `telemetry_mirror_degraded`,
    `telemetry_replay_completed`); `OBS-BOOT` до логгера — `stderr`. Audit
    расширяется финальными исходами `drive_pending` (EM-ошибки/таймауты/форс
    SafeState/Off).
31. **Метрики:** meter `sm`/`1.0.0`, синхронный harvest/publish на tick с
    `metrics_flush_interval_ms` (без нового RT-потока): существующие
    `sm.last_transition_duration_us` (Gauge), `sm.arbitration_latency_us`
    (Gauge), `sm.rejected_requests_total`, `sm.emergency_transitions_total`,
    `sm.transition_timeouts_total` (Counter); новые
    `sm.transition_requests_total`, `sm.transition_failures_total`,
    `sm.audit_dropped_total`, `sm.telemetry_mirror_failures_total`,
    `sm.telemetry_spool_dropped_total`, `sm.telemetry_replay_records_total`.
32. **Трассы/события:** T1 — спанов нет, `tracing.json` не используется;
    отдельный `Events`-поток не вводится (audit — `logging`-контур);
    `Nexigen/SM/Health` и StatePublication/TriggerIn/EM-каналы остаются
    control-plane и не дублируются. Будущий типизированный audit — только
    `EventProducer` + `EventHeader` + `SchemaAnnouncer` (контракт захода 04);
    границу log vs Events зафиксировать в OpenSpec change.
33. **Spool/профиль/runtime:** `sm` — COM-only, `--app-id SM01`,
    `--telemetry-settings <suite-profile>`, без `app::TelemetryCore`;
    `SmManifest` получает `telemetry_spool_path` (пусто →
    `<instance_dir>/telemetry-spool`) и `telemetry_spool_max_bytes`
    (default 16 MiB) с JSON/валидацией; telemetry инициализируется до
    `configure_realtime`/`mlockall`/RT-пиннинга либо с `bg_thread` affinity;
    spool/replay/heartbeat/дедупликация — по заходам 03–06. Обновляются
    `sm/manifest`, `sm/telemetry` (Gauge/Counter, tick-публикация, audit final
    outcomes), тесты default audit path и WaitSet timeout 200 ms
    (минимальная гранулярность публикации).

Заход 08 (2026-12-23) — `nexigen-phmd`:

34. **Fault log/логи (вариант A):** durable `phmd-faults.log` (default
    `<instance_dir>/phmd-faults.log` при наличии env, иначе
    `/tmp/nexigen-phmd-faults.log`; явный `--fault-log` приоритетен;
    `--verify-fault-log` — офлайн без telemetry) + зеркало `FaultRecord` в
    `LogFrame` (`app_id PHMD`, `event=fault kind=... process_index=...
    checkpoint_id=... timestamp_ns=...`) через logging-профиль и общий
    spool/replay; `faults.dropped()`/ошибки open/write — warning-лог и
    `phmd.faults_dropped_total`/`phmd.fault_log_write_failures_total`;
    lifecycle/деградационные логи; ошибки до логгера — `OBS-BOOT` stderr.
35. **`SecurityEvent` → `EventProducer` + `SchemaAnnouncer`:**
    `com::EventProducer<SecurityEvent>` на run-scoped
    `Nexigen/<run_id>/Events` + `EventHeader` + `SchemaAnnouncer` на
    `Nexigen/<run_id>/Schema`; legacy `Publisher`+`EventNotifier`
    (`Nexigen/PHM/Security*`) удаляется; публичный helper descriptor'а в `phm`
    (`nexigen.pod.v1`/`jsonschema`), канонический `event_code` — в OpenSpec
    change; при недоступном `recd` — S1: дополнительный warning-лог
    `event=security_event kind=... process=... pid=... uid=...` через
    logging/spool (event-spool не вводим, потерю не принимаем). Один владелец
    — `phmd`; control-plane (`Claim`/`ClaimEvent`, recovery/ack, EM-команды,
    `ExecutionState`, watchdog) не дублируется.
36. **Метрики `phmd` (полный каталог):** meter `phmd`/`1.0.0`, синхронный
    harvest/publish на alive tick через low-level provider/sink:
    `phmd.supervision_ticks_total`, `phmd.processes_supervised`,
    `phmd.processes_expired`, `phmd.checkpoints_accepted_total`,
    `phmd.checkpoint_rejections_total`, `phmd.faults_total` +
    `phmd.faults_alive_total`/`faults_logical_total`/`faults_deadline_total`/
    `faults_unknown_group_total`, `phmd.faults_dropped_total`,
    `phmd.fault_log_write_failures_total`, `phmd.recovery_dispatches_total`,
    `phmd.recovery_failures_total`, `phmd.recovery_rejected_total`,
    `phmd.recovery_ack_timeouts_total`, `phmd.watchdog_feeds_total`,
    `phmd.watchdog_triggers_total`, `phmd.security_events_total`,
    `phmd.security_event_publish_failures_total`,
    `phmd.telemetry_mirror_failures_total`,
    `phmd.telemetry_spool_dropped_total`,
    `phmd.telemetry_replay_records_total`.
37. **Spool/профиль/runtime/трассы:** `PhmManifest` получает
    `telemetry_spool_path` (пусто → `<instance_dir>/telemetry-spool`) и
    `telemetry_spool_max_bytes` (default 16 MiB) с JSON/валидацией — как в
    `SmManifest`; telemetry runtime (включая worker `SchemaAnnouncer`)
    инициализируется до `configure_realtime`/RT-пиннинга (pin+FIFO; mlockall
    сейчас нет) либо worker'ам задаётся `bg_thread` affinity; `phmd` COM-only,
    `--app-id PHMD`, `--telemetry-settings <suite-profile>`, без
    `app::TelemetryCore`; `phm` telemetry-free; трассы T1 — спанов нет,
    `tracing.json` не используется; Events-поток только `SecurityEvent`.

Заход 10 (2026-12-23) — `nexigen-observe`:

38. **Приложение/границы v1:** `tools/nexigen-observe/` — отдельное read-only
    приложение с tool-local библиотеками, C++ backend + встроенный
    статический Web UI на английском (vendored chart lib, без CDN/Node),
    HTTP JSON/SSE, только GET, loopback по умолчанию, token/TLS opt-in,
    headless `--snapshot-json` и offline-режим (тот же UI); независимо от
    `nexigen-hub` (hub исключён до переработки). v1 — один хост, один backend
    на хост; трассы — Phase 2; сбор 1 с, live ring 60 мин с ограничением
    памяти/series. Отдельный опциональный привилегированный
    `tools/nexigen-probe/` — L2 (PMU/cache misses/eBPF/resctrl/offline/
    SMART/GPU и т.п.). Observer не вызывает управляющих действий и не
    подписывается напрямую на per-app readiness/checkpoint/health/claim.
39. **Live-механизм и статусы через `nexigen::com`:** все live-статусы и
    уведомления идут через iceoryx2; файлы — durable-история/offline/
    control-plane; исключение — `chronod::TimeBaseBlock` в POSIX shm
    `/nexigen-timebase-<suite_id>` через `TimeBaseReader`.
    Статусы — `com::Field<T>` + companion `/Event`: EM —
    `Nexigen/<run_id>/EM/Status` (`exec::SuiteStatusSnapshot`, переходы +
    heartbeat 1 Гц/TTL 3 с, bounded apps ≤256, lifecycle/attempt/restarts/
    phase, best-effort); PHM — `Nexigen/<run_id>/PHM/Status`
    (`phm::PhmStatusSnapshot`, переходы + 1 Гц/TTL 3 с, per-process
    `SupervisionStatus`/`HealthState`+reported/claim/last fault/recovery/
    watchdog, checkpoint-freshness); SM —
    `Nexigen/<run_id>/SM/Status` (`SmStatusSnapshot` с bounded
    `{name,state,last_change_mono_ns}`; old `Nexigen/SM/State/<group>`
    удаляется без compat); `RecorderStatus` — только
    `Nexigen/<run_id>/RecorderStatus` + Event, fallback удаляется из
    `platform-daemon-observability`, 500 мс/TTL 2 с.
40. **PHM checkpoint-freshness:** в `PhmStatusSnapshot` на процесс —
    `has_checkpoint`, `suspended`, `checkpoints_accepted_total`,
    `last_checkpoint_id`, `last_checkpoint_mono_ns` (каноническая шкала
    `CLOCK_MONOTONIC_RAW`). PHM обновляет значения внутри на каждом принятом
    checkpoint O(1), но `Field::set` делает только на переходах + 1 Гц
    heartbeat (без Field-записи на каждый checkpoint). При EM
    `Terminating`/`Terminated` — `suspended=true`; при неverified claim
    checkpoint не попадает в freshness (видны `claim_verified=false` и
    `checkpoint_rejections_total`); без supervision — `not_supervised/
    unavailable`, а не `dead`.
41. **Фаза приложения:** отдельный `ApplicationPhase` (`Created`,
    `Initializing`, `Initialized`, `Running`, `Terminating`, `Terminated`,
    `Failed`) — не heartbeat и не замена PHM `ProcessLifecycleState`.
    Приложение шлёт `ApplicationLifecycleEvent` POD (`app`, `app_id`, `pid`,
    `phase`, `detail`, `sequence`, `mono_ns`) через typed `Publisher` +
    `EventNotifier` на `Nexigen/<run_id>/EM/State/<app>` (+ companion event).
    Ранний reporter создаётся сразу после `com::Node` до
    `TelemetryCore::initialize`; есть явные `report_initialized()` и
    `report_ready()` (`Initialized`→`Running`), shutdown
    `Terminating`→best-effort `Terminated`, ошибка — `Failed` с причиной.
    EM остаётся владельцем финального lifecycle/exit/restart, пишет
    `app_phase` в лог и snapshot; observer видит через EM.
42. **Отдельного app heartbeat нет:** liveness = EM state/свежесть snapshot
    (1 Гц/TTL 3 с) + `/proc` (наличие `pid` + `start_ticks`, потоки/cgroup/
    ресурсы) + PHM supervision/checkpoint-freshness. API показывает три
    источника раздельно и `derived` (`alive`/`stale`/`unknown`/конфликт);
    `exited/stopped/failed` — не работает; stale snapshot не выдаётся за
    текущее; observer не вводит свой порог `stalled`, показывает возраст
    checkpoint и `checkpoints_accepted_total`.
43. **Run-scoped namespace (отдельный prerequisite):** будущий change
    `run-scoped-platform-channels`: `SuiteManifest.run_id` обязателен; все
    suite control-plane и observability/status/telemetry каналы получают
    `Nexigen/<run_id>/...`, старые глобальные имена удаляются без
    совместимости; standalone-инструменты вне suite могут сохранять явные
    unscoped имена.
44. **SM и приложение:** приложение читает состояние своей Function Group из
    `SmStatusSnapshot` (`Nexigen/<run_id>/SM/Status`) и при необходимости
    вызывает `TriggerIn` (`Nexigen/<run_id>/SM/TriggerIn`,
    `TriggerRequest`/`TriggerResponse` POD); `Success` — результат арбитража,
    а не завершение перехода EM. SM арбитрирует граф/guards/RootFG gate/
    приоритеты, пишет audit + `LogFrame`, публикует `TransitionPreparation`,
    шлёт `StateCommand` в EM (emergency для `SafeState`), ждёт `StateAck`;
    таймаут/ошибка → форс `SafeState`/`Off`. PHM recovery идёт PHM→SM
    (`RecoveryNotification`/`RecoveryAck`), `RootFG:Off` через `TriggerIn`
    недоступен. Observer читает только `SmStatusSnapshot`, audit/логи/метрики,
    не подписывается на `SM/State/<group>` и не вызывает `TriggerIn`.
45. **Инфраструктурные демоны:** для EM/recd/chronod/SM/PHM observer раздельно
    показывает `process.present`, источник/свежесть статуса, PHM supervision
    (если есть) и `derived` (`alive`/`stale`/`absent`/`unknown`/конфликт).
    Источники: EM — `EM/Status` + logs/metrics + `/proc`; recd —
    `RecorderStatus` + self-log/сессия + `/proc` (опционален, не гейтит
    RootFG/приложения); chronod — `TimeBaseBlock` + `chrono.jsonl` +
    `.nxrec` + логи/метрики; SM — `SM/Status` + `sm-audit.log` + логи/метрики;
    PHM — `PHM/Status` + `phmd-faults.log` + health events + логи/метрики.
    Особая деградация: потеря chronod → `time_base_lost`/UTC unresolved;
    SM unavailable → group states stale/unavailable; PHM unavailable →
    supervision/health unavailable (не Ok); EM unavailable → suite state
    stale, liveness по `/proc`/PHM без выдуманной lifecycle-фазы.
46. **Host/HW:** L1 в observer — read-only `/proc`/`/sys`: interrupts/
    softirqs, IRQ affinity lists/hints, CPU caches, cpufreq/cpuidle,
    microcode/vulnerabilities, NUMA, thermal/hwmon/RAPL/power_supply, EDAC,
    PCI/AER/IOMMU/NVMe, IIO, PTP, USB/block/NIC inventory, DMI, PCIe link/IRQ
    mapping, предупреждения о rate/imbalance/пересечении IRQ с RT-ядрами;
    без записи в `/proc/irq`/sysfs. L2 — `nexigen-probe` (PMU cache
    references/misses L1D/LLC, branch/cycles/instructions,
    `perf_event_open`, resctrl, eBPF per-cgroup network/block/off-CPU, NVMe
    SMART/admin, GPU, offline). L3 — Phase 2 (Redfish/IPMI/BMC/DCGM).
47. **История без второго TSDB:** bounded live ring + read-through `.nxrec`
    (`recorder::SessionTail`: live-читатель с ротацией, CRC, неполным хвостом,
    schema decoding и gap-маркерами; offline `SessionReader` отдельно),
    durable-логи, `metricsd`/`logd`/`traced`; Prometheus/OpenMetrics удаляется
    из платформы (`retire-prometheus-exposition`, заход 12), всё отображение —
    в нативной платформенной консоли; SSE per-client gap/resync; offline
    использует тот же UI.
48. **API/SSE/UI:** `/api/v1/...`, JSON-конверт `schema_version`/
    `generated_mono_ns`/`time_base`, серии `t_mono_ns`/`t_utc_ns` (nullable)/
    `values`/`gaps`; SSE события `entity_delta`, `metric_batch`, `log_batch`,
    `event`, `app_phase`, `gap`, `resync_required`; GET-only; `/healthz`
    (без `/metrics`; Prometheus/OpenMetrics не отдаётся). Страницы UI (English): Overview; Host & Hardware (Interrupts &
    IRQ, Sensors/Power, Inventory); Suites; App/Instance (Overview, Resources,
    Metrics, Logs, Events, Scheduling, Attempts, Manifest); Scheduling &
    Affinity; Logs/Timeline; Sessions/Offline. Для размещения/лимитов —
    desired vs actual (манифест/конфиг vs `/proc`/cgroup/RLIMIT/VmLck и
    `ThreadApplyReport`/service flags).
49. **PHM health и platform prerequisites:** в текущем `phmd` нет подписки
    на per-process health-каналы; prerequisite добавляет health listener,
    `HealthState`+reported в snapshot и лог `health_state_changed`; health пока
    не меняет recovery/watchdog-политику. Accounting cgroups для всех suite-
    приложений (лимиты только где объявлены; accounting failure — деградация,
    budget failure — фатально; cgroup v2 cpu/mem/io/PSI; `cpu.max` CFS-only,
    RT учитывается через `cpu.stat`/`/proc`). `SuiteManifest.run_id`
    обязателен и каналы run-scoped.
50. **Единый runtime-контракт RootFG-демонов (`chronod`/`recd`/`sm`/`phmd`):**
    одинаковые `main_thread`/`bg_thread`/`lock_memory` типа `ThreadSpec`
    (`name`, `cpus` до CPU 1023, `policy` `other|fifo|rr`, `priority` `0`/
    `1..99`, `mode` `best_effort|required`); `bg_thread` — fallback для
    workers, именованные specs (`sm.audit_thread`, `phm.fault_storage_thread`)
    перекрывают его. Дефолты: `sm` — `sm-arbitration` `fifo/85`,
    `phmd` — `phm-monitor` `fifo/80`, оба `best_effort`; `chronod`/`recd` —
    пустой `main_thread` (inherit); эталонные production-конфиги —
    `mode: required`; невалидный `priority` фатален. Порядок: validate →
    workers с `bg_thread` до RT-привязки → apply `main_thread` → readiness/
    status/цикл. `required` — отказ name/affinity/scheduler фатален до
    readiness; `best_effort` — обязательная проверка `ThreadApplyReport`,
    warning `event=thread_spec_warning thread=main ...` и отражение
    `rt_sched_applied`/failed (исправляет текущее молчаливое игнорирование
    отчёта `sm`/`phmd`). `lock_memory` — одинаковый `mlockall` best-effort
    warning + `mlock_applied`; дефолты `chronod`/`sm` true, `phmd`/`recd`
    false. Внешние ограничения — `suite.json` `AppSpec.cpus`/
    `resource_group.cpus` → affinity, `memory_limit_mb` → `RLIMIT_AS`,
    `cpu_quota_us`/`cpu_period_us` → `cpu.max`, `memory_max_mb` →
    `memory.max`, `working_dir`; `allow_rt_priority: true` для RT при root EM
    (несовместимо с non-root `uid`) либо `RLIMIT_RTPRIO`/capabilities/systemd;
    `cpu.max` не ограничивает RT. EM передаёт resolved `background_cpus` всем
    RootFG-демонам (предпочтительно env `NEXIGEN_BACKGROUND_CPUS` + общий
    парсер); приоритет workers `bg_thread.cpus` > переданный
    `background_cpus` > process baseline. CLI `sm --rt-core/--priority`/
    `EASY_SM_RT_CPU_MASK` и `phmd --core/--priority` остаются legacy override
    `main_thread`. В `sm/lifecycle`/`phm/supervision` жёсткое `SHALL
    SCHED_FIFO` заменяется на «согласно `main_thread`, дефолт FIFO с
    сохранённым приоритетом».
51. **Prerequisite changes:** существующий `platform-daemon-observability`
    (заход 09) не смешивается с новыми; отдельно созданы
    `run-scoped-platform-channels`, `platform-status-snapshots`
    (status-снимки/фаза/freshness/PHM health/SessionTail/accounting cgroups) и
    `rootfg-daemon-runtime-placement` (единый runtime-контракт, тесты,
    эталонный `suite.json`), а также feature changes `nexigen-observe` и
    `nexigen-probe` (заход 11). Все six changes имеют
    proposal/design/specs/tasks и проходят `openspec validate --strict`; код
    не менялся. Открытые detail-вопросы захода 10 закрыты в design/specs:
    `health_service` default `<service_name>/health`, claim gating остаётся
    opt-in по `expected_uid`, `HealthState::Error/Critical` не меняют
    recovery/watchdog policy, layouts/формат `NEXIGEN_BACKGROUND_CPUS`/
    accounting hierarchy зафиксированы.

52. **Prometheus удалён из плана:** `retire-prometheus-exposition` удаляет
    `prometheus_render`, `exposition_buffer`, `metric_http_server`/`http_front`,
    HTTP-поля `MetricDaemonConfig` и мёртвый `MetricAggregator`; `metricsd`
    остаётся history-only, старые HTTP-ключи JSON игнорируются, а observer не
    имеет `/metrics` и Prometheus/OpenMetrics-экспорта. Все визуализации —
    нативные в `nexigen-observe`.
53. **Breaking метрики:** `metrics-observable-labels` вводит
    `contracts::MetricLabels` (8 labels, key ≤15, value ≤127, константы без
    магических чисел, reserved `app/meter/metric/version/pid/unit`),
    `ObservableCounter<uint64_t/double>` с абсолютным `observe`,
    `DescriptiveStatistics::last_value` (`Cumulative`/`ResetOnRead`, точный
    SingleThreaded, MT — документированный порядок слотов), `MetricValidity`/
    `MetricGapReason` + `gap_start/end/lost_count` в `MetricRecord`,
    explicit `Iceoryx2MetricSink::publish_frame/publish_batch`. `MetricFrame`
    (~5664 B), `.nxrec` format v4 без v1-fallback, spool payload 8192/version 2;
    новые public headers и ADR 0101.
54. **`nexigen-metrics-bridge`:** unprivileged suite-managed tool;
    `metrics_bridge` в `SuiteManifest` + generated `metrics_bridge.json`;
    non-gating RootFG, запуск только после свежего `RecorderStatus::Recording`.
    L1 из `/proc`/`/sys` (default sample 1000 мс, 100–2000; publish 5000 мс,
    1000–60000), L2 от `nexigen-probe` как единственный unprivileged probe-клиент.
    Meter `host`/1, labels `source/entity/cgroup/device`; база+opt-in detail;
    фиксированный каталог + lazy cap `max_series=128`; gauge-метрики —
    `DescriptiveStatistics<SingleThreaded,Readable,ResetOnRead>` с
    `last_value` (одна серия на метрику, без `.window`), счётчики —
    `ObservableCounter`, probe health — `StateGauge`; opt-in `.lifetime` —
    отдельный `Cumulative`. `ProbeBatch` coalesce latest с записью всех точек
    в window stats; gap/reset-кадры с reason/bounds/lost через explicit sink
    API. Self-логи/self-метрики (`bridge.*`) только через COM в `Log`/`Metrics`
    → `recd`, без своего self-log файла; общий `TelemetrySpool`/replay при
    временной недоступности recorder. Худший `.nxrec` при 128 series/5 с ≈
    520 МБ/ч.
55. **Observer:** прямой probe-клиент series убран; observer read-only
    подписывается на `Nexigen/<run_id>/Metrics` + `MetricsEvent`; `TimeSeries`
    расширяется optional `min/max/stddev/count` arrays (`values` = `last_value`),
    gap-кадры → `SeriesGap`, freshness TTL = `max(3 × metrics_bridge.publish_
    interval_ms, 5 s)` (fallback 15 с), ring slot 64 B (~28 MiB при 128×3600).
    Локальный L1-коллектор observer остаётся для деталей/предупреждений/
    inventory, числовые series идут от bridge; probe health приходит через
    `StateGauge`/validity/freshness; observer не линкует `nexigen_probe_protocol`.
56. **Changes и порядок применения:** созданы
    `retire-prometheus-exposition`, `metrics-observable-labels`,
    `nexigen-metrics-bridge`; обновлены активные `nexigen-probe` и
    `nexigen-observe`. Порядок: retire → labels/observable → probe (протокол) →
    bridge → observe. Все проходят `openspec validate --strict`; код ещё не
    менялся. Подробности —
    [`explorations/12-metrics-bridge-and-observable-labels.md`](explorations/12-metrics-bridge-and-observable-labels.md).

57. **`nexigen-probe` placement и resource limits (заход 13):**
    `ProbePlacementConfig` задаёт `default` и per-role CPU sets/apply modes для
    `main`, source-коллекторов (`pmu`/`resctrl`/`ebpf`/`nvme`/`gpu`),
    `dispatcher`, `endpoint`, `offline_writer`; используется
    `runtime::CpuSet`/`ThreadSpec`/`WorkerThread`, все потоки фиксируются на
    `SCHED_OTHER` priority 0 (без RT, чтобы `cpu.max` применялся). 
    `ProbeResourceLimitsConfig` задаёт lowering-only `RLIMIT_AS` (до
    preallocation) и `RLIMIT_NOFILE` (до открытия fd), проверяемые против
    startup allocation/fd-плана и inherited hard limit. Cgroup v2 constraints
    (`expected_path`, `cpu.max`, `memory.max`, `pids.max`) только читаются
    read-only из унаследованной cgroup, созданной systemd/launcher; probe не
    пишет cgroup и остаётся standalone privileged tool вне suite
    `exec/resource-groups`. `ProbePlacementStatus`/`ProbeResourceLimitsStatus`
    входят в `ProbeHealthStatus`; `BestEffort`/`Required` ошибки видны в
    масках/статусе или фатальны до endpoint.
58. **Терминальная интроспекция `nexigen-probe` (заход 13):**
    read-only CLI-режимы в том же бинарнике: `--status` (health + client
    aggregates), `--clients`, `--metrics`, `--values`, `--watch`; используют
    `--config` IPC-настройки, не поднимают источники/endpoint, не требуют
    root, проходят тот же token/`SO_PEERCRED`/handshake и помечают query
    соединение `self_query`. Фильтры `--source/--metric/--entity/--cgroup/
    --device`, `--format json|table` (default JSON), `--values` листает
    `next_cursor`; `--watch` печатает JSON-lines `ProbeBatch`/`Gap`/`Health`
    до SIGINT. Ошибки endpoint/auth/version/query exit non-zero с redacted
    diagnostic.
59. **Протокол и latest-values cache (заход 13):**
    `ProbeRequestKind` расширен append-only `ListMetrics`, `ListClients`,
    `QueryValues`; `ProbeRequest` получил `cursor`/`limit`; добавлены
    bounded fixed-layout типы `ProbeMetricCatalog(Entry)` (<=64),
    `ProbeClientList/Status` (<=16, peer identity/flags/queue/timestamps/
    enqueued-sent-dropped batch+byte counters/gaps/resyncs),
    `ProbeValueSnapshot/MetricValue` (страницы <=64, 23064 B). Диспетчер
    владеет preallocated latest-values таблицей (hard cap 8192 × 360 B
    ≈ 2.95 MiB worst case, входит в memory plan/`RLIMIT_AS`) для
    `QueryValues` и `Resync`: обновляется на sample/gap без fabricating
    zero, overflow виден в health, запрос значения не запускает sampling.
    В `ProbeHealthStatus` добавлены client aggregates и
    `latest_values_dropped_total`; catalog/client/value ответы идут через
    существующий bounded client queue без аллокаций на hot path.
    Изменения закреплены в `openspec/changes/nexigen-probe/`
    (`proposal.md`, `design.md`, три delta-спеки, `tasks.md`).

60. **`nexigen-metrics-bridge` и `nexigen::metrics` (заход 14):**
    meter `host`/1 — каталог, meter `bridge`/1 — `bridge.*` self-серии (вне
    `max_series`) и счётчики `Iceoryx2Logger`. `MetricProviderConfig`:
    `collect_interval=0` (нет отдельного harvester-потока),
    `publish_unchanged=true`, capacities выводятся из фиксированного каталога +
    `max_series` + self-серий, проверяются `validate()` и предрегистрацией с
    fail-fast `InvalidArgument`/`BufferFull` до sink start. Порядок:
    `com::Node` → `Iceoryx2MetricSinkConfig` (`app_id`, run-scoped
    `Nexigen/<run_id>/Metrics`, buffer) → `Iceoryx2MetricSink::start()` →
    `MetricProvider(config, sink)` → meters/instruments → `Iceoryx2Logger`.
    `collect_now()` и explicit `publish_frame`/`publish_batch` вызываются
    только на collector thread; sink/provider ошибки видны и не теряются молча.
61. **Логирование и профиль (заход 14):**
    bridge читает `logging.json`/`metrics.json` из `--telemetry-settings`
    через `logging::load_logging_settings` и `metrics::load_metrics_settings`,
    применяет profile level/throttle/spam/sink settings и переопределяет
    run-scoped `Nexigen/<run_id>/Log`/`Metrics`, `app_id`, effective
    `threads.logger`; `Iceoryx2Logger::initialize(cfg, bridge_meter, spool)`
    получает meter и optional spool, runtime-логи идут только через logging
    (без private file), pre-sink ошибки — structured `OBS-BOOT` stderr.
    `TelemetrySpoolConfig` (`path`, `max_bytes`, effective `worker_thread`)
    открывается до sink/logger; ошибка open — warning/`bridge.spool.errors_total`
    + live-продолжение; counters/logs/close на shutdown.
62. **Время и timestamp-контракт (заход 14):**
    EM пишет resolved `time_base_segment` и `telemetry_settings_path` в
    `metrics_bridge.json`; bridge вызывает `chrono::TimeBaseClock::attach` при
    непустом сегменте (ошибка/отсутствие/`CorruptData`/uncalibrated → warning,
    `bridge.time_base_attached=0`, `bridge.time_base_errors_total`, монотонный
    режим, retry <=1 Hz до первого успеха по заходу 15; detach при stop). Все L1/окна/гэпы —
    `chrono::Timestamp`/`StampSource` в `CLOCK_MONOTONIC_RAW`; probe
    `t_mono_ns`/`gap start/end/lost_count` сохраняются; UTC только из
    `TimeBaseClock::utc_from_canonical` (`utc_resolved=false` при отсутствии),
    без `CLOCK_REALTIME`/`steady_clock`/fabricated UTC. `MetricProvider`
    `collect_now()` задаёт window stamp/UTC, sink переносит stamp в
    `MetricFrame.timestamp_ns`.

63. **EM lifecycle phases `nexigen-metrics-bridge` (заход 15):**
    EM уже вёл bridge как optional/non-gating RootFG-процесс, но явных
    application phases не было. Bridge создаёт
    `app::ApplicationLifecycleReporter` на `com::Node` с generated
    `run_id`/`app_id`/`app_name`/`em_state_service`
    (`Nexigen/<run_id>/EM/State/<app>`) и публикует `Created` →
    `Initializing` → `Initialized` → `Running` → `Terminating` →
    best-effort `Terminated`, при fatal — `Failed` с bounded reason;
    периодического heartbeat нет. Ошибки reporter логируются/считаются в
    `bridge.em_report_failures_total` и не блокируют telemetry/shutdown;
    EM дренирует существующий `EM/State/<app>` subscriber в
    `SuiteStatusSnapshot.phase`/`phase_reported` и `app_phase` logs без
    gating RootFG. `metrics_bridge.json` получает валидированные
    `run_id`/`app_name`/`em_state_service`/`phm_checkpoint_service`/
    `phm_health_service` в run scope.

64. **PHM health/checkpoint `nexigen-metrics-bridge` (заход 15):**
    Bridge открывает `phm::SupervisedEntity` на generated
    `phm_checkpoint_service` (`Nexigen/<run_id>/PHM/<app_id>`) и
    `phm_health_service` (`<checkpoint>/health`) до spool/sink/worker;
    ошибка открытия валит startup до публикации. Health маппится:
    `Ok` — норма, `Warning` — live degradation (time base, probe L2, L1/
    spool/publish ошибки, BestEffort placement), `Error` — fatal/required
    сбой после открытия; `Critical` в v1 не эмитится (bridge не
    safety-critical), health информационный и recovery не запускает.
    Health обновляется на transitions и каждом publish tick; checkpoint
    id `1` отправляется с фиксированного 1 Hz таймера collector WaitSet
    независимо от sample/publish intervals (без нового потока), поскольку
    `phmd` использует общий alive tick = минимум
    `alive_reference_cycle_ms` по manifest. Ошибки отправки логируются/
    считаются (`bridge.phm.health_report_errors_total`/
    `checkpoint_errors_total`) и повторяются на следующем соответствующем
    tick без блокировки публикации. `SupervisedEntity` без `ClaimConfig`
    не открывает claim-канал и не использует group-state read/trigger;
    `PhmManifest` пример: checkpoint `1`, `health_service`, без
    `expected_uid`, `safety_critical:false`, явный `RestartProcess` (пустой
    `recovery_rules` эскалирует в SM, watchdog reset/SafeState не
    используются). Self-метрики `bridge.phm.health_state` и EM/PHM error
    counters всегда admitted вне `max_series`.
65. **Закрытые implementation-time пробелы bridge (заход 15):**
    - **Capacities:** одна `constexpr` таблица фиксированных инструментов
      `F_kind` (self/logger, включая 6 logger counters) управляет
      регистрацией и capacity: `max_meters=2`, `max_counters=F_counter`,
      `max_gauges=F_gauge`, `max_statistics=max_series+F_statistics`,
      `max_observable_counters=max_series+F_observable_counters`,
      `max_states=max_series+F_states`, histograms `0`. Startup memory plan
      учитывает registry block (≈5 MiB при 128, ≈32–34 MiB при 1024) +
      spool; `validate()`/предрегистрация fail-fast.
    - **Time base:** непустой `time_base_segment` — attach на старте,
      при ошибке монотонный режим/warning/`bridge.time_base_errors_total`
      на попытку и retry не чаще 1 Гц на холодном tick до первого успеха,
      затем stop; пустой сегмент — no-op без warning/error; после attach
      только generation refresh, без detach/re-attach для unresolved;
      `detach()` при stop только если attached.
    - **Probe UTC:** `t_mono_ns`/gap bounds канонические; probe
      `t_utc_ns`/`utc_valid_bits` в v1 игнорируются (не timestamp, не UTC,
      не cross-check/fallback); UTC только из `TimeBaseClock`.
    - **PHM-политика:** no `Critical`, health не влияет на recovery;
      manifest entry с explicit `RestartProcess`, `safety_critical:false`,
      без `expected_uid`; `safety_critical` в текущем `phmd` не влияет на
      recovery, поэтому важны `recovery_rules`.
    Артефакты обновлены в `openspec/changes/nexigen-metrics-bridge/`
    (proposal/design D3a/D4a/D4b/D4d/D7/D8, delta-спеки, tasks);
    подробности —
    [`explorations/15-metrics-bridge-em-phm-reporting.md`](explorations/15-metrics-bridge-em-phm-reporting.md).

66. **Стек реализации `nexigen-observe` (заход 16):**
    зафиксирован C++23 backend (CMake 4.2, `-fno-exceptions`, `core::Result`,
    `nlohmann/json` 3.12.0, tool-local static libs под `NEXIGEN_BUILD_OBSERVE`,
    без нового module/rank и без `nexigen_hub`/`nexigen_probe_protocol`);
    read-only `nexigen::com`/`chrono::TimeBaseReader`/`recorder::SessionTail`
    + bounded `/proc`/`/sys` парсеры; собственный tool-local epoll HTTP/1.1 +
    SSE сервер с bounded-очередями, GET-only и auth. TLS — опциональный
    system OpenSSL 3, auto-detect (`find_package(OpenSSL 3 QUIET)` →
    `NEXIGEN_OBSERVE_HAS_TLS` только в HTTP target), TLS runtime opt-in,
    TLS-тесты условны по наличию OpenSSL. Web UI — vanilla ES2022
    JS/HTML/CSS без Node/React/Vue/TypeScript, vendored **uPlot 1.6.32**
    (MIT, commit `e995b061e9fc5476a6d862cd2fb2ebc7452ca012`, pinned
    SHA-256 файлов), Python asset embedder, `fetch` streaming SSE с
    Bearer-заголовком. Хранение — preallocated RAM ring/seqlock +
    read-through `.nxrec`/JSONL, без второго TSDB; тесты — CTest, fixtures,
    golden JSON, allocation traps, ASan/TSan и существующие quality gates.
    Подробности —
    [`explorations/16-observe-implementation-stack.md`](explorations/16-observe-implementation-stack.md).

67. **Собственное логирование и placement/limits `nexigen-observe` (заход 17):**
    - **Логирование:** файл JSONL через `logging::FileLogger`
      (`app="observe"`, `RotationSchedule::None`, size-сегменты
      `observe.N.jsonl`, default 64 MiB, retention `max_files=8`/
      `max_total_bytes=512 MiB`, oldest-first удаление на writer-потоке,
      активный файл не удаляется, чужие файлы/symlinks не трогаются) —
      работает без time base. Retention и optional `worker_thread` в
      `FileLoggerConfig`/`ConsoleLoggerConfig` добавляет отдельный
      prerequisite change `logging-file-retention-placement` (без нового
      public header/module/tool).
    - **Каталог логов:** `logging.directory` (default `./logs/observe`,
      ≤511 байт) — единственное write-исключение read-only контракта:
      нормализуется и проверяется вне monitored run/session/artifact путей,
      `/`, `/proc`, `/sys`, `/proc/irq`, `/sys/fs/cgroup`; symlink
      отклоняется; остальные наблюдаемые пути не изменяются.
    - **Консоль в observe:** не `ConsoleLogger`/stdout, а bounded
      `ObserveConsoleRing` (8 shards × 256 slots × 1024 B + heads ≈2 MiB,
      `alignas(64)`, per-role wait-free SPSC overwrite shards/seqlock,
      UTF-8-safe truncation ≤960 B, no heap) + top-level UI-страница
      **Console**, `GET /api/v1/observe/logs` (cursor/level/limit/gap) и
      SSE `observe_log` (фильтр уровня, пауза/автоскролл, gap/resync, без
      clear/delete). Runtime-логи дублируются в файл и ring; `stdout`
      остаётся чистым для `--snapshot-json`, `OBS-BOOT`/ошибки до логгера —
      в `stderr`.
    - **Конфиг/placement/limits:** optional `--config <path>` (strict JSON
      `ObserveConfig`, precedence `CLI > config > defaults`) с секциями
      `logging`, `threads`, `resources`; CLI overrides для лог-настроек;
      роли `threads.main`/`collector`/`http`/`file_logger` (`ThreadSpec`,
      `BestEffort` warning vs `Required` abort; отдельных `console_logger`/
      `log_retention` потоков нет); `memory_limit_bytes`/`max_open_files` —
      lowering-only `RLIMIT_AS`/`RLIMIT_NOFILE` после проверки стартового
      плана (~40.5 MiB default с console ring/headroom, fd-план) и
      inherited hard limits; read-only cgroup v2 audit (`expected_path`,
      `cpu.max`, `memory.max`, `pids.max`), без записи cgroup; `FIFO`/`RR`
      требуют `allow_rt_priority=true` и unbounded inherited `cpu.max`,
      cgroup не пишется; `mlockall`/`RLIMIT_FSIZE`/`RLIMIT_CPU` в v1 нет.
    - **Артефакты:** создан `openspec/changes/logging-file-retention-placement/`;
      обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
      и delta-спеки `tools/nexigen-observe`, `observe/http-api`,
      `observe/web-ui`; обновлены `README.md`/`reasoning.md` идеи.
      Подробности —
      [`explorations/17-observe-logging-and-placement.md`](explorations/17-observe-logging-and-placement.md).

68. **Адаптивность UI и настройки `nexigen-observe` (заход 18):**
    - **Экраны/layout:** целевые desktop/laptop ≥1024 CSS px + HiDPI/zoom;
      breakpoints `wide` ≥1600 (sidebar 220–260 px, auto-grid до 3 колонок),
      `standard` 1280–1599 (до 2 колонок), `compact` 1024–1279 (sidebar
      свёрнут/overlay, 1 колонка); ниже 1024 — best-effort fallback без
      mobile-дизайна. CSS Grid/Flex/`minmax(0,1fr)`/`clamp()`/`rem`/`100dvh`/
      container queries, системные шрифты; `ResizeObserver` на uPlot-графиках
      с throttled `requestAnimationFrame` `setSize` без перезагрузки данных;
      горизонтальный скролл только внутри таблиц/кода; `prefers-reduced-motion`.
    - **Темы:** `auto|dark|light` на CSS-переменных; `auto` через
      `prefers-color-scheme`; ранний внешний embedded `theme-init.js` в
      `<head>` применяет сохранённую тему до первой отрисовки без inline
      script (CSP); uPlot перерисовывает цвета осей/серий при смене темы.
    - **Настройки:** client-only `localStorage` ключ
      `nexigen.observe.ui.v1`, JSON v1:
      `theme`, `density`, `sidebar.mode`, `charts.columns`,
      `tables.page_size`, `console.min_level`, `console.autoscroll` (≤16 KiB);
      missing/storage error → defaults + in-memory fallback + soft-notice;
      битый JSON/неизвестная версия → defaults; неизвестные ключи игнорируются,
      неверные поля сбрасываются к default; запись debounce 100–250 ms;
      `storage` event синхронизирует вкладки; `Reset to defaults` очищает
      ключ. Auth token/секреты в `localStorage` не пишутся (token — память/
      `sessionStorage`).
    - **State/prefs/read-only:** страница/suite/app/панель/фильтры/период —
      в URL hash/history (deep-link); `localStorage` только устойчивые prefs;
      приоритет URL > prefs > auto/default. Top-level страница **Settings**
      (Appearance/Layout/Console/Connection/Reset), изменения применяются
      сразу; нет write-API/контролов записи `ObserveConfig`/наблюдаемых
      процессов/файлов; client-local preference edit/reset — допустимое
      UI-действие, не нарушающее read-only контракт. Drag-and-drop/dock-
      редактор и resizable-панели в v1 не вводятся.
    - **Артефакты:** обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
      и delta-спеки `observe/web-ui`/`tools/nexigen-observe`;
      подробности —
      [`explorations/18-observe-ui-responsiveness-and-settings.md`](explorations/18-observe-ui-responsiveness-and-settings.md).

69. **4K, масштабирование UI и live-индикаторы `nexigen-observe` (заход 19):**
    - **4K/breakpoints:** добавлен `ultrawide` ≥2560 CSS px (sidebar
      260–300 px, auto-grid до 4 колонок); `wide` 1600–2559 — до 3,
      `standard` 1280–1599 — до 2, `compact` 1024–1279 — 1 колонка/свёрнутый
      sidebar; ниже 1024 — best-effort.
    - **Масштаб:** в `nexigen.observe.ui.v1` добавлен `ui.scale` — `"auto"`
      (default) или число 0.8–2.0 (шаг 0.05; пресеты 100/125/150/175/200%).
      Применяется через root font scale/`rem`/`em`/CSS-переменные (не
      `transform: scale()`): шрифты, отступы, контролы, таблицы, sidebar,
      inline SVG-иконки (`currentColor`, `1em`); uPlot перерисовывает
      размеры шрифтов/линий без перезагрузки данных и учитывает DPR.
      `auto`: при `devicePixelRatio <= 1.0` и ширине ≥2560 px —
      `clamp(width/2560, 1.0, 1.5)` (3840→1.5, 3200→1.25, 2560→1.0); при
      DPR > 1 — 1.0 (без двойного масштабирования поверх OS/browser zoom);
      пересчёт при resize/DPR change, ручной выбор приоритетнее.
    - **Header-индикаторы:** постоянно видимый stream-индикатор
      браузер↔observe (`connecting/connected/reconnecting(attempt/delay)/
      disconnected/unauthorized/offline`) и сводка read-only источников
      (EM/PHM/SM/Recorder/Metrics/TimeBase/Host L1/optional Bridge/Probe) с
      existing fresh/stale/absent/unavailable/conflict/degradation и
      last-update age (server mono/UTC; unresolved UTC → mono); `/proc`/`/sys`
      — available/degraded/unavailable, не фиктивное «connected»;
      offline/snapshot live-источники unavailable/offline.
    - **Счётчики:** client-side counters since page open (не persisted):
      `log_records`/`log_batches`, `metric_frames`/`metric_points`,
      `status/events`/`entity_deltas`, `observe_logs`, `gaps`, `resyncs`,
      `reconnects`, last update; totals + rate по 5-секундному окну
      (`performance.now()` только для UI-метринга, не время событий);
      reconnect не сбрасывает totals, gap/resync отдельно; при отсутствии
      данных — `—`/unavailable; DOM throttled ~1–2 Гц, `aria-live` только на
      смену состояния, текст+иконка+цвет (не только цвет).
    - **API:** `GET /api/v1/overview` расширяется аддитивным read-only
      массивом `sources` (`id`, `state`, `fresh`, `last_update_mono_ns`,
      nullable `last_update_utc_ns`, `age_ms`/TTL-метаданные); новых
      write/control endpoint'ов нет.
    - **Артефакты:** обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
      и delta-спеки `observe/web-ui`/`observe/http-api`;
      подробности —
      [`explorations/19-observe-ui-scaling-and-live-indicators.md`](explorations/19-observe-ui-scaling-and-live-indicators.md).

## 5. Риски и открытые вопросы

- Риск дублирования владельцев событий на стыке уровней (платформа уже
  считает часть метрик, приложение может посчитать их повторно).
- Не определены единые ключи корреляции (`run_id`, `instance_id`, `trace_id`,
  `span_id`, `app_id`, `pid`, device/domain id), границы HW-наблюдаемости,
  владельцы сводных метрик/диагностик и основная эксплуатационная картина
  (`nexigen-recd`-сессия, `metricsd`/`traced`/`export`, durable-артефакты).
- Механика общего spool-адаптера для стандартных `Iceoryx2Logger`/
  `Iceoryx2MetricSink` (chronod/exec/sm/phmd), детали fork-safety
  `CompositeLogger`, порогов replay-порций и `SecurityEvent`
  schema/event_code — в OpenSpec change.
- Все пять инфраструктурных компонентов (`recd`, `exec`, `chronod`, `sm`,
  `phmd`) разобраны; платформенная часть вынесена в OpenSpec change
  [`platform-daemon-observability`](../../../openspec/changes/archive/2026-12-24-platform-daemon-observability/proposal.md)
  (`proposed`, 2026-12-23). Заход 10 спроектировал `nexigen-observe`, заход
  11 создал `run-scoped-platform-channels`, `platform-status-snapshots`,
  `rootfg-daemon-runtime-placement`, `nexigen-probe`, `nexigen-observe`, а
  заход 12 добавил [`retire-prometheus-exposition`](../../../openspec/changes/archive/2026-12-24-retire-prometheus-exposition/proposal.md),
  [`metrics-observable-labels`](../../../openspec/changes/archive/2026-12-24-metrics-observable-labels/proposal.md)
  и [`nexigen-metrics-bridge`](../../../openspec/changes/nexigen-metrics-bridge/proposal.md),
  обновив probe/observe. Все changes проходят `openspec validate --strict`; код
  не менялся. Дальше — ревью и последовательный `/opsx-apply`:
  `retire-prometheus-exposition` → `metrics-observable-labels` → `nexigen-probe`
  → `nexigen-metrics-bridge` → `nexigen-observe` (read-only `Metrics`, без
  прямого probe-клиента).
- Детали захода 10 закрыты в changes (`health_service` default
  `<service_name>/health`, claim gating opt-in по `expected_uid`,
  `HealthState::Error/Critical` не меняют recovery/watchdog policy, layouts
  POD/`NEXIGEN_BACKGROUND_CPUS`/accounting hierarchy).
- Для `nexigen-metrics-bridge` контрактные вопросы закрыты (заход 15):
  EM phases, PHM health/checkpoint с 1 Hz, `F_kind + max_series`
  capacities, time-base retry <=1 Гц, ignored probe `t_utc_ns`, no
  `Critical` + explicit `RestartProcess`. Остаются только
  implementation-time проверки memory plan и пример `PhmManifest` в
  `docs/metrics-bridge.md`.
- Для `nexigen-observe` стек реализации зафиксирован (заход 16): C++23 +
  собственный epoll HTTP/SSE, vanilla JS + uPlot 1.6.32, OpenSSL 3
  auto-detect/opt-in TLS, read-only com/shm/recorder, без второго TSDB.
  Логирование и placement/limits закрыты (заход 17): файл+retention+UI-ring
  консоль, JSON `--config` с `logging`/`threads`/`resources`, lowering-only
  rlimits и read-only cgroup audit, RT-opt-in. UI-адаптивность и настройки
  закрыты (заход 18): desktop/laptop ≥1024 CSS px + HiDPI/zoom, адаптивный
  layout/sidebar/auto-grid, ResizeObserver для uPlot, темы auto/dark/light,
  client-only `localStorage` profile `nexigen.observe.ui.v1` (theme/density/
  sidebar/charts/tables/console), URL state отдельно от preferences,
  Settings-страница без write-API/секретов. 4K/масштабирование и
  live-индикаторы закрыты (заход 19): `ultrawide` ≥2560 px, `ui.scale`
  (`auto`/0.8–2.0) через rem/em/токены и inline SVG, header
  stream/source-индикаторы, клиентские счётчики логов/метрик/событий
  (totals/rate), аддитивный read-only `sources` в `/api/v1/overview`.
  Сначала применяется prerequisite `logging-file-retention-placement`, затем
  `nexigen-observe`.
- Оставшиеся широкие вопросы (корреляция/HW/сводные сигналы, L3 Phase 2,
  глобальная матрица COM-free) — в идее на следующие заходы.
