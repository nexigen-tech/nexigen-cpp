# Заход 10 — `nexigen-observe`: консоль наблюдаемости

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** спроектировать read-only приложение наблюдаемости хоста,
платформы, suite и приложений (`nexigen-observe`), его live-контракт через
`nexigen::com`, API/UI, границы v1 и необходимые prerequisite changes.

## Контекст и вход

- решения заходов 01–08 и OpenSpec change
  [`platform-daemon-observability`](../../../../openspec/changes/platform-daemon-observability/proposal.md);
- текущие контракты и код: `tools/nexigen-phmd/main.cpp`,
  `include/nexigen/{exec,app,phm,sm,chrono,recorder,runtime}`, `src/exec/*`;
- `docs/observability-embedding.md`, `docs/exec-suite.md`,
  `docs/exec-threads.md`, `docs/thread-management.md`,
  `docs/platform-ideas/suite-platform-orchestration/`;
- мировые практики: OpenTelemetry signals/semconv (system/process/hardware/PSI/
  profiles), Linux cgroup v2/PSI, `perf_event_open`, node_exporter/cAdvisor
  patterns, Grafana USE/RED/golden signals и dashboard UX, eCAL/automotive/HIL
  инструменты, eBPF/Pyroscope profiling.

`nexigen-hub` не используется как основание дизайна: он исключён до глобальной
переработки; замена/слияние с ним — отдельное будущее решение.

## 1. Приложение и границы v1

- **`tools/nexigen-observe/`** — отдельное read-only приложение с
  tool-local библиотеками; C++ backend + встроенный статический Web UI
  (лёгкая vendored chart-библиотека, без CDN и Node runtime). Backend отдаёт
  JSON/SSE и статику; независим от `nexigen-hub`.
- **v1 — один хост, один backend на хост**, браузерные клиенты по HTTP/SSE.
  Язык UI — английский.
- **Только GET**: наблюдение не отправляет управляющих действий, не вызывает
  `TriggerIn`, не трогает recovery/watchdog/StateCommand, не пишет в run-каталоги
  и `/proc/irq`.
- По умолчанию слушает loopback; токен и TLS — opt-in. Есть headless
  `--snapshot-json`, offline-режим (без live-демонов) и `/healthz`.
- **Трассы отложены до Phase 2**; v1 показывает логи, метрики, события,
  статусы, ресурсы, железо и сессии.
- **Отдельный привилегированный бинарник `tools/nexigen-probe/`** — опциональный
  L2-компонент (PMU/cache misses/eBPF/resctrl/offline/SMART и т.п.); observer без
  него сохраняет L1-функциональность.
- **`nexigen-observe` не подписывается напрямую** на per-app readiness,
  checkpoint, health или claim-каналы и не читает внутренние структуры
  демонов: только опубликованные status-снимки, логи/метрики/события, сессия и
  `/proc`/`/sys`.
- Дефолтная частота сбора — **1 с**; live ring — **60 минут** с ограничением
  памяти/числа series.

## 2. Live-механизм и статус-снимки через `nexigen::com`

Все live-статусы и уведомления идут через `nexigen::com` (iceoryx2); файлы
остаются durable-историей, offline-источником и control-plane. Исключение —
`chronod::TimeBaseBlock` в POSIX shared memory (по умолчанию
`/nexigen-timebase-<suite_id>`), читаемый через `TimeBaseReader`.

Статусы — `com::Field<T>` с bounded POD-снимком + companion `/Event`:

- **EM:** `Nexigen/<run_id>/EM/Status` — `exec::SuiteStatusSnapshot`.
  Публикуется на переходах + heartbeat 1 Гц (TTL 3 с); bounded apps (максимум
  256), владелец/версия/heartbeat + lifecycle/attempt/restarts/phase. Публикация
  best-effort: деградация канала не должна ломать управление suite.
