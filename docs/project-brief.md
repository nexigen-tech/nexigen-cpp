# nexigen-cpp — контекст проекта

Сжатый брифинг для загрузки в контекст ИИ-модели перед проработкой новых функций.
Снимок: **22.12.2026**.
Источники: `README.md`, `docs/project-overview.md`, `docs/architecture.md`,
`openspec/specs/`, `GLOSSARY.md`, `docs/adr/`, `CMakeLists.txt`.

Актуальные факты репозитория (не зависят от даты снимка ниже; обновляются
`python3 cmake/check_architecture_docs.py --root . --write`):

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

## 1. Что это

`nexigen-cpp` — ядро экосистемы **nexigen** (рядом: `nexigen-csharp`,
`nexigen-python`): платформа **C++23** для Linux под жёсткий real-time, HIL-стенды
и симуляторы аппаратуры, **плюс** инженерная инфраструктура — демоны, утилиты и
GUI-инструменты. Tier 1 — Linux x86-64 (production target Ubuntu 26.04 LTS,
CI baseline Ubuntu 24.04 / `gcc:15`, GCC 15.2+ / Clang 18+, CMake 3.28+);
Tier 2 — экспериментальный Linux ARM64 без CI/latency/ABI/package-гарантий;
non-Linux не поддерживается. Контракт профилей Base COM-free / Full COM +
iceoryx2 / non-production stub и детали — в
[`docs/platform-support.md`](platform-support.md) и ADR 0141. Актуальные
счётчики модулей, заголовков, спецификаций и инструментов — в таблице фактов
в начале документа; датированный снимок объёма на 27.11.2026 — ~151 k строк
C++, ~1 060 файлов.

Ключевые принципы:

- **Zero-lock на горячем пути** — SPSC wait-free кольца с per-thread шардами,
  `std::atomic` с явными `memory_order`, `alignas(64)` против false sharing.
  Никаких мьютексов, аллокаций, форматирования и I/O у производителя.
- **`-fno-exceptions -fno-rtti`** глобально в COM-free сборке; при
  `NEXIGEN_ENABLE_COM=ON` RTTI включается для всех TU сборки, потому что
  публичные заголовки iceoryx2 используют `typeid` (см. §4; решение —
  `docs/adr/0048-com-rtti-mode.md`). Production-код RTTI-конструкции не
  использует — это проверяет `cmake/check_rtti_policy.py`. Fallible API
  возвращает `core::Result<T, ErrorCode>` / `core::Status`
  поверх `std::expected`; `.value()` запрещён — ветвление по
  `has_value()`/`.error()` (есть страж `cmake/check_result_value.py`).
- **Горячий/холодный путь** — producer только стампит и кладёт в свой shard;
  форматирование, JSON, файловый/сетевой I/O, разбор манифестов — на worker'ах.
- **Время** — `CLOCK_MONOTONIC_RAW` как каноническая шкала, калиброванный TSC,
  UTC только из опубликованной time base; политика зафиксирована в
  `docs/adr/0001-time-source-policy.md`.
- **Идентичность** — app id: 16-байтовый ASCII-код из манифеста
  (`docs/adr/0004-app-id-identity.md`), штампуется во все кадры телеметрии.
- **Спецификация первична**: поведение описано в
  `openspec/specs/<module>/<capability>/spec.md` (число capability — в таблице фактов);
  код приводится к спеке, а не наоборот. Изменения — через `openspec/changes/`
  (число архивных смен — в таблице фактов).
