# nexigen-cpp — обзор проекта и инфраструктуры

**Версия снимка:** 27.11.2026, HEAD `0f7d094`.

Hard-real-time платформа на C++23 для симуляторов, HIL-стендов и систем
управления. Репозиторий содержит и саму библиотеку (исполняемые контракты для
приложений), и **инфраструктуру**: набор демонов, утилит и GUI-инструментов,
которые обеспечивают время, транспорт, телеметрию, исполнение сьютов,
управление состояниями и здоровьем.

Документ даёт карту проекта: из чего он состоит, как компоненты связаны, какие
контракты между ними и какая инженерная инфраструктура их обслуживает. Глубокие
детали — в `docs/architecture.md`, термины — в `GLOSSARY.md`, решения — в
`docs/adr/`, требования — в `openspec/specs/`.

Контракт платформ и профилей сборки — [`platform-support.md`](platform-support.md)
и ADR 0141: Tier 1 — Linux x86-64 (CI baseline Ubuntu 24.04 / `gcc:15`,
production target Ubuntu 26.04 LTS, GCC 15.2+ / Clang 18+, CMake 3.28+),
Tier 2 — экспериментальный Linux ARM64 без CI/latency/ABI/package-гарантий,
non-Linux — не поддерживается (fail-closed configure guard). Профили: Base
COM-free (`NEXIGEN_ENABLE_COM=OFF` по умолчанию), Full COM + iceoryx2
(producer требует Rust/cargo, установленный пакет самодостаточен) и
non-production stub.

**Исторический снимок от 27.11.2026.** Актуальные факты репозитория (модули,
заголовки, спецификации, ADR, архивные смены) — в сгенерированном блоке ниже;
он обновляется командой `python3 cmake/check_architecture_docs.py --root . --write`.
Числа в разделах 4–7 — датированные снимки и не являются текущими значениями.

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 18 |
| `headers_total` | 534 |
| `headers_public` | 480 |
| `headers_detail` | 54 |
| `source_cpp` | 276 |
| `cli_tools` | 22 |
| `capabilities` | 251 |
| `requirements` | 1928 |
| `scenarios` | 5931 |
| `adrs` | 141 |
| `archived_changes` | 436 |
<!-- architecture-facts:end -->

Актуальное состояние тестового бюджета: `cmake/test-size-budget.tsv` —
`# ceiling 0` без строк (финальная волна `split-test-suites-wave3`, ADR 0124);
девять последних тестовых наборов разделены ниже порога 1 500 строк с
сохранением CTest, проверок и `@scenario`-привязок.

---

## 1. Ключевые ограничения

Платформа рассчитана на жёсткий реальный масштаб времени, и это определяет
архитектуру:

- C++23, `-fno-exceptions` всегда и `-fno-rtti` в COM-free сборке; при
  `NEXIGEN_ENABLE_COM=ON` — `-frtti` для всех TU через `nexigen_options`
  (ADR 0048), production-код RTTI-конструкции не использует; ошибки —
  `nexigen::core::Result<T>` / `Status` (`std::expected`), `.value()` запрещён.
- Никаких аллокаций в горячих путях: всё преаллоцируется на инициализации;
  `std::string`/`nlohmann::json` — только cold path.
- Lock-free/wait-free: SPSC-кольца с per-thread шардами, `std::atomic` с
  явными `memory_order`, `alignas(64)` против false sharing.
- Время: `CLOCK_MONOTONIC_RAW` как каноническая шкала, калиброванный TSC,
  UTC только из опубликованной time base.
- Всё, что пересекает процессы, передаётся через iceoryx2 (zero-copy,
  фиксированные trivially-copyable сообщения).

---

## 2. Архитектура: модули

`include/nexigen/` — ранжированные модули и их CMake-цели. Направление
зависимостей — сверху вниз; актуальная mermaid-диаграмма рёбер — в
`docs/architecture.md` (раздел 3), актуальные счётчики — в таблице фактов в
начале документа.

