# nexigen-cpp — контекст проекта

Сжатый брифинг для загрузки в контекст ИИ-модели перед проработкой новых функций.
Снимок: **27.11.2026**, база `4aafb55` + волна P2-24…26 в рабочем дереве.
Источники: `README.md`, `docs/project-overview.md`, `docs/architecture.md`,
`openspec/specs/`, `GLOSSARY.md`, `docs/adr/`, `CMakeLists.txt`.

Актуальные факты репозитория (не зависят от даты снимка ниже; обновляются
`python3 cmake/check_architecture_docs.py --root . --write`):

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 19 |
| `headers_total` | 608 |
| `headers_public` | 556 |
| `headers_detail` | 52 |
| `source_cpp` | 249 |
| `cli_tools` | 20 |
| `capabilities` | 198 |
| `requirements` | 1531 |
| `scenarios` | 4371 |
| `adrs` | 79 |
| `archived_changes` | 363 |
<!-- architecture-facts:end -->

## 1. Что это

`nexigen-cpp` — ядро экосистемы **nexigen** (рядом: `nexigen-csharp`,
`nexigen-python`): платформа **C++23** для Linux под жёсткий real-time, HIL-стенды
и симуляторы аппаратуры, **плюс** инженерная инфраструктура — демоны, утилиты и
GUI-инструменты. Ubuntu 26.04 LTS, x86-64/ARM64. Актуальные счётчики модулей,
заголовков, спецификаций и инструментов — в таблице фактов в начале документа;
датированный снимок объёма на 27.11.2026 — ~151 k строк C++, ~1 060 файлов.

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
| R2 | `com` | `nexigen_com` | STATIC, **gate** | SOA поверх iceoryx2: `Node`, pub/sub, request/response, `Event`/`EventChannel`, `Field`, `WaitSet`, `ServiceManifest`, E2E |
| R3 | `diagnostics` | `nexigen_diagnostics` | STATIC | `Stopwatch` / `ScopedStopwatch`, бюджеты РВ, снимки лапов |
| R3 | `logging` | `nexigen_logging` | STATIC | Асинхронные логгеры (Console/File/Composite/Null), `LogRecord` с отложенным форматом, anti-spam, ротация, `LogFrame`/`nexigen-logd` |
| R3 | `metrics` | `nexigen_metrics` | STATIC | Counter/Gauge/StateGauge, explicit+exponential histogram, descriptive stats, `MetricProvider`, sinks, Prometheus, `MetricFrame` |
| R3 | `tracing` | `nexigen_tracing` | STATIC | `TracerProvider` (~10 MiB), `ScopedSpan`, контекст между потоками/процессами, console/JSONL/Chrome(Perfetto) sinks, `SpanFrame` |
| R4 | `recorder` | `nexigen_recorder` | STATIC | Self-contained raw-сессии: `.nxrec` + `.nxidx` + `.nxvid` + `session.json`, writer/reader, CRC-32C, ротация/retention, inventory; schema-layout берёт из `wire::schema`. **Не линкует COM/media/MCAP** |
| R4 | `phm` | `nexigen_phm` | STATIC, gate | Checkpoints (alive/logical/deadline), claims/security, recovery, fault log, `/dev/watchdog` |
| R4 | `sm` | `nexigen_sm` | STATIC, gate | Арбитраж Function Groups, RootFG, LSM, UCM, аудит переходов, `ApplicationStateReporter` |
| R5 | `app` | `nexigen_app` | STATIC | CLI, слияние настроек, telemetry layout, `TelemetryCore`/`Application` и политики (`ConsolePolicy`/`FilePolicy`/`NullPolicy`/COM-gated `Iceoryx2Policy`), definitions-support: 10 заголовков по реестру `cmake/definitions-support.tsv` (3 `both` + 7 `com_only`), надзор, `signalfd` |
| R5 | `synchro` | `nexigen_synchro` | STATIC, gate | Фазовая сетка поверх `com` event-каналов: `SyncGenerator`/`SyncConsumer`/`SyncRunner`, `SyncSchedule`, watchdog, латентность IPC/e2e |
| R6 | `exec` | `nexigen_exec` | INTERFACE | Suite/instance lifecycle, detached-супервизор, `fork`/`setsid`/`execvp`, readiness, Function Groups, манифесты, cgroup/rlimit; INTERFACE-зонтик над `exec_manifest`/`exec_state_control`/`exec_supervision` |
| R4 | `canopen` | `nexigen_canopen` | STATIC | Транспортно-независимые CANopen-примитивы: CiA 306 EDS/DCF, PDO unpack, SDO decode/segmented, COB-ID routing, NMT/EMCY словари. Зависит от `core`, `wire`, `logging`, `metrics`; **без COM** |
| R3 | `hw` | `nexigen_hw_can` | STATIC | CAN ISO-11898: `CanDriver`, channel config/tracker, ring/filter, service names; COM-мосты в `nexigen_hw_can_com` |
| R7 | `hub` | `nexigen_hub` | STATIC | Discovery (inotify), tailer'ы с `GapMarker`, один epoll-цикл, HTTP/SSE + web UI, read-only |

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
/ **iceoryx2 frame** → `logd`/`metricsd`/`traced`/`recd` → диск/сессии → `hub` →
HTTP/SSE/Prometheus. Время: `chronod` → shm-блок `/nexigen-timebase` → все
приложения и sink'и.

