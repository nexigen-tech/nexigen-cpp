# Заход 12 — Host metrics bridge, наблюдаемые метрики и удаление Prometheus

**Status:** `done`
**Дата:** 2026-12-24

**Цель захода:** спроектировать путь системных/host-метрик от `nexigen-probe` и
`/proc`/`/sys` до `nexigen::metrics`/`.nxrec`/`metricsd`/`nexigen-observe`,
включая bounded labels, наблюдаемые счётчики, gap/validity и наблюдаемую
статистику; удалить Prometheus/OpenMetrics как внешний инструмент визуализации
и зафиксировать изменения в OpenSpec-артефактах.

## Проверенные факты

- `MetricIdentity` хранил только четыре `char[64]` (`meter_name`,
  `meter_version`, `metric_name`, `unit`); `MetricRecord` — union с
  `HistogramSnapshot` (~4192 B), из-за чего `MetricFrame` был фиксированным
  **4488 B**; `kTelemetrySpoolMaxPayload = 4608 B` оставлял всего 120 B запаса.
- `MetricFrame` — POD для `Iceoryx2MetricSink` → `Nexigen/<run_id>/Metrics`;
  `recd` пишет его в `.nxrec`, `metricsd` — в `metrics_history.jsonl`,
  `nexigen-export`/`SessionReader`/`SessionTail` декодируют встроенный
  descriptor `nexigen.metrics.MetricFrame`.
- `MetricProvider`/`Meter` — единственный путь создания инструментов;
  `MetricProviderConfig` задаёт per-kind capacity, `counters`/`gauges` — 64 по
  умолчанию; `publish_unchanged` управляет change-detection.
- `DescriptiveStatistics<Concurrency, Access, Reset>` уже поддерживает
  `Cumulative` и `ResetOnRead`, `record(double)`, `count/min/max/mean/stddev`,
  double-buffered MT-слоты; `last_value` отсутствовал.
- `Counter` синхронный (`inc/add`, `uint64_t`), `Gauge` — `int64_t`/`double`;
  отдельного абсолютного наблюдаемого счётчика не было.
- `nexigen-metricsd` до захода 12 рендерил Prometheus и отдавал `GET /metrics`
  через `ExpositionBuffer` + `MetricHttpServer`/`HttpFront`; его
  `MetricAggregator` использовался только для Prometheus-среза и после
  удаления рендера стал мёртвым (history пишет сырые окна кадров).
- `nexigen-metricsd` и `nexigen-recd` — run-scoped потребители
  `Nexigen/<run_id>/Metrics`; `platform-daemon-observability` уже даёт
  `TelemetrySpool`/replay и COM telemetry-профиль.
- `nexigen-probe` (pass 10/11) — опциональный privileged L2-сервер на
  `probe-protocol` (`ProbeBatch` до 64 точек на серию, `ProbeGapMarker`,
  `ProbeHealthStatus`, `ProbeSeriesLabels` = source/entity/cgroup/device/
  metric/unit) с default sampling 1 Гц.
- `nexigen-observe` (pass 10/11) — read-only C++ backend + встроенный Web UI,
  HTTP JSON/SSE, GET-only, live ring 60 мин/1 с, `max_series=128`; изначально
  имел прямой probe-клиентский адаптер и `/metrics` Prometheus-экспорт.
- `SuiteManifest`/EM уже умеют RootFG-процессы, `--app-id`,
  `--telemetry-settings`, generated `recd.json` и non-gating `recorder.process`;
  `StateClient`/`Status` отслеживают `RecorderStatus`.

## Принятые решения

1. **Prometheus/OpenMetrics удаляется из платформы.** Вся визуализация —
   нативная консоль `nexigen-observe`; `nexigen-metricsd` остаётся
   history-only (`metrics_history.jsonl`) и не имеет HTTP-слушателя.
   Создан prerequisite
   [`retire-prometheus-exposition`](../../../../openspec/changes/retire-prometheus-exposition/proposal.md):
   удаляются renderer, exposition buffer, HTTP server/front, HTTP-поля
   `MetricDaemonConfig` и мёртвый `MetricAggregator`; старые HTTP-ключи JSON
   игнорируются как неизвестные; `max_metrics` остаётся ёмкостью окна/
   подписчика; ADR 0100 фиксирует `header_ratio 1.363 -> 1.366`.