- **Один namespace = один модуль**, внутренности в `detail/`, зависимости вниз.
- **Мандат сериализации**: у публичных типов холодные `to_string()`, ADL
  `to_json`/`from_json` (при `JSON_NOEXCEPTION=1`), у enum'ов — `constexpr
  to_string`/`from_string` + `std::formatter`.
- **Мандат 12**: nlohmann/json — единственная разрешённая JSON-библиотека,
  **ровно v3.12.0** (`find_package(... 3.12.0 EXACT)`, pinned FetchContent fallback).

## 2. Модули и CMake-цели

| Слой | Модуль | Цель | Тип | Назначение |
|---|---|---|---|---|
| R0 | `core` | `nexigen_core` | STATIC | `Result`/`ErrorCode`, сериализация, enum-словари, `sink_pack::Fanout`, `sink_io`, `settings_io`, `integrity` (CRC-32C/64, SHA-256), журнал диагностики; потоки и очереди — в `runtime` |
| R1 | `runtime` | `nexigen_runtime` | STATIC | Потоки и очереди: `CpuSet`/`ThreadSpec`/`apply_thread_spec_self`, `thread_management`, `worker_thread`, `affinity`, `spsc_ring_buffer`, `shard_pool`, `worker_tuning` |
| R1 | `wire` | `nexigen_wire` | STATIC | CAN wire vocabulary (`CanMessage`, `CanMessageBatch`, `CanChannelStatus`, enums/flags, event codes) и POD schema-layout (`nexigen::wire::schema`); зависит только от `core` |
| R1 | `contracts` | `nexigen_contracts` | STATIC | Core-only лексика состояний, recovery и RootFG: plain payload'ы и enum'ы для `exec`/`sm`/`phm`/`app`/`tracing`; COM-поведение readiness — в `sm` |
| R2 | `chrono` | `nexigen_chrono` | STATIC | `Timestamp`, калиброванный `StampSource`, `CivilTime`, `Provider`/`Worker`, time-sync монитор, **time base** (домены, seqlock-блок `/nexigen-timebase`, история, `nexigen-chronod`) |
| R2 | `com` | `nexigen_com` | STATIC, **gate** | Транспортно-нейтральный SOA-фасад (`Node`, pub/sub, request/response, `Event`/`EventChannel`, `Field`, `WaitSet`, `ServiceManifest`, E2E) поверх приватного backend seam (`iceoryx2` default / `stub` smoke, ADR 0136) |
| R3 | `diagnostics` | `nexigen_diagnostics` | STATIC | `Stopwatch` / `ScopedStopwatch`, бюджеты РВ, снимки лапов |
| R3 | `logging` | `nexigen_logging` | STATIC | Асинхронные логгеры (Console/File/Composite/Null), `LogRecord` с отложенным форматом, anti-spam, ротация, `LogFrame`/`nexigen-logd` |
| R3 | `metrics` | `nexigen_metrics` | STATIC | Counter/Gauge/StateGauge, explicit+exponential histogram, descriptive stats, `MetricProvider`, sinks, `MetricFrame` |
| R3 | `tracing` | `nexigen_tracing` | STATIC | `TracerProvider` (~10 MiB), `ScopedSpan`, контекст между потоками/процессами, console/JSONL/Chrome(Perfetto) sinks, `SpanFrame` |
| R4 | `recorder` | `nexigen_recorder` | STATIC | Self-contained raw-сессии: `.nxrec` + `.nxidx` + `.nxvid` + `session.json`, writer/reader, CRC-32C, ротация/retention, inventory; schema-layout берёт из `wire::schema`. **Не линкует COM/media/MCAP** |
| R4 | `phm` | `nexigen_phm` | STATIC, gate | Checkpoints (alive/logical/deadline), claims/security, recovery, fault log, `/dev/watchdog` |
| R4 | `sm` | `nexigen_sm` | STATIC, gate | Арбитраж Function Groups, RootFG, LSM, UCM, аудит переходов, `ApplicationStateReporter` |
| R5 | `app` | `nexigen_app` | STATIC | CLI, слияние настроек, telemetry layout, `TelemetryCore`/`Application` и политики (`ConsolePolicy`/`FilePolicy`/`NullPolicy`/COM-gated `ComPolicy`), definitions-support: 12 заголовков по реестру `cmake/definitions-support.tsv` (4 `both` + 8 `com_only`), надзор, `signalfd` |
| R5 | `synchro` | `nexigen_synchro` | STATIC, gate | Фазовая сетка поверх `com` event-каналов: `SyncGenerator`/`SyncConsumer`/`SyncRunner`, `SyncSchedule`, watchdog, латентность IPC/e2e |
| R6 | `exec` | `nexigen_exec` | INTERFACE | Suite/instance lifecycle, detached-супервизор, `fork`/`setsid`/`execvp`, readiness, Function Groups, манифесты, cgroup/rlimit; INTERFACE-зонтик над `exec_manifest`/`exec_state_control`/`exec_supervision` |
| R4 | `canopen` | `nexigen_canopen` | STATIC | Транспортно-независимые CANopen-примитивы: CiA 306 EDS/DCF, PDO unpack, SDO decode/segmented, COB-ID routing, NMT/EMCY словари. Зависит от `core`, `wire`, `logging`, `metrics`; **без COM** |
| R3 | `hw` | `nexigen_hw_can` | STATIC | CAN ISO-11898: `CanDriver`, channel config/tracker, ring/filter, service names; COM-мосты в `nexigen_hw_can_com` |

Внутри ранга 6 `nexigen_exec` — INTERFACE-зонтик над тремя подцелями
`nexigen_exec_manifest`, `nexigen_exec_state_control` и
`nexigen_exec_supervision` (ADR 0046). Дополнительные цели только при
`NEXIGEN_ENABLE_COM=ON`: `nexigen_state_client`,
`nexigen_exec_control` (COM-реализация `ControlHost`), `nexigen_hw_can_com`,
`nexigen_synchro`, интерфейсные `nexigen_logging_com` / `nexigen_metrics_com` /
`nexigen_tracing_com` (ядро телеметрии остаётся свободным от iceoryx2).

Поток управления: `sm --SetState--> exec/EM --> app`; readiness/ack обратно;
`app --checkpoints/health/claims--> phm --> recovery --> exec/sm`.
Телеметрия: hot call → per-thread SPSC → cold worker/harvester → console / JSONL
/ **iceoryx2 frame** → `logd`/`metricsd`/`traced`/`recd` → диск/сессии → `nexigen-observe` →
HTTP/JSON/SSE. Время: `chronod` → shm-блок `/nexigen-timebase` → все
приложения и sink'и.

## 3. Инструменты (`tools/`)

- **Управление**: `nexigen-exec` (CLI suite/instance), `nexigen-em` (front-end EM,
  тот же detached-супервизор), `nexigen-sm`, `nexigen-phmd`, `nexigen-chronod`
  (time-base демон; все перечисленные инфраструктурные исполняемые цели
  собираются только при `NEXIGEN_ENABLE_COM=ON`, spec `packaging`).
- **Телеметрия**: `nexigen-logd` (JSONL), `nexigen-metricsd`
  (JSONL-история), `nexigen-traced` (RAM-ring, дамп `incident_trace_<UTC>.nxtr`),
  `nexigen-recd` (сессии `.nxrec`), `nexigen-export` (`inspect`/`list`/`info`/
  `extract`/`verify`; JSONL/Perfetto/MCAP, MP4/MKV — follow-up).
- **Обсерватория**: `nexigen-observe` (HTTP/JSON/SSE + встроенный web UI), `nexigen-logview`
  (GUI, ImGui/GLFW), `nexigen-canview` (GUI CAN/CAN-FD, ImPlot heatmap, CANopen,
  сессии, offline replay).
- **CAN-консоль**: `nexigen-canmon`, `nexigen-canrx`, `nexigen-cantx`,
  `nexigen-canvbus` (виртуальная шина), `nexigen-canrx-hw`, `nexigen-cantx-hw`
  (вендорское железо); собираются при COM (публикуют через iceoryx2), общий код —
  `tools/detail/can_tool_common.hpp`; `CanClient`, `CanToolOptions`, `EdsBinding` — в
  tool-only `tools/can-support` (`nexigen::tools::can`).

Сборка: `NEXIGEN_BUILD_TOOLS` (ON по умолчанию), GUI — отдельно
`NEXIGEN_BUILD_LOGVIEW`/`NEXIGEN_BUILD_CANVIEW`/`NEXIGEN_BUILD_VIDEOVIEW`
(OFF, требуют COM) и `*_GUI` для X11/OpenGL-части.

## 4. iceoryx2 (обязательно к учёту)

- **Всё за гейтом `NEXIGEN_ENABLE_COM=ON`** (по умолчанию `OFF`). Включение требует
  **Rust toolchain**: `cargo → iceoryx2-ffi-c → iceoryx2-bb-cxx → iceoryx2-cxx`.
- `FetchContent` из `github.com/ekxide/iceoryx2.git`, **пин на коммит
  `b0660b5b3574d3cc18911f3c115e270630120b75`** (main 0.10.999-dev, сразу после
  стабильного 0.10.0); тегов/релизов в репо нет. Обязательно
  `IOX2_BB_CXX_CONFIG_USE_STD_EXPECTED=ON` (проект живёт на `std::expected`),
  `BUILD_EXAMPLES=OFF`, `EXCLUDE_FROM_ALL` (требуется CMake 3.28+; ADR 0140).
- `nexigen_com` линкует **приватно (link-only)** nexigen-обёртку
  `nexigen::_com_backend_iceoryx2` над `iceoryx2-cxx::static-lib-cxx` только
  для backend `iceoryx2` (ADR 0136, ADR 0140); include-пути и compile
  definitions iceoryx2 не попадают в публичный интерфейс. Установленный
  iceoryx2-пакет самодостаточен: `libiceoryx2_cxx.a` и `libiceoryx2_ffi_c.a`
  ставятся в `<libdir>/nexigen/private/`, лицензии/уведомления — в
  `share/doc/nexigen/third-party/iceoryx2/`, `nexigenConfig.cmake` определяет
  `nexigen::_com_backend_iceoryx2` и не вызывает
  `find_dependency(iceoryx2-cxx)`; публичные заголовки, `.so`, CMake-конфиги и
  модули iceoryx2 не устанавливаются. Транспорт выбирается
  `NEXIGEN_COM_BACKEND=iceoryx2|stub` (default `iceoryx2`; `stub` —
  non-production seam smoke без iceoryx2 и без артефактов iceoryx2).
- `com` — транспортно-нейтральный фасад с opaque handles/raw byte views;
  установленные заголовки не включают и не называют `iox2` (нулевой baseline
  `check_com_dependencies.py`), а `com::backend` объявлен в
  `com/transport_backend.hpp` и реализован приватно в `src/com/backend/`.
  Публичный `wire_type_name<T>()` сохраняет wire identity
  (`IOX2_TYPE_NAME`/`"__cxx__abi__" + typeid(T).name()`/`void -> "()"`) под
  reviewed `// NX_ALLOW_RTTI COM wire identity`; COM-сборка включает `-frtti`
  через `nexigen_options`, COM-free остаётся на `-fno-rtti` (ADR 0048 не
  меняется). `com::Error` — своя модель ошибок, транспортные типы наружу не
  протекают; 27 error mappings приватны с `error.hpp` (исключений namespace
  стало 11).