- **PHM:** `Nexigen/<run_id>/PHM/Status` — `phm::PhmStatusSnapshot`; переходы +
  1 Гц/TTL 3 с. На процесс: `SupervisionStatus`, `HealthState` + флаг
  reported/not-reported, claim-статус, последний fault/recovery/watchdog и
  **checkpoint-freshness** (`has_checkpoint`, `suspended`,
  `checkpoints_accepted_total`, `last_checkpoint_id`,
  `last_checkpoint_mono_ns`). `checkpoints_accepted_total` и
  `last_checkpoint_mono_ns` обновляются внутри PHM на каждом принятом
  checkpoint O(1), но `Field::set` делается только на переходах и 1 Гц
  heartbeat — без Field-записи на каждый checkpoint. Время — каноническая
  шкала `CLOCK_MONOTONIC_RAW`, чтобы возраст был сравним с `LogFrame`,
  `published_mono_ns` и time base. При `Terminating`/`Terminated` от EM —
  `suspended=true`, возраст checkpoint не трактуется как зависание. Если claim
  не verified, checkpoint не попадает в freshness; видны
  `claim_verified=false` и рост `checkpoint_rejections_total`. Без
  supervision — `supervised=false/not_supervised`, а не `dead`.
- **SM:** `Nexigen/<run_id>/SM/Status` — `SmStatusSnapshot`: owner/version/
  heartbeat, bounded массив групп `{name, state, last_change_mono_ns}`;
  old `Nexigen/SM/State/<group>` удаляются без backward compatibility.
  Приложения читают состояние своей Function Group из нового снимка. Heartbeat
  1 Гц/TTL 3 с.
- **`RecorderStatus`:** только run-scoped
  `Nexigen/<run_id>/RecorderStatus` + `Nexigen/<run_id>/RecorderStatusEvent`;
  fallback `Nexigen/RecorderStatus` удаляется из
  `platform-daemon-observability`; heartbeat 500 мс/TTL 2 с.

## 3. Run-scoped namespace (prerequisite)

Отдельный будущий prerequisite change **`run-scoped-platform-channels`**:

- `SuiteManifest.run_id` обязателен;
- **все** suite control-plane и observability/status/telemetry каналы получают
  вид `Nexigen/<run_id>/...`;
- старые глобальные имена удаляются без слоя совместимости;
- standalone-инструменты вне suite могут сохранять явные/unscoped имена.

Это затрагивает `SM/TriggerIn`, `SM/Preparation`, `SM/Health`, `SM/Recovery*`,
`SM/RecoveryAck*`, `EM/StateCommand*`, `EM/State/<app>`, PHM claim/recovery/
health, `Events`, `Schema`, логи/метрики/трассы и все новые status-каналы.

## 4. Фаза приложения и отсутствие отдельного heartbeat

- Вводится отдельный **`ApplicationPhase`**: `Created`, `Initializing`,
  `Initialized`, `Running`, `Terminating`, `Terminated`, `Failed`.
  Это не heartbeat и не замена `ProcessLifecycleState` из PHM.
- Приложение сообщает фазу в EM типизированным `Publisher` + `EventNotifier` на
  run-scoped `Nexigen/<run_id>/EM/State/<app>` (+ companion event):
  `ApplicationLifecycleEvent` POD с `app`, `app_id`, `pid`, `phase`, `detail`,
  `sequence`, `mono_ns`.
- Ранний lifecycle reporter создаётся сразу после `com::Node` и **до**
  `TelemetryCore::initialize`; есть явные `report_initialized()` и
  `report_ready()` (переход `Initialized` → `Running`); при остановке —
  `Terminating` → best-effort `Terminated`, при ошибке — `Failed` с причиной.
- EM остаётся владельцем финального жизненного цикла, exit/restart policy,
  attempt/restarts; EM пишет `app_phase` в лог и включает фазу в
  `SuiteStatusSnapshot`. Observer видит её через EM snapshot/log и не
  подписывается на app→EM канал напрямую. PHM `ProcessLifecycleState` не
  меняется.
- **Отдельного application heartbeat нет.** Liveness приложения складывается из:
  1. `SuiteStatusSnapshot` EM: state, `pid`, `start_ticks`, attempt, свежесть
     snapshot по heartbeat/TTL (1 Гц / 3 с);
  2. OS/procfs: наличие процесса с совпадающими `pid` + `start_ticks`, потоки,
     cgroup и ресурсы;
  3. PHM supervision: `SupervisionStatus`, `HealthState` и checkpoint-freshness.