2. **Bounded labels в `nexigen::metrics`.** Отдельный публичный
   `contracts/metric_labels.hpp`: `max_metric_labels = 8`, длина ключа
   `15`, значения `127` (+1 под NUL), константы без магических чисел;
   `MetricLabels { count; keys[8][16]; values[8][128]; }` = **1153 B**
   (без `reserved[7]`), `MetricIdentity` = **1409 B**. Каноническая
   сортировка/уникальность, зарезервированы канонические ключи
   `app/meter/metric/version/pid/unit`; Prometheus-специфичные ключи не
   резервируются. `Meter::create_*` получает optional labels; уникальность —
   `(meter_name, metric_name, labels)`.
3. **Полностью breaking формат.** Выбран один новый layout без v1-совместимости:
   `MetricFrame` ≈ **5664 B** (labels + gap/validity поля), `kFormatVersion = 4`
   (старые `.nxrec` → `UnsupportedFormat`, удаляется legacy v2 video fallback),
   `kTelemetrySpoolMaxPayload = 8192`, `kTelemetrySpoolVersion = 2` (старый
   spool не реплеится), descriptor `nexigen.metrics.MetricFrame` version 2.
   Spool-память растёт на ~448 KiB на инстанс (`4 shard × 32 slot`).
4. **`ObservableCounter`.** Добавляется в тот же breaking prerequisite:
   `ObservableCounter<ValueType=uint64_t|double, Concurrency, Access>` с
   абсолютным `observe(value)` (не дельта), `MetricKind::ObservableCounter`
   после `State`, `Meter::create_observable_counter`,
   `MetricProviderConfig::max_observable_counters`, JSON/diagnostics/formatter.
   Reset/уменьшение/нефинитное значение не превращается в дельту — bridge
   публикует gap/validity.
5. **`DescriptiveStatistics::last_value`.** В `StatisticsSnapshot`/`WelfordState`
   добавляется `last_value`: SingleThreaded точен; `Cumulative` хранит последнее
   принятое значение; `ResetOnRead` очищает вместе с окном (`count == 0` — нет
   значения); игнорируемые non-finite не обновляют. MultiThreaded — последний
   непустой merged slot в документированном порядке, без глобального atomic на
   горячем пути. `MetricFrame` от этого не растёт (union ограничен histogram).
   Это позволяет одному gauge-инструменту нести `last_value` (текущее) и
   window/lifetime `min/max/mean/stddev/count`, не дублируя метрики.
6. **Gap/validity metadata.** В `MetricRecord` добавляются `MetricValidity`
   (`Valid`/`Gap`/`Unavailable`), `MetricGapReason` (`None`, `BufferOverflow`,
   `SourceUnavailable`, `CounterReset`, `Backpressure`, `Resync`,
   `InvalidSample`, `Overflow`, `InternalError`), `gap_start_ns`, `gap_end_ns`,
   `lost_count`; gap-кадры сохраняют identity/labels и не подменяют значение
   нулём.
7. **Архитектура bridge — вариант B, L1 в bridge + L2 в probe.** Privileged
   `nexigen-probe` остаётся L2-only; новый unprivileged
   `tools/nexigen-metrics-bridge/` (`nexigen-metrics-bridge`) собирает L1 из
   `/proc`/`/sys` и является единственным unprivileged probe-клиентом,
   конвертирует L1/L2/probe health в `MetricFrame` и публикует в
   `Nexigen/<run_id>/Metrics`. Observer больше не имеет прямого probe-клиента
   для series и не линкует `nexigen_probe_protocol`; probe health приходит
   через `StateGauge` (`probe.lifecycle`, `probe.source.state`) и
   validity/freshness.
