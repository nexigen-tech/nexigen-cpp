# Заход 14 — `nexigen-metrics-bridge`: метрики, логирование и время на инфраструктуре nexigen

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** проверить, что `nexigen-metrics-bridge` опирается на штатные
модули `nexigen::metrics`, `nexigen::logging`, `nexigen::chrono` и `nexigen::com`,
и закрепить недостающие контракты/сценарии/задачи в OpenSpec change.

## Контекст и вход

- Прочитаны `README.md` идеи, `reasoning.md`, заход 12
  (`explorations/12-metrics-bridge-and-observable-labels.md`) и заход 13.
- Проверены артефакты `openspec/changes/nexigen-metrics-bridge/`:
  proposal, design, delta-спеки `tools/nexigen-metrics-bridge`,
  `exec/app-suite`, `exec/root-function-group`, `com/telemetry-spool`,
  `logging/iceoryx2-logger`, tasks.
- Сверено с фактическими API:
  - `include/nexigen/metrics/metric_provider.hpp`,
    `metric_provider_config.hpp`, `iceoryx2_metric_sink_config.hpp`,
    `metric_frame.hpp`, `metric_batch_snapshot.hpp`,
    `src/metrics/provider.cpp` (stamp/UTC в `collect_now()`);
  - `include/nexigen/logging/settings.hpp`, `logger_options.hpp`,
    `iceoryx2_logger.hpp`, `src/logging/settings.cpp`;
  - `include/nexigen/metrics/metrics_settings.hpp`,
    `src/exec/suite/suite_telemetry_profile.cpp` (генерация `logging.json`/
    `metrics.json`, run-scoped service names);
  - `include/nexigen/chrono/timestamp.hpp`, `stamp_source.hpp`,
    `time_base_clock.hpp`, `time_base_block.hpp`;
  - `src/app/telemetry_core.cpp` (`TimeBaseClock::attach`/`detach`);
  - `include/nexigen/exec/suite/suite_manifest.hpp` (`time_base_segment`,
    `time_base_process`, `SuiteManifest` validation).

## Что проверено

- `nexigen::metrics` уже даёт весь нужный транспорт и типы:
  `MetricProvider`/`MetricProviderConfig`, `Meter`, `ObservableCounter`,
  `DescriptiveStatistics`, `StateGauge`, `Iceoryx2MetricSinkConfig`,
  `Iceoryx2MetricSink` с `publish_frame`/`publish_batch`,
  `MetricBatchSnapshot.stamp/utc_ns/utc_resolved`, `MetricFrame` (5664 B),
  `MetricRecord` gap-поля.
- В `src/metrics/provider.cpp` `collect_now()` сам ставит
  `MetricBatchSnapshot.stamp = chrono::Timestamp::now()` и пытается получить
  UTC через `chrono::TimeBaseClock::utc_from_canonical`; без
  `TimeBaseClock::attach()` UTC всегда `utc_resolved=false`.
- `nexigen::logging` предоставляет `load_logging_settings`, `Settings`,
  `Iceoryx2LoggerConfig`/`Iceoryx2Logger::initialize(cfg, meter, spool)` и
  `TelemetrySpool`-tap; `Iceoryx2LoggerConfig` уже расширен на `worker_thread`
  в этом change.
- `nexigen::metrics::load_metrics_settings` даёт `metrics::Settings` с
  `MetricProviderConfig` и `sinks.iceoryx2`, но дефолтные ёмкости
  (`max_statistics=32`, `max_gauges=64`, `max_observable_counters=64`,
  `max_states=16`, `max_counters=64`) меньше, чем нужно bridge при
  `max_series=128..1024` + `bridge.*`.
- `nexigen::chrono::TimeBaseClock` требует явного `attach(segment)` (как в
  `TelemetryCore`); `SuiteManifest.time_base_segment` резолвится EM
  (например `/nexigen-timebase-<suite_id>` при наличии `time_base.process`).

## Найденные разрывы

1. **Время в артефактах bridge отсутствовало:** не было
   `chrono::Timestamp`/`StampSource`, `TimeBaseClock::attach/detach`,
   `time_base_segment`, `utc_resolved`, правил для `t_mono_ns`/`t_utc_ns` и
   gap-bounds probe. `MetricProvider` сам брал `Timestamp::now()`, но bridge
   не привязывал time base и не описывал единый timestamp-контракт.
2. **Метрики не были привязаны к конкретным API:** не было
   `MetricProviderConfig` (capacities/`collect_interval=0`/`publish_unchanged`),
   `Iceoryx2MetricSinkConfig`/`com::Node`/`start()`, meter `host`/1 vs
   `bridge`/1, порядка binding/invalid capacity/sink errors и правил
   `publish_frame`/`publish_batch`/`collect_now`.