- **Event-система** (`com/event-system`, см. `docs/com-event-system.md`):
  `EventChannel<T>::create(node, name, config)` → `producer(app_id)`/`consumer()`.
  `EventHeader` — **80 байт**: sequence, каноническое время + домен/epoch,
  producer epoch, host ingest time, hardware-поля, канонический event code и
  **`char app_id[16]`** на offset 64. `EventConsumer` различает gap
  (`lost_count`), duplicate, sequence reset и смену epoch.
  `EventConsumerSet<MaxConsumers>` (до 16) мультиплексирует потребителей в одном
  потоке.
- **Форматы на проводе**: `LogFrame` 256 B (4 cache line), `MetricFrame`
  (trivially copyable, 16-байтовый `app_id`), `SpanFrame` 384 B,
  `EventHeader` 80 B, `SyncPayload` 32 B, `TimeBaseBlock` v2 (magic `NXTB`,
  seqlock-генерация, домены, UTC/TAI, heartbeat), `CanMessageBatch` до 100
  сообщений / 11 216 B. Публикация — `DiscardData` со счётчиками дропов;
  потребители восстанавливают пропуски по `sequence`.
- **Имена сервисов**: suite-каналы — `Nexigen/<run_id>/...` (`Log`, `Metrics`,
  `Tracing`, `Events`, `Schema`, `RecorderStatus`, `EM/State/<app>`,
  `EM/StateCommand`, `EM/Health`, `SM/Status`, `SM/TriggerIn`, `PHM/Claim`,
  `PHM/ExecutionState`, `PHM/Recovery` и др.); standalone-исключение без run
  scope сохраняет явные/unscoped имена; CAN — `nexigen/hw/can/<ch>/rx|tx` и
  `vbus/rx`.