8. **Типизированный каталог и семантика конвертации.** Meter `host`/version `1`;
   labels `source/entity/cgroup/device`; все gauge-подобные значения идут через
   `DescriptiveStatistics<SingleThreaded, Readable, ResetOnRead>` с
   `last_value` (без суффикса `.window`); монотонные счётчики —
   `ObservableCounter<uint64_t/double>`; статусы probe — `StateGauge`;
   opt-in lifetime — отдельный `DescriptiveStatistics<Cumulative>` с
   суффиксом `.lifetime`. `ProbeBatch` коалесцируется до последней точки за
   тик, но все точки записываются в window statistics; счётчики coalesced/
   dropped видны в health. Gap/reset-кадры публикуются через новый явный API
   `Iceoryx2MetricSink` (`publish_frame`/`publish_batch`), valid-значения — через
   `MetricProvider::collect_now()`; bridge работает в одном потоке с
   `collect_interval=0`. Неизвестные метрики отбрасываются со счётчиком, не
   создают инструмент.
9. **Каталог и cadence.** Фиксированный каталог известных метрик + lazy
   регистрация серий под жёстким `max_series=128` (1–1024), overflow → health/
   lost без вытеснения существующих серий; фиксированный небольшой набор
   `bridge.*` self-серий всегда admitted вне пользовательского бюджета.
   Базовый L1: CPU usage/load, memory total/available/used/cached/buffers/swap,
   aggregate disk read/write, aggregate net bytes/errors/dropped, thermal max,
   power package/battery; per-CPU/per-device/per-interface/per-sensor/IRQ —
   opt-in. Default L1 sampling **1000 мс** (границы **100–2000 мс**), publish
   **5000 мс** (границы **1000–60000 мс**). При 128 сериях и 0.2 Гц худший
   объём `.nxrec` ≈ **520 МБ/ч** (сегмент 1 GiB ≈ 2 ч).
10. **Suite integration и lifecycle.** `SuiteManifest` получает опциональную
    секцию `metrics_bridge` (`process`, `probe_socket`, `probe_token_file`,
    `max_series`, `sample_interval_ms`, `publish_interval_ms`, `detail`,
    `lifetime_stats`); EM генерирует `<instance_dir>/settings/
    metrics_bridge.json` с run-scoped сервисами, app_id, probe settings,
    профилями и spool path/size и запускает non-gating RootFG-процесс
    **только после свежего `RecorderStatus::Recording`**. При недоступности
    recorder до старта bridge не запускается; после старта recorder loss
    покрывается общим `com::TelemetrySpool`/replay. Ошибка/перезапуск bridge
    не валят RootFG.
11. **Self-observability bridge.** Без собственного `metrics_bridge.jsonl`:
    логи идут через `Iceoryx2Logger`/`LogFrame` в `Nexigen/<run_id>/Log`,
    self-метрики (`bridge.*`) — через Meter `bridge` в
    `Nexigen/<run_id>/Metrics`; оба sink используют общий spool/replay; `recd`
    сохраняет всё в `.nxrec`. Секреты probe-токена redacted; ошибки старта —
    structured stderr.
12. **Observer live path.** Observer подписывается read-only на
    `Nexigen/<run_id>/Metrics` (+ `MetricsEvent`), принимает точки по приходу
    `MetricFrame` с его timestamp (без дублирования 1-секундным таймером).
    `DescriptiveStatistics` отображается как одна серия: `values` = `last_value`,
    опциональные aligned arrays `min/max/stddev/count`; gap-кадры создают
    `SeriesGap`; freshness TTL = `max(3 × metrics_bridge.publish_interval_ms,
    5 s)` из `suite.json`, fallback 15 с. Ring slot `MetricPointSlot` растёт с
    32 до 64 B (128×3600 → ~28 MiB), live model ~30.5 MiB; observer local L1
    collector остаётся для детальной Host & Hardware картины/предупреждений/
    inventory, а числовые metric series идут от bridge. `TimeSeries` API
    расширяется статистическими массивами.

## Созданные / обновлённые артефакты

