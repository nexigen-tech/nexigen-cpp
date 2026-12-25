# Заход 15 — `nexigen-metrics-bridge`: уведомления EM о фазах и PHM `health_service`

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** проверить, предусмотрено ли уведомление EM о
состояниях `nexigen-metrics-bridge`, закрепить отчёты `health_service`
для PHM, чтобы `phmd` видел здоровье bridge, и закрыть оставшиеся
implementation-time пробелы контракта.

## Контекст и вход

- Проверены артефакты `openspec/changes/nexigen-metrics-bridge/`
  (`proposal.md`, `design.md`, delta-спеки `tools/nexigen-metrics-bridge`,
  `exec/app-suite`, `exec/root-function-group`, `tasks.md`,
  `expected-facts.tsv`).
- Сверено с фактическими API и контрактами:
  - `include/nexigen/app/application_lifecycle_reporter.hpp`,
    `include/nexigen/contracts/application_lifecycle_event.hpp`,
    `openspec/specs/app/application-phase/spec.md`;
  - `src/exec/control/control_host_com.cpp` — EM уже открывает
    `Subscriber<ApplicationLifecycleEvent>` на
    `Nexigen/<run_id>/EM/State/<app>` и обновляет
    `SuiteStatusSnapshot.phase`/`phase_reported`, лог `app_phase`;
  - `include/nexigen/phm/supervised_entity.hpp`,
    `include/nexigen/phm/health_channel.hpp`,
    `include/nexigen/phm/checkpoint.hpp`,
    `openspec/specs/phm/health-channel/spec.md`,
    `openspec/specs/phm/manifest/spec.md`,
    `openspec/specs/phm/status-snapshot/spec.md`;
  - `tools/nexigen-phmd/main.cpp` — `phmd` открывает health listener на
    `resolve_health_service(process)` (`health_service` или
    `<service_name>/health`) в том же WaitSet и обновляет
    `HealthState`/`reported`; один общий alive tick с периодом
    `min(alive_reference_cycle_ms)` по manifest; health-состояния не
    меняют supervision/recovery/watchdog; `safety_critical` парсится, но
    `apply_recovery()` его не использует;
  - `include/nexigen/metrics/metric_provider_config.hpp`,
    `include/nexigen/metrics/detail/{kind_registry,layout,registry_slot}.hpp`,
    `src/metrics/provider.cpp` — per-kind capacity pools, единый
    aligned-блок, `SlotMeta=1464 B`, `MetricRecord=5632 B`, logger создаёт
    6 `Counter`-инструментов;
  - `include/nexigen/chrono/time_base_clock.hpp`,
    `src/chrono/time_base_clock.cpp`, `tools/nexigen-recd/main.cpp` —
    `TimeBaseClock::attach` идемпотентен, не проверяет калибровку,
    `utc_from_canonical` возвращает `nullopt` при некалиброванном блоке;
    `recd` повторяет attach на холодном цикле;
  - `tools/probe-protocol/include/nexigen/tools/probe/protocol/probe_series_envelope.hpp`,
    `tools/nexigen-probe/src/{probe_platform,probe_l2_source}.cpp` —
    `t_mono_ns` из `CLOCK_MONOTONIC_RAW`, `t_utc_ns` отдельно из
    `CLOCK_REALTIME` (`utc_valid_bits` — валидность);
  - `src/exec/control/execution_manager_launch.cpp` — EM передаёт
    `NEXIGEN_RUN_ID`/`NEXIGEN_APP_NAME` в дочерние процессы;
  - `src/exec/control/execution_manager.cpp` — `metrics_bridge.json`
    генерируется EM; `metrics_bridge` уже non-gating.

## Что выяснено