- **Ловушка waitset'ов**: активации iceoryx2 level-triggered; если не вызвать
  `try_wait()`/`drain()` для сработавшего listener, `wait_for()` крутится без сна
  (наблюдалось как 100–200 % CPU). `EventConsumerSet` и все демоны дренируют
  активации перед обработкой.
- **Только с COM** собираются `phm`, `sm`, `synchro`, `hw_can_com`, все
  инфраструктурные демоны (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`,
  `nexigen-sm`, `nexigen-phmd`), `nexigen-logd`/`-metricsd`/`-traced`/`-em`,
  CAN-консоль (`canmon`/`canrx`/`cantx`/`canvbus` и `-hw`-варианты) и
  GUI-инструменты. Без gate собирается `nexigen-export`; библиотеки `hw_can`
  и `canopen` тоже COM-независимы.

## 5. Сборка и проверки

```bash
scripts/build.sh build-asan-com build-release-com   # всегда -j 64 (не снижать)
cmake -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j 64 && ctest --test-dir build/release --output-on-failure
cmake -B build/com -G Ninja -DCMAKE_BUILD_TYPE=Release -DNEXIGEN_ENABLE_COM=ON
cmake -B build/logview -G Ninja -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_LOGVIEW=ON
scripts/run-test-matrix.sh -j 64   # авторитетная 8-ячеечная матрица, строго последовательно
```

- **Полная матрица**: `quality/test-matrix.tsv` задаёт восемь ячеек
  Debug/Release/TSan/ASan × COM OFF/ON; `scripts/run-test-matrix.sh -j 64`
  выполняет их строго по одной (build и ctest с `-j 64`, без фоновых/job-параллельных
  конфигураций), пишет логи в `build-matrix/<config>/matrix-*.log` и сводку
  `build-matrix/test-matrix-summary.tsv`, падает на любом сбое, нулевом числе
  тестов или пропущенной ячейке; `--keep-going`, `--dry-run`, `--list` — для
  разбора. `scripts/validate.sh --tier ci` остаётся быстрым внешним циклом и
  теперь тоже последователен (по умолчанию `-j 64`, отсутствующее дерево — FAIL).

- **Отчётные бюджеты времени тестового цикла**: `quality/test-cycle-budget.tsv`
  хранит планировочные потолки для восьми ячеек матрицы и тиров
  `coverage`/`coverage-com`; `python3 cmake/report_test_cycle.py --root .`
  печатает `within`/`OVER`/`SKIP` и предупреждение при превышении, но всегда
  выходит с кодом 0 (код 2 — только при ошибке грамматики/аргументов). Это не
  тайминговый гейт, не строка release-bar и не условие отказа (ADR 0068;
  потолки обновлены ADR 0138: 66/270/64/262/90/309/68/312 и 185/456,
  10/10 `within`, matrix wall sum 1 249 s; внутренний цикл — targeted
  build/ctest, bounded parallel static gate runner, `--tier ci` без clang-tidy;
  self-test — `nexigen_test_cycle_report_selftest`).

- Оси матрицы: Debug (+`NEXIGEN_ENABLE_FAULT_INJECTION`), Release
  (`-O3 -march=native`+LTO, `-Werror`), Portable Release
  (`-DNEXIGEN_NATIVE_ARCH=OFF`), TSan, ASan/UBSan (TSan+ASan — ошибка конфигурации),
  Clang с C++23-libstdc++; плюс COM-деревья, coverage и GUI.
- **Coverage**: `NEXIGEN_ENABLE_COVERAGE=ON`, цель `coverage`; все пороги
  читаются из [`quality/ratchet.tsv`](../quality/ratchet.tsv) (не передаются как
  `-DNEXIGEN_COVERAGE_FAIL_UNDER`), контракт и правила скоринга — в
  [`docs/agents/quality-gates.md`](agents/quality-gates.md#coverage). Канонические
  тиры: `scripts/validate.sh --tier coverage` (non-COM),
  `--tier coverage-com` (COM + все три headless-вьювера) и быстрый
  `--tier viewers` (headless-контракт без coverage); актуальные измеренные
  значения, floor'ы, exclusions и история волн — в
  `docs/agents/quality-gates.md#coverage`, `quality/ratchet.tsv` и ADR 0058,
  ADR 0063, ADR 0094, ADR 0108. COM без вьюверов использует scope `com`,
  non-COM — `-`.
- **Traceability**: `cmake/check_traceability.py` и risk-tiered
  `cmake/gen_scenario_map.py --check`; актуальные глобальные, модульные и tier
  floor'ы, измеренные доли, residual и счётчики реестров — в каноническом
  сгенерированном [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary)
  и `quality/ratchet.tsv` (обновление:
  `python3 cmake/check_quality_gates_docs.py --root . --write`); stale-floor
  failure в `--check` и детерминированный `--update-floors`; `tier:critical`
  закрыт на 100.00 % (2 699 / 2 699, ноль несвязанных critical сценариев),
  все 103 critical floor'а `100.0`, новые critical capability обязаны стартовать
  полностью привязанными; ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089,
  ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125,
  ADR 0128; CTest `nexigen_scenario_map_selftest`,
  `nexigen_scenario_map_soundness_test`, `nexigen_traceability_risk_test`,
  `nexigen_traceability_floor_ratchet_test`,
  `nexigen_critical_scenario_traceability_test`,
  `nexigen_quality_gates_docs_gate`, `nexigen_quality_gates_docs_gate_selftest`.
  Реестр `quality/traceability-risk.tsv` задаёт per-capability tiers и
  shrink-only floors; `check_ratchet.py` сравнивает его floor'ы и строки с
  baseline `HEAD` (снижение или удаление строки существующей capability
  отклоняется; для standard/low допускается опциональный пятый столбец `adr` с
  принятым ADR, упоминающим `traceability.risk` и capability; critical floor не
  снижается даже с ADR); сканер принимает аннотации под `tests/` и tool-local
  `tools/*/tests/`. Остаточные standard/low сценарии закрываются следующими
  волнами.
- **Compile surface**: `cmake/check_json_free.py`,
  `check_build_budget.py`, `check_header_closure.py`, `check_header_size.py`;
  текущие значения —
  `json_reach_share` **1.5 %** (7 / 480), `json_direct_carriers` **6**
  (намеренные keepers), `header_closure_over_50` **0**
  (ceiling/target 0, ADR 0132; `application_events.hpp` 49,
  `com_logger.hpp` 49, `application.hpp` 24),
  `public_headers` **480**, `header_ratio` **0.9339** (480/514),
  public-surface rows **0** (zero-row registry, ADR 0131), JSON-free список
  **209** заголовков, выборка header-cost **48** (2026-12-31: max median
  2 989.2 ms / max p95 3 255.8 ms < 5 000 ms, худший spread 17.1 %
  (`exec/suite/detail/suite_runtime_state.hpp`);
  графовые метрики решают, тайминг corroborating — ADR 0060). Измеренные
  closures: `application_impl_definitions` 103, `application_impl_state` 42,
  `telemetry_core_impl` 75, `application_instruments_definitions` 72,
  synchro supports 86/75/83, exec supports 19/22; CAN bridge closures 36/36;
  6 JSON keepers / 7 reachable public headers; 7 файлов / 14 строк
  exclusions и классифицированные 70/48 защитных строк `com`/`app` по
  ADR 0063; 42 closure-budget заголовка и 0 строк header-size бюджета
  (`# ceiling 0`, ADR 0090, ADR 0122, ADR 0132). Inline diagnostic `to_json`-шаблоны включают только
  `nlohmann/json_fwd.hpp` и делегируют построение compiled-хелперам;
  публичных заголовков, `.cpp`, модулей и целей не добавлено
  (480 публичных / 534 всего, detail 54, `source_cpp` 276; 14 платформенных контрактов; общий приватный JSON-schema runtime в `include/nexigen/core/json_field.hpp` / `src/core/json_field.cpp` и парные declaration-header/compiled-unit выходы `generated/json_schema_validation.{hpp,cpp}`, ADR 0123/0126/0127/0130/0131/0132/0133/0136; генератор JSON-контрактов разделён на ограниченные модули `json_contract_*`, а closeout-исправления архивных фактов пишутся в append-only реестр `quality/archive-fact-corrections.tsv`).
  История волн 3–6 и их переходы — в ADR 0059, 0060, 0062, 0065, 0077,
  0078, 0079, 0082, 0086, 0089, 0090, 0098, 0124 и [`docs/adr/README.md`](adr/README.md); сводка принятых
  floor'ов — в
  [`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors).
- **Complexity**: `python3 cmake/check_complexity.py`, цель `complexity-check`,
  CTest `nexigen_complexity_gate` — жёсткий предел **CCN 15**, цель **12**;
  для нового GUI-инструмента средняя CCN ≤ 3.0 (таргет 2.5). Сейчас гейт зелёный,
  средняя CCN по проекту ~3.0.
- **Format**: clang-format **22.x** (`format` / `format-check`, CI job `format`).
- **Тесты**: zero-dependency харнесс `NX_CHECK` (без GTest/Catch2), CTest
  (точное число записей для конкретной конфигурации печатает
  `ctest --test-dir <build-dir> -N`; COM-free, COM и coverage-деревья
  различаются); GUI-тесты через `xvfb-run` с точными строками вывода
  (`UI_VIEWS`, `UI_FOCUS`, `UI_SPLASH`, `UI_ACTIONS`).
- Дополнительно: libFuzzer для парсеров и wire-форматов (пять целей; `NEXIGEN_BUILD_FUZZERS`, Clang),
  fault injection, latency-гейты (`NEXIGEN_STRICT_LATENCY_TESTS`), бенчмарки
  хранилища (`NEXIGEN_BUILD_STORAGE_BENCHMARKS`), MCAP (`NEXIGEN_ENABLE_MCAP`).
- CI (`.github/workflows/ci.yml`, `CMAKE_BUILD_PARALLEL_LEVEL=2` — не менять):
  `build-test`, `real-cgroup` (opt-in `workflow_dispatch`), `clang`, `format`,
  `coverage`, `com`, `viewers`, `coverage-com`, `flake-nightly`, `tidy`,
  `analyzer-nightly`, `fuzz-nightly`, `mutation-nightly`, `latency-nightly`,
  `supply-chain`, `abi`, `release-bar`, `openspec`, `complexity`.
- Установка: `cmake --install`, `find_package(nexigen CONFIG)`, цели
  `nexigen::core|chrono|logging|metrics|tracing|diagnostics|app|exec|recorder`
  (+ `com`/`phm`/`sm` при gate); пакет сам разрешает `Threads` и nlohmann.

## 6. Процесс и знания

- **OpenSpec** — единственный источник требований: `openspec/specs/`, изменения в
  `openspec/changes/` (proposal → delta specs → design → tasks), архив —
  `openspec/changes/archive/`. Валидация: `openspec validate --specs --strict` и `openspec validate --changes --strict`; скиллы
  `openspec-*` в `.opencode`.
- **Issue tracker** — markdown в `.scratch/<feature-slug>/`:
  `issues/NN-<slug>.md` со строками `Status:`, `Type:`, `Blocked by:` (см.
  `docs/agents/issue-tracker.md`).
- **Домен** — `GLOSSARY.md` в корне + ADR в `docs/adr/`
  (`docs/agents/domain.md`), навигация — [`docs/adr/README.md`](adr/README.md). Принятые ADR: time-source policy, время жизни
  телеметрических хэндлов, диагностический канал, 16-байтовый app id.
- **Беклог** — `TODO.md` (P0–P3) и `docs/em-deferred.md` (осознанно отложенное).
- **Новый monitor-инструмент** — строго по `docs/agents/monitor-tool-recipe.md`:
  сначала коммитится компилирующийся скелет, CCN 12 (hard 15), `PaneSpec`-таблицы,
  CTest + coverage с первого коммита, golden pane list; после поставки —
  обновить refinement log.
- **graphify** — граф знаний в `graphify-out/` (god nodes, сообщества,
  query/path/explain); после правок — `graphify update .`.
- `docs/articles/` — публицистические разборы подсистем (logging, com, platform).

## 7. Отложено / беклог (кратко)

- **`TODO.md`**: P3-38(b) —
  `rename-machine-manifest` отложен отдельной сменой (`HostCapacity`, P3-38(a),
  и разрезка `HttpServer::Impl`, P3-30, закрыты).
- **`.scratch/` (Status: open)**: `viewer-observability` (локальная наблюдаемость
  canview/logview без демонов) и `canview-heatmap` (доводить или выключить opt-in).
  `canopen-observability` — `resolved`, в открытые не входит.
- **`docs/em-deferred.md`**: REQ_EM_010 authentic execution (SHA-256 для
  executable/manifest/settings уже есть; остались подпись и security-лог),
  полная capability-политика `CAP_SYS_NICE`, REQ_SM_008 OTA/UCM, YAML-манифесты
  (конфликт с mandate 12), переименование `logging→log`/`tracing→trace`
  (BREAKING), event-нотификация `StatePublication` (сейчас polling).
- **Спеки/доки**: trace sessions/category gating (`add-trace-session-control`),
  kernel ftrace (`add-ftrace-capture`), Perfetto `.pftrace`
  (`add-perfetto-export`); MP4/MKV remux — до `nexigen_media`;
  `context_id` в `LogFrame` зарезервирован.

## 8. Правила для новой функциональности

1. Начни со спеки в `openspec/specs/<module>/<capability>/spec.md`, затем код;
   задачи — в `.scratch/<feature-slug>/issues/`.
2. Ничего не выделяй и не блокируй на producer/worker hot path; всё тяжёлое — на
   cold path.
3. Ошибки — только `ErrorCode`/`com::Error`/модульные `*Error`, без исключений;
   никогда `.value()` у `Result`.
4. Публичный тип обязан получить `to_string` + `to_json`/`from_json` +
   `std::formatter` (для enum — ещё `constexpr` пару).
5. Всё, что тянет iceoryx2, — строго за `NEXIGEN_ENABLE_COM`; ядро модуля не
   видит `iox2::`. Новые фиксированные кадры — trivially copyable, pointer-free,
   с `static_assert(sizeof(...))`, 16-байтовым `app_id` и счётчиками дропов.
6. Не создавай второй `FetchContent` для ImGui/GLFW — только
   `cmake/GuiDependencies.cmake`; для мониторов — рецепт из §6.
7. Проверки перед сдачей: `clang-format`, `check_complexity.py`, CTest во всех
   деревьях (Release/ASan/TSan/COM), `coverage` при новом коде, `graphify update .`.
8. Сборка локально — `scripts/build.sh` / `cmake --build ... -j 64`.
9. Комментарии/доки в коде — по-английски; архитектурные документы и беклог —
   по-русски.

## 9. Куда смотреть

| Вопрос | Документ |
|---|---|
| Карта проекта и инфраструктуры | `docs/project-overview.md` |
| Глубокая архитектура, диаграммы, контракты | `docs/architecture.md` |
| Event-система и `EventHeader` | `docs/com-event-system.md` |
| Формат сессий и `nexigen-export` | `docs/recorder.md` |
| Trace-демон и дампы | `docs/trace-daemon.md` |
| Низкие задержки, потоки, метрики | `docs/low-latency-guide.md`, `docs/thread-management.md`, `docs/metrics-guide.md` |
| Suite execution | `docs/exec-suite.md` |
| Термины и спорные названия | `GLOSSARY.md` |
| Решения | `docs/adr/` |
| Требования по capability | `openspec/specs/<module>/<capability>/spec.md` |
| Беклог и приоритеты | `TODO.md`, `docs/em-deferred.md`, `.scratch/` |
| Примеры | `examples/` (`app`, `logging`, `metrics`, `tracing`, `exec`, `recorder`, `integration`) |
| Граф знаний | `graphify query "<вопрос>"` / `graphify explain` / `graphify path` |