### Новые OpenSpec changes

1. [`retire-prometheus-exposition`](../../../../openspec/changes/retire-prometheus-exposition/proposal.md) —
   удаление Prometheus/OpenMetrics, HTTP-front и `MetricAggregator` из metrics/
   metricsd; `metricsd` history-only; observer больше не планирует `/metrics`.
2. [`metrics-observable-labels`](../../../../openspec/changes/metrics-observable-labels/proposal.md) —
   breaking prerequisite: bounded labels, `ObservableCounter`,
   `DescriptiveStatistics::last_value`, gap/validity metadata, `MetricFrame`/
   `.nxrec` v4/spool v2, explicit sink API; новые public headers и ADR 0101.
3. [`nexigen-metrics-bridge`](../../../../openspec/changes/nexigen-metrics-bridge/proposal.md) —
   новый suite-managed unprivileged bridge: L1/L2 конвертация, типизированный
   каталог, cadence, gap/health, generated config, recorder-gated launch,
   COM self-observability/spool, `exec/app-suite`/`exec/root-function-group`
   дельты; ADR 0102 на public `MetricsBridgeConfig`.

### Обновлённые активные changes

- [`nexigen-probe`](../../../../openspec/changes/nexigen-probe/proposal.md):
  probe остаётся L2-only; его unprivileged клиент — `nexigen-metrics-bridge`;
  observer не линкует `nexigen_probe_protocol` и не подключается к probe socket
  для series; обновлены build/CMake (`NEXIGEN_BUILD_BRIDGE`), tasks и
  protocol/absence-сценарии.
- [`nexigen-observe`](../../../../openspec/changes/nexigen-observe/proposal.md):
  убран `/metrics` и прямой probe-клиент; добавлены read-only `Metrics`/
  `MetricsEvent`, `TimeSeries` stats arrays, TTL из `suite.json`, 64-байтовый
  `MetricPointSlot`, bridge/probe health через `StateGauge`, UI-сценарии
  статистики/пустых окон, обновлены prerequisites/impact/tasks.

### Изменения идеи

- [`README.md`](../README.md) — список changes, решения захода 12, ссылка на
  этот протокол, следующий шаг.
- [`reasoning.md`](../reasoning.md) — подтверждённые выводы и порядок changes.
- [`docs/platform-ideas/README.md`](../../README.md) — индекс идей обновлён
  ссылками на новые changes.

## Открытые вопросы / следующие шаги

- Ревью и последовательный apply в порядке:
  `retire-prometheus-exposition` → `metrics-observable-labels` →
  `nexigen-probe` → `nexigen-metrics-bridge` → `nexigen-observe`.
- В `nexigen-metrics-bridge` implementation уточнить финальные имена/единицы
  всех L1/L2 catalog-метрик, per-family caps opt-in детализации и точные
  поля generated `metrics_bridge.json`; ADR-номера 0100/0101/0102
  синхронизировать с фактическим состоянием `docs/adr/`.
- Проверить фактические размеры/offsets после реализации labels/gap/
  `last_value` (`MetricFrame` ~5664 B) и обновить pinned тесты/descriptor/
  configure fixtures; подтвердить измеренные `public_headers`/`header_ratio`
  в ADR 0101/0102.
- Реализовать smoke-проверку объёма `.nxrec` при 5 с/128 series и убедиться,
  что recorder retention/metricsd quota/docs предупреждают о бюджете.
- L3 (Redfish/IPMI/BMC/DCGM), schema v1 reader, компактный frame без
  histogram-union и точный multi-point backlog-путь остаются вне scope.

## Проверка артефактов

- `openspec validate retire-prometheus-exposition --strict` — valid.
- `openspec validate metrics-observable-labels --strict` — valid.
- `openspec validate nexigen-metrics-bridge --strict` — valid.
- `openspec validate nexigen-probe --strict` — valid.
- `openspec validate nexigen-observe --strict` — valid.
- `scripts/run-quality-gates.sh` / полный matrix — на этапе реализации changes,
  не в planning-заходе.