1. **EM lifecycle был предусмотрен только со стороны супервизора.**
   EM уже отслеживал `metrics_bridge` как optional RootFG-процесс
   (`ProcessLifecycleState`/restart/awaiting recorder), но явные
   `ApplicationLifecycleEvent` фазы (`Created`/`Initializing`/
   `Initialized`/`Running`/`Terminating`/`Terminated`/`Failed`) для
   bridge не были описаны. У bridge нет `app::Application`/`TelemetryCore`,
   поэтому нужен прямой `app::ApplicationLifecycleReporter` на общем
   `com::Node`.
2. **PHM health не был заложен.** В артефактах был только probe health
   (`StateGauge` `probe.lifecycle`/`probe.source.state`), но не PHM
   `HealthState` самого bridge и не `health_service`. PHM-контракт уже
   готов: `HealthChannel`/`SupervisedEntity`, `health_service` в
   `PhmManifest` (default `<service_name>/health`), listener в `phmd`.
3. **Каналы и идентичность.** EM генерирует конфиг с
   `run_id`/`app_name`/`app_id`; канонические имена:
   - EM: `Nexigen/<run_id>/EM/State/<app_name>`;
   - PHM checkpoint: `Nexigen/<run_id>/PHM/<app_id>`;
   - PHM health: `Nexigen/<run_id>/PHM/<app_id>/health`.
   Значения должны проверяться на соответствие identity/run scope до
   запуска.
4. **Зависимости.** Прямое использование публичных клиентов добавляет
   только downward-ссылки на `nexigen_app` и `nexigen_phm`; новые
   модули/ранги/публичные заголовки не нужны. `SupervisedEntity` без
   `ClaimConfig` не открывает claim-канал; group-state read/trigger не
   используются.
5. **Ограничения реализации, выявленные при закрытии пробелов:**
   - `MetricProvider` резервирует память под полные per-kind capacities и
     использует отдельные пулы видов, а не общий пул;
   - `TimeBaseClock::attach` идемпотентен и не перемаппит пересозданный
     сегмент; отсутствие калибровки не является ошибкой attach;
   - `phmd` использует один общий alive tick (минимум
     `alive_reference_cycle_ms`), поэтому checkpoint только на publish
     tick (default 5 с) приведёт к `Expired` при наличии 1-секундных
     процессов;
   - `HealthState::Error`/`Critical` не запускают recovery; recovery
     запускается только по `Expired`, пустой `recovery_rules` эскалирует в
     SM (SafeState), `RestartProcess` — в EM; `safety_critical` в текущем
     `apply_recovery()` не используется;
   - probe `t_utc_ns` — сырой `CLOCK_REALTIME`, снятый отдельно от
     `t_mono_ns`, не связан с suite `TimeBaseClock`.

## Решения

- **EM phases:** bridge создаёт `app::ApplicationLifecycleReporter` после
  `com::Node` и до sink/worker; публикует `Created` → `Initializing` →
  `Initialized` → `Running` → `Terminating` → best-effort `Terminated`,
  при fatal-ошибке — `Failed` с bounded reason. Периодического phase
  heartbeat нет; ошибки reporter логируются/считаются
  (`bridge.em_report_failures_total`) и не блокируют telemetry, shutdown
  или EM lifecycle/restart. EM обновляет snapshot/`app_phase` без
  gating RootFG.
- **PHM `health_service`:** bridge открывает `phm::SupervisedEntity` на
  generated `phm_checkpoint_service`/`phm_health_service` до
  spool/sink/worker; ошибка открытия валит startup до публикации.
  `HealthState` публикуется на transitions и обновляется на каждом
  publish tick (default 5 s) для восстановления после рестарта `phmd`;
  checkpoint id `1` публикуется с фиксированного **1 Hz** таймера
  collector WaitSet независимо от `sample_interval_ms`/
  `publish_interval_ms` (без нового потока). Маппинг: `Ok` — норма,
  `Warning` — live-деградация (time base, probe L2, L1/spool/publish
  ошибки, BestEffort placement), `Error` — fatal/required сбой после
  открытия канала; `Critical` в v1 не эмитится. Health информационный и не
  запускает recovery. Ошибки отправки логируются/считаются
  (`bridge.phm.health_report_errors_total`/`bridge.phm.checkpoint_errors_total`)
  и повторяются на следующем соответствующем tick без блокировки
  публикации. При штатной остановке `Error` не отправляется; EM lifecycle
  `Terminating`/`Terminated` приостанавливает PHM supervision.
