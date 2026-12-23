# Заход 01 — scope and gaps

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** заземлиться в текущих подсистемах наблюдаемости, тайм-базе и
HW-доменах, приложениях, платформенных демонах и потребителях; зафиксировать
реальные разрывы между «Platform / HW / Apps» и выбрать рамку для дальнейшего
обсуждения.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md` и
  `reasoning.md` (состояние идеи на этапе заведения).
- `openspec list --json` и `openspec list --specs --json`: активных change нет;
  история идей — только `suite-platform-orchestration`.
- Спеки и документация: `docs/observability-embedding.md`,
  `docs/adr/0005-observability-embedding.md`, `docs/architecture.md`,
  `docs/nexigen-hub.md`, `docs/recorder.md`, `docs/exec-suite.md`;
  OpenSpec specs `app/telemetry-layout`, `core/app-id`, `core/diagnostics`,
  `logging/log-record`, `metrics/snapshot-format`, `metrics/metric-sinks`,
  `metrics/metrics-daemon`, `tracing/span-context`,
  `tracing/trace-propagation`, `recorder/telemetry-capture`,
  `recorder/export`, `chrono/time-domain`, `chrono/time-base`,
  `hw/can/bus`, `canopen/observability`, `exec/logging`, `sm/telemetry`,
  `phm/health-channel`.
- Код: `include/nexigen/{app,logging,metrics,tracing,chrono,core,com,exec,sm,phm,recorder,hw,canopen}`,
  `src/{app,logging,com,exec,tracing}`, `tools/nexigen-{exec,sm,phmd,chronod,recd,metricsd,traced,logd}`,
  примеры `examples/integration/...` и тесты `tests/tracing/trace_propagation_test.cpp`.

## Что проверено

- `TelemetryCore` создаёт логгер, метрики и трассировку в порядке time base →
  logging → metrics → tracing и передаёт `TelemetryIdentity{app_name, app_id}`
  в политики (`include/nexigen/app/detail/telemetry_core_impl.hpp`).
- `RunIdentity` читается из `NEXIGEN_RUN_ID`, `NEXIGEN_RUN_DIR`,
  `NEXIGEN_INSTANCE_ID`, `NEXIGEN_INSTANCE_DIR` и используется для путей и
  имен сервисов; в wire-кадрах телеметрии его нет (`app/telemetry-layout`).
- `LogFrame` (256 B), `MetricFrame` и `SpanFrame` (384 B) несут `app_id` и
  `pid`; `SpanFrame` также `trace_id`, `span_id`, `parent_span_id`. В
  `LogFrame` поле `context_id` зарезервировано и всегда `0`
  (`include/nexigen/logging/log_frame.hpp`,
  `include/nexigen/metrics/metric_frame.hpp`,
  `include/nexigen/tracing/span_frame.hpp`).
- `EventHeader` (80 B) несёт `sequence_id`, `timestamp_ns`, `producer_epoch`,
  `ingest_timestamp_ns`, `domain_epoch`, `native_ticks`, `event_code`,
  `hardware_event_code`, `hardware_sequence`, `domain_id`, `flags`, `app_id`.
  Полей `pid`, `trace_id`, `span_id` нет
  (`include/nexigen/com/event/event_header.hpp`).
- `HardwareEvent<T>` — фиксированный элемент ISR→gateway с `native_ticks`,
  `domain_epoch`, `hardware_event_code`, `hardware_sequence`, `domain_id` и
  payload (`include/nexigen/com/event/hardware_event.hpp`).
- `TraceHeader` (32 B) и `make_trace_header()` определены в
  `include/nexigen/tracing/trace_header.hpp` и описаны в
  `tracing/trace-propagation`, но в General-коде транспорта не используются:
  поиск по `include/nexigen/com`, `src/com`, `include/nexigen/app`, `src/app`
  не находит ни одного применения; вручную их используют только
  `examples/integration/suite_2_apps`, `examples/integration/simulation_suite`
  и тесты `tests/tracing/trace_propagation_test.cpp`.
- `nexigen-exec` пишет собственный `execution_manager.jsonl` через
  `FileLogger` (`exec/logging`) и публикует метрики EM в run-scoped сервис с
  `app_id = EXEC` (`src/exec/control/execution_manager_metric_sink_com.cpp`).
- `nexigen-sm` ведёт audit-лог в отдельный файл, держит `SmMetrics` как
  атомарные счётчики; в `run_loop` они не публикуются в metrics-транспорт
  (на тике отправляется только health-checkpoint).
- `nexigen-phmd` пишет отдельный fault log и публикует
  `Nexigen/PHM/SecurityEvent`; общего telemetry-контура нет.
- `nexigen-chronod` намеренно построен на `nexigen::chrono` без
  `TelemetryCore` (комментарий в `tools/nexigen-chronod/main.cpp`), публикует
  time-base в shared memory и историю в `chrono.jsonl`.
- `DiagnosticSource` содержит только `Chrono`, `Metrics`, `Tracing`
  (`include/nexigen/core/diagnostic_source.hpp`).
- `nexigen-hub` читает файловые потоки run/suite/app/instance/attempt, не
  декодирует метрики и трейсы (`docs/nexigen-hub.md`).
- `nexigen-recd` пишет одну `.nxrec`-сессию из iceoryx2-потоков с `run_id`,
  каналами по `(app_id, stream)` и привязкой к time base
  (`recorder/telemetry-capture`).
- `nexigen-metricsd` агрегирует `(app, meter, metric)` и отдаёт Prometheus с
  labels `app/meter/version/pid` (`metrics/metrics-daemon`).

## Найденные факты и разрывы

1. **Идентичность уровней не единая.** `run_id`/`instance_id` не попадают в
   кадры телеметрии; `app_id` — только 16-байтовый код приложения; HW-устройства
   идентифицируются через `domain_id`/имя домена и имя шины/канала, но не через
   общий идентификатор наблюдаемости.
2. **Нет сквозной корреляции сигналов.** `trace_id`/`span_id` есть только в
   трейсах и в опциональном `TraceHeader` для pub-sub; в логах, метриках и
   `EventHeader` их нет (в `EventHeader` также нет `pid`).
3. **Платформенные демоны разобщены.** `exec` — свой файл + метрики в общий
   сервис; `sm` — свой audit-файл, счётчики не публикуются; `phmd` — свой
   fault log + security event; `chronod` — свой shared memory + history и
   архитектурно не должен зависеть от `TelemetryCore`.
4. **HW-наблюдаемость не оформлена как уровень.** Есть сильный фундамент
   времени (`EventHeader`/`HardwareEvent`/time-base) и CAN/CANopen-телеметрия,
   но историю time-base, `com`-события и метрики `canopen.<bus>` связывают
   только время и соглашения имён; общей модели HW-событий, деградаций и их
   связи с платформой/приложениями нет.
5. **Две картины наблюдения.** Live `nexigen-hub` смотрит файлы, а
   `nexigen-recd` пишет потоковую сессию из iceoryx2; нет общей модели записи
   и сопоставления этих представлений.
6. **Диагностика не покрывает уровни.** `DiagnosticSource` ограничен
   `Chrono`/`Metrics`/`Tracing`; нет источников/полей для platform-демонов,
   HW и прикладных подсистем.

## Рассмотренные варианты и решения

- **Вариант A — сквозной контракт наблюдаемости поверх существующих
  подсистем.** Общая модель идентичности/корреляции и правила для трёх уровней
  без нового telemetry-слоя. Плюсы: переиспользует `TelemetryCore`,
  `logging`/`metrics`/`tracing`/`diagnostics`, `recd`/`metricsd`/`traced` и
  `suite-platform-orchestration`; сохраняет независимость `chronod` и правило
  «один владелец на событие». Минусы: нужно договориться о ключах корреляции и
  границах владения, чтобы не дублировать счётчики/логи.
- **Вариант B — отдельный platform/HW telemetry-слой.** Плюсы: явная граница
  для HW и единая точка сбора. Минусы: риск дублирования существующих
  демонов/подсистем, нарушение layering и бутстрапа time-base, нагрузка на hot
  path.
- **Вариант C — только точечные доработки без общей модели.** Плюсы: минимальные
  изменения. Минусы: не закрывает межплатформенную и межуровневую корреляцию,
  разрывы на стыках остаются.

Предварительная рекомендация — **вариант A**, но решение не подтверждено
пользователем; статус идеи остаётся `exploring`.

## Открытые вопросы

- Что входит в «HW Observability»: только time-base и аппаратные домены или
  также CAN/шины/устройства/датчики?
- Нужна ли сквозная корреляция через `trace_id`/`span_id` в логах, метриках и
  HW-событиях, или достаточно `run_id`/`instance_id`/time base?
- Должны ли платформенные демоны писать в общие потоки, или им нужен отдельный
  platform-профиль с явными адаптерами (с учётом независимости `chronod`)?
- Кто владелец сводных метрик и диагностик на стыке уровней при правиле «один
  владелец на событие»?
- Что считается основной эксплуатационной картиной: `nexigen-hub`,
  `nexigen-recd`-сессия или обе с общим контрактом?

## Следующий шаг

Обсудить с пользователем границу «HW Observability» и модель корреляции;
затем зафиксировать целевую рамку (вероятно, вариант A) и перейти к
`explorations/02-*.md` с конкретизацией контракта и примеров.