3. **Логирование было только упомянуто:** не было
   `load_logging_settings`/`metrics::load_metrics_settings` из
   `--telemetry-settings`, использования `logging::Settings` полей
   (`initial_log_level`/throttle/spam/`sinks`), явного
   `Iceoryx2LoggerConfig`/app_id/run-scoped service/worker placement и
   `initialize(cfg, bridge_meter, spool)`; не был описан порядок
   `TelemetrySpool` open/use/close и ошибки open.
4. **Не было тестов/задач** на time-base attach, UTC-unresolved, probe
   timestamps, provider capacity exhaustion, sink/logger init failures и
   spool lifecycle.

## Решения

- **Metrics:** `host`/1 — каталог host/L2; `bridge`/1 — `bridge.*` self-series
  (вне `max_series`) и счётчики `Iceoryx2Logger`; `MetricProviderConfig`
  выводит ёмкости из каталога + `max_series` + self-series,
  `collect_interval=0`, `publish_unchanged=true`, `background_cpus`; валидация
  и предрегистрация fail-fast с именем capacity/instrument до открытия sink.
  Порядок: `com::Node` → `Iceoryx2MetricSinkConfig`/`Iceoryx2MetricSink`/
  `start()` → `MetricProvider(config, sink)` → метры/инструменты →
  `Iceoryx2Logger::initialize(cfg, bridge_meter, spool)`; `collect_now()` и
  `publish_frame`/`publish_batch` только на collector thread.
- **Logging:** из `--telemetry-settings` читать `logging.json` и `metrics.json`
  через `logging::load_logging_settings`/`metrics::load_metrics_settings`;
  применять level/throttle/spam/sink settings; переопределять run-scoped
  `Nexigen/<run_id>/Log`/`Metrics`, `app_id`, effective `threads.logger`;
  `Iceoryx2Logger::initialize(cfg, bridge_meter, spool)`; runtime-логи только
  через `nexigen::logging`; pre-sink ошибки — structured `OBS-BOOT` stderr;
  file-sink секция профиля не используется, своего файла нет.
- **Spool:** открывать `TelemetrySpoolConfig` (`path`, `max_bytes`,
  `worker_thread = effective threads.spool`) до sink/logger; ошибка open —
  warning/self-metric и live-продолжение без spool; counters
  appended/replayed/dropped → `bridge.*`/логи; закрывать после flush/quiesce.
- **Time:** EM пишет resolved `time_base_segment` и `telemetry_settings_path`
  в `metrics_bridge.json`; bridge вызывает `chrono::TimeBaseClock::attach`
  (пустой сегмент — без attach; ошибка/отсутствие/`CorruptData` —
  warning/`utc_resolved=false` + bounded retry on cold tick; detach при
  остановке). L1 sample/window/gap stamps — только
  `chrono::Timestamp`/предзаполненный `StampSource` в домене
  `CLOCK_MONOTONIC_RAW`; probe `t_mono_ns` и gap `start/end/lost_count`
  сохраняются; `t_utc_ns` не подменяет canonical-домен; `utc_ns` только из
  `TimeBaseClock::utc_from_canonical`; никаких `CLOCK_REALTIME`,
  `steady_clock` или fabricated UTC.
- **Наблюдаемость:** добавлены `bridge.time_base_attached`,
  `bridge.time_base_errors_total`, `bridge.spool.errors_total`; провалы
  `collect_now()`/publish учитываются в `bridge.publish.dropped_total`.

## Открытые вопросы

- Точную формулу/запас per-kind ёмкостей `MetricProviderConfig` для
  `max_series=1024` и всех self-серий откалибровать при реализации; общий
  контракт (derived + validate + fail-fast до sink start) зафиксирован.
- Нужно ли bridge когда-либо использовать `t_utc_ns` из probe для валидации
  расхождения с `TimeBaseClock` — в v1 canonical monotonic является
  источником истины, UTC остаётся производным от time base.
- Повторный attach time base на cold tick ограничен/без блокировки; точные
  интервалы и число попыток уточнить в реализации.

## Следующий шаг

- Артефакты `nexigen-metrics-bridge` дополнены:
  - в `design.md` — D2 generated config (`time_base_segment`,
    `telemetry_settings_path`), D4b metrics provider/sink/meters, D4c logging/
    profile/`Iceoryx2Logger`, D4d time-base/timestamps, spool lifecycle;
  - в `specs/tools/nexigen-metrics-bridge/spec.md` — 5 новых требований
    (metrics provider/sink, capacities/failure, logging/profile, spool lifecycle,
    time-base/timestamp) со сценариями;
  - в `specs/exec/app-suite/spec.md` — `Metrics bridge infrastructure config`
    (segment/profile paths/generation/validation);
  - в `tasks.md` — задачи 2.3, 3.4, 3.6–3.9 и тесты 4.2/4.4;
  - в `expected-facts.tsv` обновлены before/after.
- Следующий active change после bridge — `nexigen-observe`; prerequisites и
  `nexigen-probe` уже в архиве/на closeout (см. идею/индекс).