- API отдаёт три источника раздельно плюс `derived` (`alive`/`stale`/
  `unknown`/конфликт источников), не смешивая их в один зелёный статус.
  `process.present && em.state in {starting,running}` + свежий snapshot —
  «процесс жив»; `exited/stopped/failed` — не работает; stale EM snapshot —
  предупреждение, а не выдуманное состояние. «Зависание» определяется штатной
  PHM Alive supervision; observer не вводит собственный порог `stalled`, а
  показывает `last_checkpoint_age_ms` и `checkpoints_accepted_total`.

## 5. Приложение и State Manager (SM)

У приложения со SM два интерфейса:

1. **Чтение состояния Function Group** — через общий
   `Nexigen/<run_id>/SM/Status` (`SmStatusSnapshot`); приложение находит свою
   группу по имени и не использует старые per-group поля. Чтение
   неблокирующее; реакция на `SafeState`/`Off`/потерю валидного состояния —
   ответственность приложения.
2. **Запрос перехода** — `com::Client<TriggerRequest, TriggerResponse>` на
   `Nexigen/<run_id>/SM/TriggerIn`; `TriggerRequest` фиксированный POD
   (`function_group`, `target_state`, `requester_id`), `TriggerResponse` несёт
   `TransitionResult`. `Success` означает результат арбитража SM, а не
   завершение перехода EM.

SM проверяет граф/guards/`RootFG` gate/приоритеты, пишет `TransitionRecord` в
audit + `LogFrame`, публикует `TransitionPreparation`, отправляет `StateCommand`
в EM (`StateCommandEmergency` для `SafeState`), ждёт `StateAck`; таймаут/
ошибка ведёт к форсированному `SafeState`/`Off` и записи финального исхода.
PHM при `Expired`/`Exhausted` шлёт `RecoveryNotification` в SM; SM при
необходимости публикует `RecoveryAck` и emergency-команду в EM. `RootFG:Off`
снаружи через `TriggerIn` недоступен.

`nexigen-observe` читает только `SmStatusSnapshot`, `sm-audit.log` (+ его
`LogFrame` зеркало), логи/метрики SM/EM; **не** подписывается на
`SM/State/<group>` (их не будет) и не вызывает `TriggerIn`.

## 6. Инфраструктурные демоны: liveness, health и деградации

Для EM, `recd`, `chronod`, SM, PHM observer раздельно показывает
`process.present`, источник и свежесть статуса (`field`/`TimeBaseBlock`/
`publisher`), PHM supervision (если демон есть в PHM manifest) и `derived`
(`alive`/`stale`/`absent`/`unknown`/конфликт). Health-причины не сворачиваются
в один статус.

| Демон | Live-источник | Свежесть | Дополнительные источники | Типовые health-причины |
|---|---|---|---|---|
| EM | `Nexigen/<run_id>/EM/Status` + `/proc` | 1 Гц, TTL 3 с | `suite.json/state/exit`, `execution_manager.jsonl`, логи/метрики `exec` | degraded/failed suite, restart budget, stale/absent, telemetry degradation |
| `recd` | `Nexigen/<run_id>/RecorderStatus` + Event + `/proc` | 500 мс, TTL 2 с | `recorder.jsonl`, `session.json`/сегменты, `.nxrec`, метрики | `state != Recording`, stale, `io_errors`, `gaps_written`, spool overflow; **не гейтит** RootFG/приложения |
| `chronod` | `TimeBaseBlock` через `TimeBaseReader` + `/proc` | heartbeat/generation блока и параметры time base | `chrono.jsonl`, `TimeBase`/`TimeSnapshot` в `.nxrec`, логи/метрики | `Ready/Degraded/Lost`, `Holdover`, потеря домена, stale generation, `time_base_lost` у приложений |
| SM | `Nexigen/<run_id>/SM/Status` + `/proc` | 1 Гц, TTL 3 с | `sm-audit.log` + `LogFrame`, логи/метрики `sm`, `SM/Health` | stale/absent, RootFG/group transitions, denied/timeout/forced SafeState, audit drops |
| PHM | `Nexigen/<run_id>/PHM/Status` + `/proc` | 1 Гц, TTL 3 с | `phmd-faults.log` + `LogFrame`, логи/метрики, `health_state_changed`, `Events`/`Schema` | stale/absent, watchdog stopped, expired/exhausted, recovery rejected/ack timeout, fault-log/security-event failures |

Особые случаи:

- **`recd` опционален:** его отсутствие — `recorder: unavailable (optional)`,
  не красный статус suite/приложений; `SessionTail` недоступен, но durable-логи
  и producer-спулы/метрики остаются.
- **`chronod` потерян:** `TimeBaseBlock` `Lost`/stale; у приложений видны
  причина (`time_base_lost`/phase/EM state), UTC-времена становятся
  `unresolved`, показывается `mono_ns`, а не локальные часы браузера.
- **SM недоступен:** group states — `stale/unavailable`, последние значения не
  выдаются за текущие; recovery/watchdog PHM отражают таймауты.
- **PHM недоступен:** supervision/health/checkpoint-freshness — `unavailable`,
  не `Ok`; последние fault/recovery/watchdog данные истории ограничены
  границей `phmd-faults.log`/логов.
- **EM недоступен:** suite/attempt state stale; приложения могут продолжать
  работать под per-instance supervisor, liveness виден по `/proc` и PHM, но
  lifecycle-фазу не выдумываем.
- **Порядок RootFG:** EM публикует статус и запускает `recd` best-effort →
  `chronod` → SM/PHM → приложения; отсутствие `recd` не блокирует, `chronod`
  gate проверяется по time base.

## 7. Host и аппаратура: L1, L2, L3

- **L1 (observer, read-only `/proc` и `/sys`):** `/proc/interrupts`,
  `/proc/softirqs`, `/proc/irq/*/smp_affinity_list`,
  `effective_affinity_list`, `affinity_hint`; CPU caches
  `/sys/devices/system/cpu/cpu*/cache`; cpufreq/cpuidle; microcode; CPU
  vulnerabilities; NUMA; thermal/hwmon/RAPL/power_supply; EDAC; PCI/AER/IOMMU/
  NVMe; IIO; PTP; USB/block/NIC inventory; DMI; PCIe link и IRQ mapping.
  Предупреждения: скорость/дисбаланс IRQ и softirq, пересечение IRQ с
  RT-ядрами, аномальные сенсоры/пороги. Никаких записей в `/proc/irq` или sysfs.
- **L2 (`nexigen-probe`, опционально, привилегированный):** PMU cache
  references/misses (L1D/LLC), branch/cycles/instructions,
  `perf_event_open`; resctrl; eBPF per-cgroup network/block/off-CPU; NVMe
  SMART/admin; GPU и другие расширенные источники; offline-сбор. Observer
  связывает L2-серии с cgroup/процессом/устройством, но остаётся работоспособен
  без probe.
- **L3 (Phase 2):** Redfish/IPMI/BMC/DCGM и внешние host-management
  поверхности.

## 8. История, API, SSE и UI

- **Нет второго TSDB.** Live-окно — bounded ring (60 мин, 1 с); более
  длинная история — read-through из `.nxrec` (`recorder::SessionTail`),
  durable-логов, `metricsd`/`logd`/`traced` артефактов; `/metrics` отдаёт
  Prometheus/OpenMetrics, совместимый с OTel.
- **`recorder::SessionTail`** (platform prerequisite): live-читатель `.nxrec`
  с ротацией сегментов, проверкой CRC, обработкой неполного хвоста, schema
  decoding и gap-маркерами; offline `SessionReader` остаётся отдельным.
- **API:** `/api/v1/...` с JSON-конвертом
  `schema_version`/`generated_mono_ns`/`time_base`; временные серии —
  массивы `t_mono_ns`, `t_utc_ns` (nullable), `values`, `gaps`.
- **SSE:** события `entity_delta`, `metric_batch`, `log_batch`, `event`,
  `app_phase`, `gap`, `resync_required`; для каждого клиента — свои
  gap/resync-границы; только GET; `/healthz` и `/metrics`.
- **UI (English):** Overview; Host & Hardware (включая Interrupts & IRQ,
  Sensors/Power, Inventory); Suites; App/Instance (Overview, Resources,
  Metrics, Logs, Events, Scheduling, Attempts, Manifest); Scheduling &
  Affinity; Logs/Timeline; Sessions/Offline. Offline-режим использует тот же UI.