## 3. Инструменты (`tools/`)

- **Управление**: `nexigen-exec` (CLI suite/instance), `nexigen-em` (front-end EM,
  тот же detached-супервизор), `nexigen-sm`, `nexigen-phmd`, `nexigen-chronod`
  (time-base демон; единственный «всегда собирается» демон, без COM).
- **Телеметрия**: `nexigen-logd` (JSONL), `nexigen-metricsd` (Prometheus +
  JSONL-история), `nexigen-traced` (RAM-ring, дамп `incident_trace_<UTC>.nxtr`),
  `nexigen-recd` (сессии `.nxrec`), `nexigen-export` (`inspect`/`list`/`info`/
  `extract`/`verify`; JSONL/Perfetto/MCAP, MP4/MKV — follow-up).
- **Обсерватория**: `nexigen-hub` (HTTP/SSE + web UI), `nexigen-logview`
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
  `BUILD_EXAMPLES=OFF`.
- `nexigen_com` линкует `iceoryx2-cxx::static-lib-cxx` и требует RTTI (iceoryx2
  выводит имена payload-типов через `typeid`). В COM-сборке `-frtti` действует
  согласованно для всех TU, чтобы смешение `-fno-rtti`/`-frtti` не ломало ABI
  `std::shared_ptr`; production-код RTTI не использует (запрет и проверка
  compile-команд — `cmake/check_rtti_policy.py`). COM-free сборка остаётся
  на `-fno-rtti`. Это осознанное исключение зафиксировано в
  `docs/adr/0048-com-rtti-mode.md`.
- `com` — тонкая обёртка, скрывающая `iox2::` от прикладного кода; `com::Error` —
  своя модель ошибок, типы iceoryx2 наружу не протекают.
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
- **Имена сервисов**: `Nexigen/Log/nexigen`, `nexigen/metrics/stream` (+`Event`),
  `nexigen/trace/stream`, `Nexigen/SM/State/<group>` (Field),
  `Nexigen/SM/TriggerIn`, `Nexigen/SM/Recovery`(+`Ack`), `Nexigen/PHM/Claim`,
  `Nexigen/PHM/Security`, `Nexigen/PHM/ExecutionState`, `Nexigen/EM/State/<app>`,
  `Nexigen/EM/StateCommand`, CAN — `nexigen/hw/can/<ch>/rx|tx` и `vbus/rx`.
- **Ловушка waitset'ов**: активации iceoryx2 level-triggered; если не вызвать
  `try_wait()`/`drain()` для сработавшего listener, `wait_for()` крутится без сна
  (наблюдалось как 100–200 % CPU). `EventConsumerSet` и все демоны дренируют
  активации перед обработкой.