- **PHM manifest policy:** запись bridge использует checkpoint `1`,
  `health_service` (или default `<service_name>/health`), без
  `expected_uid`/claim, `safety_critical: false` и явный
  `recovery_rules: [{"action":"RestartProcess"}]`; пустой список правил
  (эскалация в SM/SafeState) и `TriggerWatchdogReset` для optional bridge
  не используются. В `docs/metrics-bridge.md` фиксируется готовый пример
  с `alive_reference_cycle_ms: 1000`, tolerance `2`,
  `alive_expected_indications: 1`, margin cycles `1/1`,
  `checkpoints: [1]`, `transitions: [{from_id:1,to_id:1}]`.
- **`MetricProviderConfig` capacities:** одна `constexpr` таблица
  фиксированных инструментов `F_kind` (включая self `bridge.*` и 6
  logger counters) управляет и регистрацией, и capacity:
  `max_meters=2`, `max_counters=F_counter`,
  `max_gauges=F_gauge`, `max_statistics=max_series+F_statistics`,
  `max_observable_counters=max_series+F_observable_counters`,
  `max_states=max_series+F_states`, `max_explicit_histograms=0`,
  `max_exponential_histograms=0`. Startup memory plan включает
  registry block (≈5 MiB при 128, ≈32–34 MiB при 1024) и spool/прочие
  аллокации; `validate()`/предрегистрация fail-fast до sink start.
- **Time-base retry:** пустой `time_base_segment` — без attach, retry,
  warning и error counter. Непустой — attach на старте; при ошибке
  монотонный режим, warning на переход, `bridge.time_base_errors_total`
  на каждую неудачную попытку, retry не чаще 1 раза в секунду на холодном
  tick коллектора до первого успеха, затем остановка retry; после attach
  калибровка подхватывается generation-refresh, без detach/re-attach для
  unresolved UTC в v1; `detach()` при остановке только если был attach.
  Health — `Warning`, пока сконфигурированный time base не даёт
  разрешённый UTC; без настроенного time base — `Ok`.
- **Probe UTC:** `t_mono_ns` и gap bounds — канонические; probe
  `t_utc_ns`/`utc_valid_bits` в v1 игнорируются для timestamp, UTC,
  cross-check и fallback. UTC только из `TimeBaseClock::utc_from_canonical`.
- **Композит/метрики:** добавлены `bridge.em_report_failures_total`,
  `bridge.phm.health_state`, `bridge.phm.health_report_errors_total`,
  `bridge.phm.checkpoint_errors_total` (всегда admitted `bridge.*` вне
  `max_series`).

## Изменённые артефакты

- `openspec/changes/nexigen-metrics-bridge/proposal.md`,
  `design.md` (D1/D2/D3a/D4a/D4b/D4d/D7/D8), delta-спеки
  `tools/nexigen-metrics-bridge`, `exec/app-suite`,
  `exec/root-function-group`, `tasks.md` (1.1, 2.2–2.4, 3.1, 3.4–3.10,
  4.2, 4.4) и `expected-facts.tsv` (capabilities 217,
  requirements 1754, scenarios 5164, ADRs 102, archived 392).
- Обновлены `docs/platform-ideas/platform-hw-apps-observability/README.md`
  и `reasoning.md`, а также этот протокол захода 15.

## Открытые вопросы

Контрактных пробелов по bridge не осталось. Остаются только
implementation-time проверки: измерить финальный `F_kind`/registry block
и подтвердить startup memory plan против `RLIMIT_AS`, а также оформить
зафиксированный `PhmManifest` пример в `docs/metrics-bridge.md`.