- Observer показывает **desired vs actual** для размещения/лимитов: desired из
  `suite.json`/конфигов демонов/сессии, actual из `/proc/<pid>/task/*/status`
  (`Cpus_allowed_list`), policy/priority/nice, cgroup, `cpu.max`/`memory.max`/
  `cpu.stat`, `RLIMIT_AS`, `VmLck`, а также `ThreadApplyReport`/service flags,
  если демон их публикует.

## 9. Prerequisite: PHM health и platform-контракты

- В текущем `tools/nexigen-phmd/main.cpp` отсутствует подписка на per-process
  health-каналы; PHM health сейчас только notification/display. В prerequisite
  добавляются: per-process health listener, `HealthState` + reported-флаг в
  `PhmStatusSnapshot`, лог-событие `health_state_changed`.
- Health-состояния пока **не меняют** recovery/watchdog-политику (это
  отдельное возможное решение); `HealthState::Error/Critical` не должны
  автоматически трактоваться как Expired без явной политики.
- **Accounting cgroups для всех suite-приложений** (включая RootFG-демонов):
  лимиты только там, где объявлены; ошибка accounting — деградация, ошибка
  обязательного бюджета — фатальный запуск; cgroup v2 cpu/mem/io/PSI.
  `cpu.max` — CFS-only; RT не троттлится, но учитывается через `cpu.stat` и
  `/proc`.
- `SuiteManifest.run_id` обязателен и все каналы run-scoped (см. раздел 3).

## 10. Единый runtime-контракт RootFG-демонов

Зафиксировано: `chronod`, `recd`, `sm`, `phmd` должны иметь одинаковую
поддержку привязки к ядрам, политик/приоритетов и ограничений ресурсов.

### 10.1 `ThreadSpec` и конфиги

В каждом конфиге демона — одинаковые поля:

- `main_thread: ThreadSpec` (`name`, `cpus` как `CpuSet` до CPU 1023, `policy`
  `other`/`fifo`/`rr`, `priority` `0`/`1..99`, `mode`
  `best_effort`/`required`);
- `bg_thread: ThreadSpec` — fallback для фоновых/telemetry/audit/storage/
  spool/schema workers; именованные worker-specs (`sm.audit_thread`,
  `phm.fault_storage_thread`) перекрывают fallback через
  `effective_thread_spec(worker, bg_thread)`;
- `lock_memory: bool` — одинаковый опциональный `mlockall`-контракт
  (best-effort warning `event=mlockall_failed` + `mlock_applied` в статусе).

Расположение:

| Демон | Конфиг | `main_thread` | `bg_thread` | Именованные workers | Legacy override |
|---|---|---|---|---|---|
| `chronod` | `--settings` JSON | уже есть | добавить | нет | нет |
| `recd` | `recd.json` (`--config`) | добавить | добавить | нет | нет |
| `sm` | `sm.json` (`--config`) | добавить | уже есть | `audit_thread` | `--rt-core`, `--priority`, `EASY_SM_RT_CPU_MASK` → override `main_thread` |
| `phmd` | `phm.json` (`--manifest`) | добавить | уже есть | `fault_storage_thread` | `--core`, `--priority` → override `main_thread` |

### 10.2 Дефолты, порядок применения и ошибки

- Дефолты сохраняют существующее поведение: `sm` — `fifo/85`, `phmd` —
  `fifo/80`, оба `mode: best_effort`; `chronod`/`recd` — пустой `main_thread`
  (наследуют). Эталонные production-конфиги явно указывают `mode: required`.
- Все четыре поддерживают `other`/`fifo`/`rr` и приоритеты `1..99`; невалидный
  `priority` (например, `200`) остаётся фатальной ошибкой валидации.
- Порядок: load/validate → создать telemetry/spool/workers с `bg_thread`
  (до RT-привязки main) → применить `main_thread` → публиковать readiness и
  входить в цикл.
- `required`: любой отказ `name`/affinity/scheduler фатален до readiness и
  открытия сервисов (EM видит неуспешный запуск).
- `best_effort`: демон продолжает работу, но **обязательно** проверяет
  `ThreadApplyReport` и пишет warning `event=thread_spec_warning thread=main
  ...`, отражает `rt_sched_applied`/failed в статусе/логе. Исправляется текущее
  расхождение: `sm`/`phmd` сейчас не проверяют отчёт.