- **Только с COM** собираются `phm`, `sm`, `synchro`, `hw_can_com`, демоны
  `nexigen-logd`/`-metricsd`/`-traced`/`-recd`/`-phmd`/`-sm`/`-em`, CAN-консоль
  (`canmon`/`canrx`/`cantx`/`canvbus` и `-hw`-варианты) и GUI-инструменты.
  Без gate собираются `nexigen-exec`, `nexigen-hub`, `nexigen-chronod`
  и `nexigen-export`; библиотеки `hw_can` и `canopen` тоже COM-независимы.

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
  потолки ужаты ADR 0080, внутренний цикл — targeted build/ctest, bounded
  parallel static gate runner, `--tier ci` без clang-tidy; self-test —
  `nexigen_test_cycle_report_selftest`).

- Оси матрицы: Debug (+`NEXIGEN_ENABLE_FAULT_INJECTION`), Release
  (`-O3 -march=native`+LTO, `-Werror`), Portable Release
  (`-DNEXIGEN_NATIVE_ARCH=OFF`), TSan, ASan/UBSan (TSan+ASan — ошибка конфигурации),
  Clang с C++23-libstdc++; плюс COM-деревья, coverage и GUI.
- **Coverage**: `NEXIGEN_ENABLE_COVERAGE=ON`, цель `coverage`; все пороги
  читаются из [`quality/ratchet.tsv`](../quality/ratchet.tsv) (не передаются как
  `-DNEXIGEN_COVERAGE_FAIL_UNDER`), контракт и правила скоринга — в
  [`docs/agents/quality-gates.md`](agents/quality-gates.md#coverage). Канонические
  тиры: `scripts/validate.sh --tier coverage` (non-COM; измерено **96.7 %**,
  `app` 97.8 %, `tools` 97.8 %, `hw` 100.0 %), `--tier coverage-com` (COM + все
  три headless-вьювера, scope `com-viewers`, измерено **95.4 %**, floor
  **95.2 %**, цель сведена к floor с датой `-` по ADR 0058; волна 3 по ADR
  0063: `app` 97.6 % против floor 97.5, `tools-hw` 100.0 %, `hw` COM 96.2 %,
  `com` 97.5 % против floor 97.4, ветви `com` 89.0 % против floor 87.3,
  три файловых цели 100.0 %, viewer/tool floors `canview` 89.7 / `logview`
  91.3 / `videoview` 92.8 / `tools` 97.8; остаточные 70 строк `com` и 48
  строк `app` классифицированы по `path:line` в ADR 0063) и быстрый
  `--tier viewers` (headless-контракт без coverage). COM без вьюверов
  использует scope `com`, non-COM — `-`.
- **Traceability**: `cmake/check_traceability.py` (198/198 capability) и
  `cmake/gen_scenario_map.py --check` (1 042 / 4 356 сценариев = **23.92 %**,
  глобальный floor **23.92**, target 100; staged module floors `app` 40.82,
  `com` 68.02, `exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46,
  `core` 8.63, `canopen` 8.10, `hw` 33.24, `synchro` 100.0; ADR 0072; CTest
  `nexigen_scenario_map_selftest`). Сканер принимает аннотации под `tests/` и
  tool-local `tools/*/tests/`. Остаточные 3 314 сценариев закрываются
  следующими волнами.
- **Compile surface**: `cmake/check_json_free.py`,
  `check_build_budget.py`, `check_header_closure.py`; после волны 3 (ADR 0059)
  `json_reach_share` **1.8 %** (10 / 567), `json_direct_carriers` **8**
  (намеренные keepers), `header_closure_over_50` **3**, JSON-free список
  **242** заголовка (+35), выборка header-cost выросла до **41** (максимум 1 602.7 ms <
  5 000 ms, худший spread 13.2 %, протокол warmup/interleaved; графовые метрики
  решают, тайминг подтверждает — ADR 0060). Inline diagnostic `to_json`-шаблоны и хелперы включают только
  `nlohmann/json_fwd.hpp` и делегируют построение compiled-хелперам в
  существующих unit'ах (`src/metrics/snapshot_format.cpp`,
  `src/tracing/vocabulary_json.cpp`, `src/tracing/record_format.cpp`,
  `src/app/supervision_settings.cpp`); closures `instance_stop` 14 → 7,
  `span_record` 10 → 9, `application_impl_definitions` 149 → 148,
  `telemetry_core_impl` 95 → 94. Compile-surface wave 4 (ADR 0062) закрыла
  слой support/private-заголовков: `ApplicationSupervision`
  и `ExecutionTimeMonitor` становятся declaration surface поверх скомпилированных
  pimpl (11 / 43), `SignalWatcher` и загрузчик command-line настроек уходят в
  `src/app/telemetry_core.cpp` (`telemetry_core_impl` 90), synchro-регистрация
  метрик компилируется в `src/synchro/endpoint_stats.cpp` (support-closures
  97 / 86 / 94), а `suite_runtime_state.hpp` использует forward-декларации (46);
  также снижены `application_impl_state` 64 → 47 и
  `application_impl_definitions` 148 → 129, выборка header-cost **48**
  (max median 1 418.5 ms / max 1 448.4 ms < 5 000 ms, худший spread 19.1 % —
  тайминг записан как inconclusive по ADR 0060, решают графовые метрики).
  JSON reach/direct carriers/closure >50 и 8 намеренных keepers не менялись.
  Compile-surface wave 5 (ADR 0065) добавляет time-trace аудит и следующие
  границы: `TelemetryCoreRuntime` в `src/app/telemetry_core.cpp` снижает
  `telemetry_core_impl` 90 → 74, compiled `ApplicationConsumerSet`/
  `EmbeddedTimeBaseGuard` — `application_impl_state` 47 → 36 и
  `application_impl_definitions` 129 → 98; synchro создаёт
  `EventProducer`/`EventConsumer` напрямую (closures 97/86/94 → 87/76/85);
  `ExecutionManagerMetrics` становится declaration surface над compiled `Impl`
  (`execution_time_monitor` 43 → 17, `suite_runtime_state` 46 → 20);
  `virtual_can_driver.hpp` — declaration surface (closure 60 → 16), поэтому
  `header_closure_over_50` **3 → 2**, выборка header-cost **48 → 49**
  (max median 1 362.7 ms / max p95 1 412.1 ms < 5 000 ms, худший spread 18.7 %,
  контрольный дрейф +45.7 % — тайминг снова inconclusive по ADR 0060,
  решают графовые метрики), report-only `incremental_p95_ms` 740.9 → 727.0 ms.
  JSON reach/direct carriers остаются 1.8 % / **8**; принятый остаток — 2
  публичных заголовка с closure >50 (`application_events.hpp` 55,
  `iceoryx2_logger.hpp` 64), 8 JSON keepers / 10 reachable public headers и
  измеренные closures `telemetry_core_impl` 74, `application_impl_definitions`
  98, `application_impl_state` 36, synchro supports 87/76/85, exec supports
  17/20, а также 7 файлов / 14 строк exclusions и 70/48 классифицированных
  защитных строк `com`/`app` по ADR 0063. Это принятые floor'ы, а не забытый
  долг: они перечислены в
  [`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors).
  Compile-surface wave 6 (ADR 0079) переводит `CanReceiver` и
  `CanTransmitter` на declaration surfaces над скомпилированным `Impl` в
  существующих `src/hw/can/com/{can_receiver,can_transmitter}.cpp`: closures
  55/53 → 43, registry closures 40 → 42 строки, `header_closure_over_50`
  **4 → 2** (остались только `application_events.hpp` 70 и
  `iceoryx2_logger.hpp` 63), header-cost sample **47 → 49** (max median
  1 313.1 ms / max p95 1 319.2 ms < 5 000 ms, худший spread 18.2 %,
  контрольный дрейф −2.48…+2.14 %; spread-хвост inconclusive для доказательства
  по ADR 0060, решают графовые метрики). Публичный API/поведение/диагностика/
  потоки не менялись; добавлена одна cold-allocation `Impl` на мост.
  Публичных заголовков, `.cpp`, модулей, рёбер и целей не добавлено
  (556 публичных / 608 всего после ADR 0077, `source_cpp` 249).
- **Complexity**: `python3 cmake/check_complexity.py`, цель `complexity-check`,
  CTest `nexigen_complexity_gate` — жёсткий предел **CCN 15**, цель **12**;
  для нового GUI-инструмента средняя CCN ≤ 3.0 (таргет 2.5). Сейчас гейт зелёный,
  средняя CCN по проекту ~3.0.
- **Format**: clang-format **22.x** (`format` / `format-check`, CI job `format`).
- **Тесты**: zero-dependency харнесс `NX_CHECK` (без GTest/Catch2), CTest
  (~57 записей в Debug, больше в COM/coverage); GUI-тесты через `xvfb-run`
  с точными строками вывода (`UI_VIEWS`, `UI_FOCUS`, `UI_SPLASH`, `UI_ACTIONS`).
- Дополнительно: libFuzzer для HTTP-парсера (`NEXIGEN_BUILD_FUZZERS`, Clang),
  fault injection, latency-гейты (`NEXIGEN_STRICT_LATENCY_TESTS`), бенчмарки
  хранилища (`NEXIGEN_BUILD_STORAGE_BENCHMARKS`), MCAP (`NEXIGEN_ENABLE_MCAP`).
- CI (`.github/workflows/ci.yml`, `CMAKE_BUILD_PARALLEL_LEVEL=2` — не менять):
  `build-test`, `real-cgroup` (opt-in `workflow_dispatch`), `clang`, `format`,
  `coverage`, `com`, `viewers`, `coverage-com`, `flake-nightly`, `tidy`,
  `analyzer-nightly`, `fuzz-nightly`, `mutation-nightly`, `latency-nightly`,
  `supply-chain`, `abi`, `release-bar`, `openspec`, `complexity`.
- Установка: `cmake --install`, `find_package(nexigen CONFIG)`, цели
  `nexigen::core|chrono|logging|metrics|tracing|diagnostics|app|exec|hub|recorder`
  (+ `com`/`phm`/`sm` при gate); пакет сам разрешает `Threads` и nlohmann.

## 6. Процесс и знания

- **OpenSpec** — единственный источник требований: `openspec/specs/`, изменения в
  `openspec/changes/` (proposal → delta specs → design → tasks), архив —
  `openspec/changes/archive/`. Валидация: `openspec validate --strict`; скиллы
  `openspec-*` в `.opencode`.
- **Issue tracker** — markdown в `.scratch/<feature-slug>/`:
  `issues/NN-<slug>.md` со строками `Status:`, `Type:`, `Blocked by:` (см.
  `docs/agents/issue-tracker.md`).
- **Домен** — `GLOSSARY.md` в корне + ADR в `docs/adr/`
  (`docs/agents/domain.md`). Принятые ADR: time-source policy, время жизни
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

- **`TODO.md`**: дашборд метрик в web UI `nexigen-hub`; P3-38(b) —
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
| Hub API/UI | `docs/nexigen-hub.md` |
| Низкие задержки, потоки, метрики | `docs/low-latency-guide.md`, `docs/thread-management.md`, `docs/metrics-guide.md` |
| Suite execution | `docs/exec-suite.md` |
| Термины и спорные названия | `GLOSSARY.md` |
| Решения | `docs/adr/` |
| Требования по capability | `openspec/specs/<module>/<capability>/spec.md` |
| Беклог и приоритеты | `TODO.md`, `docs/em-deferred.md`, `.scratch/` |
| Примеры | `examples/` (`app`, `logging`, `metrics`, `tracing`, `exec`, `recorder`, `integration`) |
| Граф знаний | `graphify query "<вопрос>"` / `graphify explain` / `graphify path` |