| Слой | Модуль | Цель | Тип | Заголовки | Роль |
|---|---|---|---|---:|---|
| R0 | `core` | `nexigen_core` | STATIC | 28 | Базовые контракты: `Result`/`Status`, коды ошибок, sink-контракты, enum-словари, настройки, integrity; потоки и очереди — в `runtime`. |
| R1 | `runtime` | `nexigen_runtime` | STATIC | 7 | Потоки и очереди: `CpuSet`/`ThreadSpec`, affinity, worker thread, SPSC-кольца и shard pool. |
| R1 | `wire` | `nexigen_wire` | STATIC | 10 | CAN wire vocabulary (`CanMessage`, batch, channel status, флаги и коды событий) и POD schema-layout (`wire::schema`). |
| R1 | `contracts` | `nexigen_contracts` | STATIC | 23 | Core-only лексика состояний, recovery, RootFG и `MetricLabels`: payload'ы и enum'ы для `exec`/`sm`/`phm`/`app`/`tracing`/`metrics`; зависит только от `core`, без COM. |
| R2 | `chrono` | `nexigen_chrono` | STATIC | 46 | Time base: каноническая шкала, домены, seqlock-блок, history, UTC-авторитет, stamp sources, time-sync monitor. |
| R2 | `com` | `nexigen_com` | STATIC | 64 | Транспортно-нейтральный SOA-фасад: `Node`, publish-subscribe, event-система, `Field`, request-response, waitset, zero-copy samples; приватный backend seam (iceoryx2 | stub). |
| R3 | `diagnostics` | `nexigen_diagnostics` | STATIC | 4 | Cold-path измерения: `Stopwatch`, снимки интервалов, `ScopedStopwatch`. |
| R3 | `logging` | `nexigen_logging` | STATIC | 35 | Логгер-API, sink'и, SPSC-шарды, anti-spam, настройки, контракт `LogFrame`. |
| R3 | `metrics` | `nexigen_metrics` | STATIC | 50 | `MetricProvider` → `Meter` → инструменты (включая `ObservableCounter`), bounded labels/gap, snapshot'ы, sinks, контракт `MetricFrame` (декларационные поверхности + `metrics/detail/meter_impl.hpp` support). |
| R3 | `tracing` | `nexigen_tracing` | STATIC | 35 | `Tracer`/`Span`/`ScopedSpan`, `TraceHeader`, sampling, sinks, контракт `SpanFrame`; cold-определения `TracerProvider` — в установочном `tracing/detail/tracer_provider_impl.hpp`. |
| R4 | `recorder` | `nexigen_recorder` | STATIC | 24 | Запись сессий: `.nxrec`/`.nxidx`/`.nxvid` + `session.json`, writer/reader, индексы, retention. |
| R4 | `phm` | `nexigen_phm` | STATIC | 27 | Platform Health Management: supervised entity, checkpoints, watchdog, recovery, fault log. |
| R4 | `sm` | `nexigen_sm` | STATIC | 15 | State Manager: арбитраж Function Groups, RootFG, LSM, UCM, аудит переходов; `ApplicationStateReporter` для отчёта готовности в EM. |
| R4 | `canopen` | `nexigen_canopen` | STATIC | 38 | Транспортно-независимый CANopen: CiA 306 EDS/DCF, PDO/SDO декодеры, COB-ID routing, NMT/EMCY. |
| R5 | `app` | `nexigen_app` | STATIC | 32 | Фасад `Application<Policy>` над ядром `TelemetryCore<Policy>`: CLI, настройки, transport node, телеметрия, надзор, telemetry layout, `signalfd`, graceful shutdown; `TelemetryCore`, `Application` и политики объявляют поверхности, определения — в установочных `app/detail/` support-заголовках. |
| R5 | `synchro` | `nexigen_synchro` | STATIC | 22 | Фазово-синхронные периодические события: генератор/консьюмер, расписание, watchdog. |
| R6 | `exec` | `nexigen_exec` | INTERFACE | 61 | Модель сьюты: манифесты, `Application`, `Instance`, Function Groups, supervision, state client; INTERFACE-зонтик над `exec_manifest`/`exec_state_control`/`exec_supervision`. |
| R3 | `hw` | `nexigen_hw_can` | STATIC | 13 | Аппаратные шины: CAN ISO-11898 (драйверы, виртуальная шина, COM-мосты); `CanClient` — в tool-only `tools/can-support`. |