- В `sm/lifecycle` и `phm/supervision` формулировки меняются с жёсткого
  «SHALL SCHED_FIFO» на «работает согласно `main_thread`; дефолт — SCHED_FIFO
  с сохранённым приоритетом».
- `lock_memory`: дефолты сохраняют текущее поведение (`chronod`/`sm` — true,
  `phmd`/`recd` — false); capability одинаковая у всех.

### 10.3 `background_cpus` и внешние ресурсы

- EM вычисляет resolved `background_cpus` из
  `AppSpec.background_cpu_affinity` / `SuiteManifest.background_cpu_affinity`
  и передаёт его всем RootFG-демонам (предпочтительно env
  `NEXIGEN_BACKGROUND_CPUS` + общий парсер `CpuSet`; точный формат — в
  change). Приоритет workers: `bg_thread.cpus` > переданный
  `background_cpus` > унаследованный процессный baseline.
- Внешний контур из `suite.json`: `AppSpec.cpus`/`resource_group.cpus` →
  `sched_setaffinity` до `exec`; `resource_group.memory_limit_mb` →
  `RLIMIT_AS`; `cpu_quota_us`/`cpu_period_us` → `cpu.max`;
  `memory_max_mb` → `memory.max`; `working_dir`; `allow_rt_priority` →
  сохранение `CAP_SYS_NICE`. Все четыре — обычные RootFG-записи, для которых
  это работает; для RT-демонов при root EM нужен `allow_rt_priority: true`
  (несовместимо с non-root `uid`) либо `RLIMIT_RTPRIO`/capabilities/systemd.
- Нужны accounting cgroups для всех RootFG-демонов, run-scoped cgroup-path и
  cleanup, отдельные `resource_group` для отдельных бюджетов; `cpu.max` не
  ограничивает RT.
- Отдельный prerequisite change **`rootfg-daemon-runtime-placement`**:
  единые `main_thread`/`bg_thread`/`lock_memory`, проверка
  `ThreadApplyReport`, передача `background_cpus`, legacy CLI-override,
  обновление SM/PHM спеков, тесты и эталонный `suite.json`.

## Prerequisite changes (разделение)

- **`platform-daemon-observability`** — уже созданный change захода 09
  (телеметрия/логи/метрики/spool/рантайм демонов).
- **`run-scoped-platform-channels`** — будущий отдельный change: обязательный
  `run_id`, все control-plane/observability/status/telemetry каналы
  `Nexigen/<run_id>/...`, удаление старых глобальных имён.
- **`platform-status-snapshots`** (планируемый prerequisite для этого дизайна):
  `SuiteStatusSnapshot`/`PhmStatusSnapshot`/`SmStatusSnapshot`/`RecorderStatus`
  status-каналы, `ApplicationPhase`/`ApplicationLifecycleEvent`, SM/Status
  вместо старых полей, PHM checkpoint-freshness и health-listener +
  `health_state_changed`, `SessionTail`, accounting cgroups.
- **`rootfg-daemon-runtime-placement`** — отдельный согласованный change
  (раздел 10).
- Реализация `nexigen-observe`/`nexigen-probe` и создание OpenSpec change для
  них — следующие шаги после prerequisite; в заходе 10 код и changes не
  создавались.

## Открытые вопросы

- Точное имя/форма канала health-событий PHM: явное поле `health_service` в
  PHM manifest или конвенция `<service_name>/health`.
- Включать ли claim-гейтинг по умолчанию при заданном `expected_uid`.
- Влияет ли `HealthState::Error`/`Critical` в будущем на recovery/watchdog
  политику (сейчас только отображение/нотификация).
- Точные размеры/границы и layout новых POD-снимков и формат
  `NEXIGEN_BACKGROUND_CPUS`.
- Run-scoped иерархия/cleanup accounting cgroups (согласовать с
  `run-scoped-platform-channels`).
- Модель корреляции уровней (`run_id`/`instance_id`/`trace_id`/`span_id`/
  device), полные HW-границы L2/L3 и владельцы сводных сигналов — для будущих
  заходов.

## Следующий шаг

Ревью/создание prerequisite changes (`run-scoped-platform-channels`,
`platform-status-snapshots`, `rootfg-daemon-runtime-placement`), затем
proposal/design для `nexigen-observe`; `platform-daemon-observability` остаётся
существующим change захода 09.