Модули собираются как STATIC-библиотеки (`nexigen_core`, `nexigen_chrono`, …),
публичные заголовки — в `include/nexigen/<module>/`, реализации — в
`src/<module>/`. Header-only части (концепты, политики) намеренно живут в
заголовках; PCH ускоряет сборку.

### Горячий и холодный пути

- **Hot path** — producer'ы логов/метрик/трейсов, тики, snapshot'ы, sink-callback'и:
  без аллокаций, без мьютексов, только атомики и преаллоцированные кольца.
- **Cold path** — конфигурация, манифесты, JSON, диагностика, демоны, GUI,
  recorder: допускают `std::string`, `nlohmann::json` и файловый I/O.

---

## 3. Инфраструктурные компоненты (runtime)

### 3.1 Демоны и утилиты (`tools/nexigen-*`)

| Бинарник | Роль | Ключевые контракты |
|---|---|---|
| `nexigen-chronod` | Time-base демон: публикует каноническую шкалу и таблицу доменов | сегмент `/nexigen-timebase`, history `chrono.jsonl`, интервал 100 мс |
| `nexigen-exec` | CLI экземпляров и супервизора сьюты | манифесты, `resource.json`/`exit.json`, state client |
| `nexigen-em` | Front-end Execution Manager: запускает тот же detached suite supervisor | `Nexigen/<run_id>/EM/*` |
| `nexigen-sm` | State Manager: арбитраж, RootFG, LSM, UCM | `Nexigen/<run_id>/SM/Status`, `Nexigen/<run_id>/SM/TriggerIn` |
| `nexigen-phmd` | Platform Health Management: checkpoints, watchdog, recovery | `Nexigen/<run_id>/PHM/Claim`, `Recovery`, `ExecutionState` |
| `nexigen-logd` | Агрегатор логов: принимает `LogFrame`, пишет JSONL с ротацией | `Nexigen/<run_id>/Log` (standalone: `Nexigen/Log/nexigen`) |
| `nexigen-metricsd` | Демон метрик: квотируемая JSONL-история | `Nexigen/<run_id>/Metrics` |
| `nexigen-traced` | Центральный flight recorder: ring span'ов, дамп по инциденту | `nexigen/trace/stream`, дампы в `/var/log/nexigen/traces` |
| `nexigen-recd` | Рекордер сессий: логи, метрики, трейсы, события в одну сессию | `*.nxrec` (и `*.nxvid`) |
| `nexigen-export` | On-demand конвертер/верификатор сессий | `verify`, `inspect`, конвертация |
| `nexigen-observe` | Read-only обсерватория: L1/L2, статусы, метрики/логи, live series, offline/snapshot | HTTP/JSON/SSE `127.0.0.1:8090`, встроенный web UI |
| `nexigen-logview` | GUI-просмотрщик живого лога | ImGui/GLFW, независимые dock-вкладки, фильтры, find, bookmarks, экспорт |
| `nexigen-canview` | GUI-монитор CAN | ImGui/GLFW, CANopen, сессии, трассы, heatmap, клоны |
| `nexigen-canmon`, `nexigen-canrx`, `nexigen-cantx`, `nexigen-canvbus` | Консольные CAN-утилиты (монитор, приём, передача, виртуальная шина) | общий `tools/detail/can_tool_common.hpp` |
| `nexigen-canrx-hw`, `nexigen-cantx-hw` | Те же операции на реальном вендорском железе | вендорский адаптер и шаблонный `tools/detail/can_hw_tool.hpp` |

Все инструменты собираются опционально (`NEXIGEN_BUILD_TOOLS`), GUI-инструменты —
отдельно (`NEXIGEN_BUILD_LOGVIEW`/`NEXIGEN_BUILD_CANVIEW` + `*_GUI`).

### 3.2 Транспорт и общие контракты

Всё межпроцессное взаимодействие идёт через транспортно-нейтральный
`nexigen::com`; CMake выбирает backend (`iceoryx2` по умолчанию или
non-production `stub`) через `NEXIGEN_COM_BACKEND`:

```mermaid
flowchart LR
  CMP["components"] --> COM["nexigen::com<br/>transport-free facade"]
  COM --> SEAM["private backend seam<br/>src/com/backend"]
  SEAM --> IOX["iceoryx2<br/>default · production"]
  SEAM --> STUB["stub<br/>explicit · non-production smoke"]
```

Установленные заголовки `com` используют только opaque handles/raw byte views
и не содержат `iox2`; `nexigen_com` линкует `nexigen::_com_backend_iceoryx2`
приватно (только link-only) и не передаёт consumer'ам include-пути или
определения транспорта. Установленный iceoryx2-пакет самодостаточен (ADR 0140):
`FetchContent_Declare(... EXCLUDE_FROM_ALL)` требует CMake 3.28+, приватные
архивы `libiceoryx2_cxx.a`/`libiceoryx2_ffi_c.a` ставятся в
`<libdir>/nexigen/private/`, лицензии/уведомления — в
`share/doc/nexigen/third-party/iceoryx2/`, `nexigenConfig.cmake` определяет
`nexigen::_com_backend_iceoryx2` без `find_dependency(iceoryx2-cxx)`, а
публичные заголовки, `.so`, CMake-конфиги и модули iceoryx2 не
устанавливаются; stub-пакет не устанавливает артефакты iceoryx2:

- **Сообщения**: фиксированный размер, trivially copyable, pointer-free.
- **Паттерны**: pub-sub (`Publisher`/`Subscriber`), event-система 1:N,
  `Field` (последнее значение, blackboard), request-response, waitset.
- **Имена сервисов** (примеры):

| Назначение | Сервис |
|---|---|
| Логи | `Nexigen/<run_id>/Log` (standalone `Nexigen/Log/nexigen`) |
| Метрики | `nexigen/metrics/stream` (+ суффикс `Event`) |
| Трейсы | `nexigen/trace/stream` |
| Состояния Function Groups | `Nexigen/<run_id>/SM/Status` (Field) |
| Триггеры SM | `Nexigen/<run_id>/SM/TriggerIn` |
| Recovery SM ↔ PHM | `Nexigen/<run_id>/SM/Recovery`, `Nexigen/<run_id>/SM/RecoveryAck` |
| Здоровье/claim PHM | `Nexigen/<run_id>/PHM/Claim`, `Nexigen/<run_id>/PHM/ExecutionState` |
| Состояния приложений (EM) | `Nexigen/<run_id>/EM/State/<app>`, `Nexigen/<run_id>/EM/StateCommand` |

- **Форматы на проводе**: `LogFrame` (4 cache line), `MetricFrame`, `SpanFrame`
  (384 B), `TraceHeader` (32 B), `TimeBaseBlock` (magic `NXTB`, версия 2,
  seqlock-генерация, строки доменов, UTC/TAI-офсеты, heartbeat).
- **Хранилище**: recorder-сессия `.nxrec` (+ манифест и декларации каналов),
  `.nxvid` для видео, trace-дампы, `chrono.jsonl`, JSONL-логи и метрики наблюдаемости.

### 3.3 Потоки данных

**Телеметрия приложения**

```mermaid
flowchart LR
  App[Приложение] -->|LogRecord| Logger[Logger + SPSC]
  App -->|MetricRecord| Meter[Meter]
  App -->|SpanRecord| Tracer[Tracer]
  Logger -->|LogFrame| IOX[(iceoryx2)]
  Meter -->|MetricFrame| IOX
  Tracer -->|SpanFrame| IOX
  IOX --> Logd[nexigen-logd] --> LogFiles[("JSONL + ротация")]
  IOX --> Metricsd[nexigen-metricsd] --> MetricsOut[("JSONL-история")]
  IOX --> Traced[nexigen-traced] --> Dump[("trace snapshot")]
  IOX --> Recd[nexigen-recd] --> Session[(".nxrec")]
  Session --> Export[nexigen-export]
```

**Время**

```mermaid
flowchart LR
  Chronod[nexigen-chronod] -->|shm seqlock| Block["/nexigen-timebase"]
  Chronod --> History[chrono.jsonl]
  Block --> Client[TimeBaseClient]
  Block --> Clock[TimeBaseClock]
  Client --> Apps[Приложения: каноническая шкала, домены]
  Clock --> Sinks[UTC в sink'ах и экспорте]
```

**Управление сьютой и здоровьем**

```mermaid
flowchart LR
  Observe[nexigen-observe] -.read-only.-> Artifacts[("run-root: suite/instance")]
  EM[nexigen-exec / nexigen-em] -->|fork/exec| Inst[Instances]
  Inst -->|AppState| EM
  EM -->|StateCommand| SM[nexigen-sm]
  SM -->|FunctionGroup state| EM
  Entity[SupervisedEntity] -->|checkpoints/claim| PHM[nexigen-phmd]
  PHM -->|Recovery| EM
  PHM -->|SafeState| SM
  EM --> Artifacts
```

**Старт приложения**

`RunIdentity` из `NEXIGEN_*` → настройки → attach time base → `TelemetryCore`
(logger → metrics → tracer, под `Application`) → бизнес-логика → graceful
shutdown с причиной (`requested`/`SIGINT`/`SIGTERM`/`time_base_lost`).

---

## 4. Инженерная инфраструктура

### 4.1 Сборка

- CMake ≥ 3.28, генераторы Ninja и Make; PCH; ccache.
- `scripts/build.sh <build-dir…>` — сборка с `-j 64` (машина: 32 ядра /
  64 потока; правило зафиксировано в `AGENTS.md`). Логи —
  `<build-dir>/build-script.log`.
- Отдельные деревья под конфигурации: `build-asan`, `build-tsan`,
  `build-release-com`, `build-coverage`, `build-logview`, `build-canview`,
  `build-storage-bench` и т.д.
- Основные опции: `NEXIGEN_BUILD_TESTS`, `NEXIGEN_BUILD_EXAMPLES`,
  `NEXIGEN_BUILD_TOOLS`, `NEXIGEN_ENABLE_COM`, `NEXIGEN_BUILD_LOGVIEW`/
  `NEXIGEN_LOGVIEW_GUI`, `NEXIGEN_BUILD_CANVIEW`/`NEXIGEN_CANVIEW_GUI`,
  `NEXIGEN_ENABLE_ASAN`, `NEXIGEN_ENABLE_TSAN`, `NEXIGEN_ENABLE_COVERAGE`,
  `NEXIGEN_ENABLE_FAULT_INJECTION`, `NEXIGEN_STRICT_LATENCY_TESTS`,
  `NEXIGEN_BUILD_STORAGE_BENCHMARKS`.

### 4.2 Тесты

- CTest: точное число записей в каждой конфигурации печатает
  `ctest --test-dir <build-dir> -N` (оно различается между COM-free, COM и
  coverage-деревьями); юнит- и интеграционные сьюты по модулям, e2e демонов,
  примеры как smoke-тесты.
- Отдельные наборы под ASan/TSan и fault-injection; latency-гейты.
- GUI-тесты запускаются через `xvfb-run` и проверяют точные строки вывода
  (`UI_VIEWS`, `UI_FOCUS`, `UI_SPLASH`, `UI_ACTIONS`).

### 4.3 Гейты качества

| Гейт | Где | Что проверяет |
|---|---|---|
| Complexity | `cmake/check_complexity.py`, `complexity-check`, CTest `nexigen_complexity_gate` | CCN ≤ 15 в `include/ src/ tests/ tools/`, фильтр `alignas`-псевдофункций |
| Format | CI job `format` | clang-format 22 |
| Coverage | `coverage`/`coverage-com` (`scripts/validate.sh --tier coverage[-com]`), `cmake/coverage_report.py` | line/branch coverage по модулям из `quality/ratchet.tsv`; актуальные измеренные значения, floor'ы, exclusions и история волн — в [`docs/agents/quality-gates.md`](agents/quality-gates.md#coverage) и `quality/ratchet.tsv` (ADR 0058, ADR 0063, ADR 0094, ADR 0108) |
| Traceability | `cmake/check_traceability.py`, `cmake/gen_scenario_map.py --check`, CTest `nexigen_scenario_map_selftest`, `nexigen_scenario_map_soundness_test`, `nexigen_traceability_risk_test`, `nexigen_traceability_floor_ratchet_test`, `nexigen_critical_scenario_traceability_test`, `nexigen_quality_gates_docs_gate`, `nexigen_quality_gates_docs_gate_selftest` | capability → тест и risk-tiered scenario-map ratchet: актуальные глобальные, модульные и tier floor'ы, измеренные доли, residual и счётчики реестров — в каноническом сгенерированном [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и `quality/ratchet.tsv`; `tier:critical` закрыт 100.00 % (2 699 / 2 699), все critical floor'ы `100.0`, `--check` немедленно отклоняет critical floor < 100/несвязанный critical scenario; stale-floor `--check` failure и `--update-floors`; ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128 |
| Compile surface | `cmake/check_json_free.py`, `check_build_budget.py`, `check_header_closure.py`, `check_header_size.py` | JSON reach **1.5 %** (7 / 480), direct carriers **6**, header ratio **0.9339** (480/514), public-surface rows **0**, closure >50 **0**, JSON-free список **209** заголовков, header-cost sample **48** (2026-12-31: max median 2 989.2 ms / max p95 3 255.8 ms < 5 000 ms, худший spread 17.1 % (`exec/suite/detail/suite_runtime_state.hpp`) — тайминг corroborating по ADR 0060, графовые метрики решают); measured closures 103/42/72/75/86/75/83 (`application_events.hpp` 49, `com_logger.hpp` 49, `application.hpp` 24), CAN bridges 36/36; 42 closure-budget заголовка и 0 строк header-size бюджета (`# ceiling 0`; ADR 0089, ADR 0090, ADR 0122, ADR 0132); ADR 0059/0060/0065/0077/0078/0079/0082/0086/0089/0090/0098/0122/0123/0124/0126/0130/0131/0132/0133/0136; принятые остаточные floor'ы — в [`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors); парные generated outputs `json_schema_validation.{hpp,cpp}` (390 header / 5 426 unit lines, manifest `production_descriptors 3`; bounded `json_contract_*` generator modules, split compiled-data tests and archive-fact corrections ledger ADR 0127) |
| Sanitizers | `build-asan`, `build-tsan`, CI | ASan/UBSan и TSan |
| Fault injection | `NEXIGEN_ENABLE_FAULT_INJECTION` | отказные пути control-plane |
| Latency | `NEXIGEN_STRICT_LATENCY_TESTS` | гейты задержек логирования/сенсоров |
| OpenSpec | CI job `openspec` | валидность спек и change-артефактов |
| Test-cycle budgets | `quality/test-cycle-budget.tsv`, `cmake/report_test_cycle.py`, CTest `nexigen_test_cycle_report_selftest` | отчётные потолки времени для 8 ячеек матрицы и `coverage`/`coverage-com`; `OVER` — предупреждение, не гейт (ADR 0068; потолки обновлены ADR 0138 по финальному замеру 2026-12-30: 66/270/64/262/90/309/68/312 и 185/456, 10/10 `within`, matrix wall sum 1249 s; baseline и внутренний цикл — ADR 0080, parallel gate runner — ADR 0080) |

### 4.4 CI

`.github/workflows/ci.yml`, джобы: `build-test` (матрица конфигураций),
`clang`, `format`, `coverage`, `com`, `coverage-com`, `openspec`, `complexity`.
COM-джобы собирают с iceoryx2 и гоняют соответствующие интеграционные тесты.

### 4.5 Процесс и знания

- **OpenSpec** — единственный источник требований: спецификации в
  `openspec/specs/` (актуальные числа — в таблице фактов), изменения в
  `openspec/changes/` (proposal → delta specs → design → tasks), архив —
  `openspec/changes/archive/`.
  Валидация: `openspec validate --specs --strict` и `openspec validate --changes --strict`.
- **AGENTS.md** — правила для агентов: graphify, сборка `-j 64`, процесс,
  рецепт нового монитора.
- **graphify** — граф знаний в `graphify-out/` (god nodes, сообщества,
  query/path/explain), обновляется после изменений кода.
- **GLOSSARY.md** — предметный язык (включая спорные названия).
- **ADR** — `docs/adr/` (политика источников времени, диагностика,
  safe-state и др.); карта текущих решений — [`docs/adr/README.md`](adr/README.md).
- **TODO.md** — беклог с приоритетами P0–P3.
- **docs/agents/** — процессные документы: issue tracker, domain docs,
  `monitor-tool-recipe.md` (как строить новые GUI-мониторы).
- **Анализатор объёма/сложности** — `cloc` + `lizard` (skill
  `cpp-project-analyzer`), периодические снимки метрик.

---

## 5. Карта репозитория

| Путь | Содержимое |
|---|---|
| `include/nexigen/` | Публичные заголовки модулей (актуальные числа — в таблице фактов) |
| `src/` | Реализации модулей |
| `tests/` | Юнит/интеграционные тесты и e2e демонов |
| `tools/` | Демоны, утилиты, GUI-инструменты (актуальное число — в таблице фактов) |
| `examples/` | Самодостаточные примеры (app, logging, metrics, tracing, exec, recorder, integration) |
| `benchmarks/recorder/` | Бенчмарки форматов хранения |
| `openspec/` | Спецификации, изменения, архив, конфиг |
| `docs/` | Архитектура, ADR, статьи, runbook'и, агентские документы |
| `cmake/` | Гейты (complexity/coverage/format), санитайзеры, GUI-зависимости |
| `scripts/` | `build.sh`, `validate.sh` |
| `graphify-out/` | Граф знаний и отчёты |
| `.github/workflows/` | CI |
| `TODO.md`, `GLOSSARY.md`, `AGENTS.md` | Беклог, язык, правила |

---

## 6. Историческое состояние (снимок 26.11.2026, HEAD `9d4ee8d`; не текущие значения)

- Объём: **~150.9 k строк** кода (project + examples), 1 064 файла C++/HPP,
  8 377 функций; средняя CCN — 3.02.
- Complexity-гейт: **красный** — `tools/nexigen-canview/ui/canview_window.cpp`
  `draw_toolbar_actions` 16 CCN; остальные превышения (4) — бенчмарки вне гейта.
- Coverage-гейт (по замеру 25.11.2026): красный на `app` (91.0 % против 95) и
  `tools` (83.7 % против 85).
- `tools/` — 24.6 % кода проекта; два GUI-инструмента (`logview`, `canview`) —
  ~78 % каталога.
- Активные change-и на 26.11.2026: `add-canview-view-titles`, `fix-com-multi-publisher-sequence`.
- Бенчмарки: 4 функции выше порога (26/26/17/17) — решение о включении
  `benchmarks/` в контракт ещё не принято.

> Снимок приведён для ориентира; актуальные цифры даёт `cpp-project-analyzer`,
> актуальные гейты — `check_complexity.py` и `coverage`.

---

## 7. Куда смотреть дальше

| Вопрос | Документ |
|---|---|
| Глубокая архитектура, диаграммы, контракты | `docs/architecture.md` |
| Термины и спорные названия | `GLOSSARY.md` |
| Решения (время, диагностика, safe state) | `docs/adr/`, [`docs/adr/README.md`](adr/README.md) |
| Требования по capability | `openspec/specs/<module>/<capability>/spec.md` |
| Как вести изменение | `openspec/changes/`, `AGENTS.md` |
| Как строить новый монитор | `docs/agents/monitor-tool-recipe.md` |
| Беклог и приоритеты | `TODO.md` |
| Примеры использования | `examples/`, `docs/articles/` |
