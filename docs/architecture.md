# Архитектура nexigen

Документ описывает устройство платформы `nexigen-cpp`: состав модулей, их
границы, зависимости и взаимодействие компонентов в рантайме. Он собран по
публичным заголовкам `include/nexigen/`, спецификациям `openspec/specs/` и
целям сборки `CMakeLists.txt`.

Актуальные счётчики репозитория (модули, заголовки, спецификации, ADR и архивные
смены) приведены в сгенерированном блоке фактов ниже; он обновляется командой
`python3 cmake/check_architecture_docs.py --root . --write`, а не вручную.

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 18 |
| `headers_total` | 534 |
| `headers_public` | 480 |
| `headers_detail` | 54 |
| `source_cpp` | 276 |
| `cli_tools` | 22 |
| `capabilities` | 252 |
| `requirements` | 1934 |
| `scenarios` | 5953 |
| `adrs` | 145 |
| `archived_changes` | 441 |
<!-- architecture-facts:end -->

Тестовые источники: `cmake/test-size-budget.tsv` — `# ceiling 0` без строк
после финальной волны `split-test-suites-wave3` (ADR 0124); девять последних
наборов разделены по швам с сохранением CTest, проверок и `@scenario`-привязок.

## 1. Назначение и принципы

`nexigen-cpp` — библиотека C++23 для Linux для систем жёсткого реального
времени и симуляторов аппаратуры. Платформа даёт приложению готовые
примитивы времени, телеметрии, межпроцессного обмена, супервизии процессов,
управления состояниями и наблюдаемости.

Контракт платформ и профилей сборки — [`platform-support.md`](platform-support.md)
и ADR 0141: Tier 1 — Linux x86-64 (CI baseline Ubuntu 24.04 / `gcc:15`,
production target Ubuntu 26.04 LTS, GCC 15.2+ / Clang 18+, CMake 3.28+),
Tier 2 — экспериментальный Linux ARM64 без CI/latency/ABI/package-гарантий,
non-Linux — не поддерживается и падает fail-closed на configure. Профили:
Base COM-free (`NEXIGEN_ENABLE_COM=OFF`, по умолчанию, без Rust/iceoryx2,
`-fno-rtti`), Full COM + iceoryx2 (producer — Rust/cargo и `-frtti`,
установленный пакет самодостаточен) и non-production stub
(`NEXIGEN_COM_BACKEND=stub`).

Инварианты, общие для всех модулей:

- **Контракт первичен.** Поведение описывается capability-спецификациями в
  `openspec/specs/<module>/<capability>/spec.md`; код приводится к спецификации,
  а не наоборот.
- **Ошибки без исключений.** `-fno-exceptions` глобально; COM-free сборка —
  `-fno-rtti`, COM-on — `-frtti` для всех TU через `nexigen_options` (ADR 0048:
  iceoryx2 использует `typeid`, смешение режимов ломает ABI). Production-код
  RTTI-конструкции не использует — запрет проверяет
  `cmake/check_rtti_policy.py`. Публичные fallible-API возвращают
  `core::Result<T, ErrorCode>` (или `core::Status`). Ветвление — по
  `has_value()`/`.error()`, вызов `.value()` запрещён.
- **Горячий путь без выделения памяти и блокировок.** Производитель пишет
  только в свой SPSC-shard; форматирование, JSON и файловый ввод-вывод
  вынесены на холодный путь.
- **Один namespace — один модуль.** Внутренности живут в `detail/` и не
  являются публичным контрактом. Зависимости направлены только вниз.
- **Граф связей согласован с графом включений.** `cmake/check_link_graph.py`
  проверяет, что каждый включённый модуль достижим объявленной link-связью
  нужной видимости, что связи идут только вниз по `cmake/layering.tsv` и что
  нет связей без включений. Модель — all-options-on: связи внутри
  `if(NEXIGEN_ENABLE_COM)` считаются присутствующими, а конфигурация без опции
  проверяется сборкой. Решение — `docs/adr/0017-link-graph-gate.md`.
- **Опциональный COM-слой.** Всё, что требует iceoryx2 (Rust), собирается
  только при `NEXIGEN_ENABLE_COM=ON`; остальные модули от него не зависят.
- **Сериализация как мандат.** Публичные типы имеют холодные `to_string()`,
  ADL `to_json`/`from_json` (при `JSON_NOEXCEPTION=1`), а перечисления —
  `constexpr to_string`/`from_string` и `std::formatter`.
- **Концепты для развязки.** Общие структурные контракты (`Message`,
  `LevelLogger`, `Logger`, `Sink`, `LifecycleSink`, `CounterLike`, `GaugeLike`,
  `StateGaugeLike`, `DescriptiveStatisticsLike`, `HistogramLike`, `MeterLike`) живут в
  `nexigen::core::concepts`; доменные концепты остаются в своих модулях.
  Sink-и доставляют через `on_event()`/`flush()`, lifecycle-часть —
  `start()`/`stop()`, и связываются общим `core::SinkBinding<Event>`.
  Компонент получает `Meter` и создаёт инструменты сам; указатели на
  инструменты не передаются в другие модули. Выданные хэндлы — заимствованные:
  они memory-safe, пока жив объект `TelemetryCore` (до его разрушения), а
  `shutdown()` останавливает подсистемы (quiesce) и не освобождает их память.
  Полный контракт — ADR `docs/adr/0002-telemetry-handle-lifetime.md`.

## 2. Карта модулей

| Слой | Модуль | CMake-цель | Тип | Заголовки | Назначение |
|---|---|---|---:|---:|---|
| R0 | `nexigen::core` | `nexigen_core` | STATIC | 28 | `Result`/`ErrorCode`, сериализация, `LogLevel`, enum-словари, sink/settings-инфраструктура, integrity-примитивы |
| R1 | `nexigen::runtime` | `nexigen_runtime` | STATIC | 7 | Потоки и очереди: `CpuSet`/`ThreadSpec`/`apply_thread_spec_self`, `thread_management`, `worker_thread`, `affinity`, `spsc_ring_buffer`, `shard_pool`, `worker_tuning`; JSON и `std::formatter` — в отдельных `_json`/`_format` заголовках |
| R1 | `nexigen::wire` | `nexigen_wire` | STATIC | 10 | CAN wire vocabulary (`CanMessage`, `CanMessageBatch`, `CanChannelStatus`, enums/flags, event-code) и POD schema-layout (`wire/schema/schema_layout.hpp`, `FieldDescriptor`, `fields_to_json`) с out-of-line `to_string`/JSON-определениями; зависит только от `core` |
| R1 | `nexigen::contracts` | `nexigen_contracts` | STATIC | 23 | Core-only лексика состояний, recovery, RootFG и `MetricLabels`: plain payload'ы и enum'ы для `exec`/`sm`/`phm`/`app`/`tracing`/`metrics`; зависит только от `core` |
| R2 | `nexigen::chrono` | `nexigen_chrono` | STATIC | 46 | `Timestamp`, `CivilTime`, калиброванный TSC, `Provider`/`Worker`, UTC-смещение, time-sync монитор, **time base (домены, seqlock-блок, `nexigen-chronod`)**, sinks и настройки |
| R2 | `nexigen::com` | `nexigen_com` | STATIC, gate | 64 | Транспортно-нейтральный SOA-фасад (`Node`, pub/sub, request/response, `Event`, `Field`, `WaitSet`, `ServiceManifest`, E2E) поверх приватного backend seam (iceoryx2 по умолчанию, stub — smoke) |
| R4 | `nexigen::canopen` | `nexigen_canopen` | STATIC | 38 | CiA 306 EDS/DCF, PDO unpacking, SDO frame assembly, COB-ID routing; `canopen_decode` — декодеры, реестр узлов, EDS-кэш; `canopen_observability` — runtime-телеметрия |
| R3 | `nexigen::hw` | `nexigen_hw_can` | STATIC | 13 | CAN ISO-11898: `CanDriver`, channel config/tracker, ring/filter, service names; `nexigen_hw_can_com` — COM-мосты (`CanPublisher`, `CanReceiver`, `CanTransmitter`) |
| R3 | `nexigen::logging` | `nexigen_logging` | STATIC | 35 | Асинхронные логгеры, `LogRecord`, уровни, anti-spam, ротация, кадры и настройки |
| R3 | `nexigen::metrics` | `nexigen_metrics` | STATIC | 50 | Счётчики, gauge, observable counter, гистограммы, статистика, bounded labels, `MetricProvider`, sinks, кадры |
| R3 | `nexigen::tracing` | `nexigen_tracing` | STATIC | 35 | `TracerProvider`, `ScopedSpan`, контекст трассировки, sinks, кадры и daemon-сессия |
| R3 | `nexigen::diagnostics` | `nexigen_diagnostics` | STATIC | 4 | `Stopwatch`, `ScopedStopwatch`, снимки интервалов |
| R4 | `nexigen::recorder` | `nexigen_recorder` | STATIC | 24 | Raw session storage: `.nxrec`/`.nxidx`/`.nxvid` + `session.json`, writer/reader, `SessionTail` live bounded tail, CRC-32C, rotation/retention, dataset inventory, video refs |
| R5 | `nexigen::app` | `nexigen_app` | STATIC | 32 | Командная строка, настройки, `TelemetryCore`, `Application`, политики, надзор, телеметрическая раскладка, `signalfd` |
| R6 | `nexigen::exec` | `nexigen_exec` | INTERFACE | 61 | Suite/instance lifecycle, супервизия процессов, Function Groups, манифесты, platform controls |
| R4 | `nexigen::phm` | `nexigen_phm` | STATIC, gate | 27 | Platform Health Management: супервизия, checkpoints, claims, recovery, watchdog, `PhmStatusSnapshot` и health listeners |
| R4 | `nexigen::sm` | `nexigen_sm` | STATIC, gate | 15 | State Management: арбитраж Function Groups, RootFG, LSM, UCM, readiness `ApplicationStateReporter`, единый `SmStatusSnapshot` на `SM/Status` |
| R5 | `nexigen::synchro` | `nexigen_synchro` | STATIC, gate | 22 | Фазовая сетка поверх `com` event-каналов: `SyncGenerator`, `SyncConsumer`, `SyncRunner`, непрерывность фаз, watchdog |

`nexigen_exec` — INTERFACE-зонтик ранга 6 над тремя упорядоченными
STATIC-подцелями внутри того же модуля и namespace: `nexigen_exec_manifest`
(манифесты/layout/словарь), `nexigen_exec_state_control` (трекер и
unrecoverable state) и `nexigen_exec_supervision` (процессы, супервизор,
Function Groups). Граф подцелей ацикличен (`manifest` → `state_control` →
`supervision`), каждая из 61 шапки `exec` принадлежит ровно одной цели, все
подцели экспортируются и устанавливаются (ADR 0046).

Дополнительные цели, появляющиеся только при `NEXIGEN_ENABLE_COM=ON`:
`nexigen_state_client` (приёмная сторона `SetState` в EM),
`nexigen_exec_control` (COM-реализация `ControlHost`), интерфейсные обёртки
`nexigen_logging_com`, `nexigen_metrics_com`, `nexigen_tracing_com` для
COM-sink'ов, а также `nexigen_synchro` (фазовая синхронизация поверх
event-каналов).

CAN-слой отделён от `com`: wire-словарь (`nexigen_wire`, ранг 1) и
контракт драйвера не зависят от iceoryx2, а `nexigen_hw_can_com` добавляет
`CanPublisher` и мосты `CanReceiver`/`CanTransmitter`. `CanClient`,
`CanToolOptions` и `EdsBinding` вынесены в tool-only `tools/can-support`
(`nexigen_can_tool_support`, namespace `nexigen::tools::can`) и не входят в
установленную библиотечную поверхность (ADR 0044).
POD schema-layout (`nexigen::wire::schema`: `FieldDescriptor`, `layout_traits`,
`NEXIGEN_SCHEMA_FIELD`/`NEXIGEN_SCHEMA_BLOB`, `fields_to_json`) живёт в `wire`
рядом с CAN vocabulary; `recorder`, `hw` и `synchro` используют его без
обращения к модулю записи (ADR 0043).

`nexigen::core` — STATIC: словарь и шаблоны остаются inline, а JSON-определения
словарных типов компилируются один раз (ADR 0031).
`nexigen::runtime` — STATIC: cold-path определения потоков, affinity и
worker'ов компилируются один раз, а hot-path `SpscRingBuffer`/`ShardPool`
остаются inline-шаблонами в заголовках.
Остальные модули компилируют холодные пути (калибровка, harvest-циклы,
файловый и сетевой ввод-вывод, разбор манифестов) в статические архивы.

`nexigen::recorder` — единственный модуль хранения. Он зависит от `core`,
`runtime`, `chrono` (и приватно от `logging`, `tracing`, `wire`) и по
построению не линкует COM, media, MCAP или FFmpeg.
`nexigen-export` — отдельный on-demand инструмент поверх `nexigen_recorder`
(опционально с MCAP); MP4/MKV остаются follow-up до появления
`nexigen_media`.

## 3. Слои и зависимости

```mermaid
flowchart TB
    subgraph rank6["ранг 6 · исполнение"]
        EXEC["exec<br/>suite · instances · supervision · Function Groups"]
    end

    subgraph rank5["ранг 5 · прикладной слой"]
        APP["app<br/>CLI · settings · TelemetryCore · supervision"]
        SYN["synchro<br/>phase grid · generator · consumer · runner"]
    end

    subgraph rank4["ранг 4 · сервисы и хранение"]
        REC["recorder<br/>session writer/reader · CRC · retention"]
        PHM["phm<br/>supervision · recovery · watchdog"]
        SM["sm<br/>arbitration · RootFG · UCM · LSM · readiness"]
        COP["canopen<br/>EDS/DCF · PDO · SDO · COB-ID"]
    end

    subgraph rank3["ранг 3 · телеметрия и оборудование"]
        DIA["diagnostics<br/>stopwatch"]
        HW["hw<br/>CAN ISO-11898 · адаптеры"]
        LOG["logging<br/>loggers · records · daemon transport"]
        MET["metrics<br/>instruments · provider · sinks"]
        TRC["tracing<br/>provider · spans · sinks"]
    end

    subgraph rank2["ранг 2 · время и транспорт"]
        CHR["chrono<br/>timestamp · stamp source · time base"]
        COM["com<br/>transport-free facade · backend seam"]
    end

    subgraph rank1["ранг 1 · исполнение, провод и контракты"]
        RUNT["runtime<br/>threads · workers · SPSC · shards · affinity"]
        WIRE["wire<br/>CAN wire vocabulary · POD schema layout"]
        CON["contracts<br/>state · recovery · MetricLabels"]
    end

    CORE["core · ранг 0<br/>Result · serialization · enums · settings · integrity"]

    TOOLS["tools/* · nexigen-exec · nexigen-em<br/>nexigen-logd · nexigen-traced · nexigen-metricsd · nexigen-metrics-bridge<br/>nexigen-chronod · nexigen-phmd · nexigen-sm · nexigen-export<br/>nexigen-canview · nexigen-logview · nexigen-videoview<br/>nexigen-observe · nexigen-probe · probe-protocol · viewer-common"]

    COP --> WIRE
    COP --> LOG
    COP --> MET
    COP --> CORE
    EXEC --> APP
    EXEC --> CON
    EXEC --> CHR
    EXEC --> COM
    EXEC --> LOG
    EXEC --> REC
    EXEC --> MET
    EXEC --> RUNT
    EXEC --> CORE
    HW --> CHR
    HW --> COM
    HW --> WIRE
    HW --> CORE
    APP --> LOG
    APP --> MET
    APP --> TRC
    APP --> CON
    APP --> COM
    APP --> PHM
    APP --> CHR
    APP --> RUNT
    APP --> CORE
    SYN --> COM
    SYN --> CHR
    SYN --> LOG
    SYN --> MET
    SYN --> WIRE
    SYN --> RUNT
    SYN --> CORE
    REC --> CHR
    REC --> COM
    REC --> RUNT
    REC --> CORE
    PHM --> CON
    PHM --> COM
    PHM --> RUNT
    PHM --> CORE
    SM --> CON
    SM --> COM
    SM --> RUNT
    SM --> CORE
    CON --> CORE
    DIA --> CHR
    DIA --> CORE
    LOG --> CHR
    LOG --> COM
    LOG --> RUNT
    LOG --> CORE
    MET --> CHR
    MET --> COM
    MET --> CON
    MET --> RUNT
    MET --> CORE
    TRC --> CHR
    TRC --> COM
    TRC --> RUNT
    TRC --> CORE
    CHR --> RUNT
    CHR --> CORE
    COM --> CORE
    COM --> RUNT
    RUNT --> CORE
    WIRE --> CORE

    TOOLS -.-> APP
    TOOLS -.-> EXEC
    TOOLS -.-> HUB
    TOOLS -.-> PHM
    TOOLS -.-> SM
    TOOLS -.-> REC

    classDef optional fill:#fff4d6,stroke:#b8860b,stroke-dasharray: 5 4,color:#333
    class COM,PHM,SM,SYN,TOOLS optional
```

Правила направления включений — их механически проверяет
`cmake/check_layering.py` (capability `quality/module-layering`); правила
размещения типов и модулей для авторов изменений собраны в
[docs/agents/architecture-rules.md](agents/architecture-rules.md):

- `cmake/layering.tsv` — единственный источник ранга: файл модуля M может
  включать только M и модули строго меньшего ранга; ребро на модуль того же
  ранга — тоже нарушение. Ранг меняется одной строкой таблицы и ревью, а не
  правкой гейта.
- `nexigen::contracts` (ранг 1) владеет общей лексикой состояний, recovery,
  RootFG и bounded `MetricLabels`; `exec`, `sm`, `phm`, `app`, `metrics` и
  `tracing` зависят от него вниз, а не друг от друга. Модуль core-only:
  зависит только от `core` и не включает `com`; COM-поведение readiness
  перенесено в COM-gated `sm` (`nexigen::sm::ApplicationStateReporter`).
- `detail/` чужого модуля не включается. Инструмент в `tools/` может
  использовать `detail/` модуля, который он оборачивает; `core/detail`
  считается и записан в baseline, пока утилиты не вынесены в публичные
  заголовки.
- Помеченный shim (`// nexigen-shim: forwards to ...`) — записанная и датированная
  мера совместимости: он существует только для пути, который выставил релиз, и
  требует строки в `quality/shim-budget.tsv`. Сейчас shim'ов нет; код
  репозитория использует новые пути.
- Старые нарушения записаны в `cmake/layering-baseline.tsv` (deadline и
  reason, строки только удаляются); новая строка, устаревшая строка или
  истёкший deadline валят `scripts/run-quality-gates.sh`, CI и
  `nexigen_layering_gate`. После `layering-contracts` rank-строк не осталось,
  только ceilings `core/detail`.
- Слой `tools/` может держать общую инфраструктуру для своих программ:
  `tools/viewer-common/` с целями `nexigen_viewer_common` (GUI-free состояние
  viewer'ов: `PaneSpec`, `process_cpu_ns()`, ECO trigger, resource guard,
  resource mode) и `nexigen_viewer_common_ui` (тема и splash под GUI-гейтом).
  Слой не зависит ни от одного viewer'а, а viewer линкует его вместо копии;
  повторное форканье валит `cmake/check_viewer_duplication.py` (ADR 0027).
  Каждый viewer держит собственную таблицу фиксированных панелей
  `ui/pane_table.{hpp,cpp}` и headless golden pane-list тест (ADR 0056);
  `tools/support/ui` не создаётся — `tools/viewer-common/` остаётся
  единственным общим слоем viewer'ов.
- `tools/host-facts/` (`nexigen_host_facts`, namespace
  `nexigen::tools::host`) — единый build-tree-only слой read-only сбора
  procfs/sysfs фактов для `nexigen-metrics-bridge` и `nexigen-observe`
  (ADR 0106, правило 3.7). Слой не устанавливает заголовки и не входит в
  `cmake/layering.tsv`, линкует только `nexigen_core` и `nexigen_runtime`,
  содержит явный реестр источников `kHostSources`, ограниченные парсеры,
  кэш медленных источников и общий вычислитель предупреждений; адаптеры
  инструментов не содержат прямых открытий `/proc`/`/sys`. Канонические
  факты и их отображения в bridge-метрики и observe-пути зарегистрированы в
  `quality/host-facts.tsv` (платформенный контракт `host-facts`,
  `cmake/check_host_facts.py`).

## 4. Модули

### 4.1 `core` — словарь платформы

**Ответственность.** Фундамент, на котором стоят все остальные модули:
модель ошибок, сериализация, словари перечислений, общие cold-path утилиты и
криптографические хеши.

**Ключевые типы.**

- `Result<T, E = ErrorCode>` и `Status` над `std::expected`; девять кодов:
  `Ok`, `BufferFull`, `BufferEmpty`, `InvalidArgument`, `SystemError`,
  `NotInitialized`, `RateLimited`, `Conflict`, `ResourceExhausted`.
- `serialization_mandate`, `EnumTraits`, `FixedWriter` — единый контракт
  `to_string`/`to_json`/`from_json`/`std::formatter`.
- `sink_pack::Fanout`, `sink_io`, `settings_io`/`settings_paths`/
  `settings_source`/`settings_diagnostic` — общая инфраструктура sinks и
  настроек (поток-специфичные helpers настроек живут в
  `runtime/thread_management_json.hpp`).
- `integrity`: CRC-32C, CRC-64/XZ, SHA-256, сравнение дайджестов за
  постоянное время, `read_verified(path, sha256)`.

**Горячий/холодный путь.** `core` не владеет hot-path очередями и потоками:
они вынесены в `runtime`. Парсинг настроек, JSON и файловые операции —
cold path.

**Зависимости.** Только стандартная библиотека и `nlohmann/json`.

**Capabilities (12):** `app-id`, `concepts`, `diagnostics`, `integrity`,
`json-free-vocabulary`, `log-level`, `meter-concepts`, `result`,
`serialization`, `settings-vocabulary`, `sink-concepts`, `sink-plumbing`.

### 4.1a `runtime` — потоки, worker'ы и очереди

**Ответственность.** Примитивы исполнения, которые нужны не всем модулям:
размещение и атрибуты фоновых потоков, владение одним нативным потоком,
per-thread SPSC shard'ы, wait-free ring buffer и affinity. Ранг 1: модуль
зависит только от `core`, а каждый его пользователь стоит выше.

**Ключевые типы.**

- `CpuSet` до 1024 CPU, `ThreadSpec` (имя, политика Other/FIFO/RR,
  приоритет, required/best-effort), `ThreadApplyReport` и
  `apply_thread_spec_self` — cold-path применение атрибутов к вызывающему
  потоку.
- `WorkerThread<Body>` — один нативный поток с inline-body, без
  `std::function` и виртуального диспетча; `worker_thread_json.hpp` и
  `worker_thread_format.hpp` — отдельные JSON/format поверхности.
- `SpscRingBuffer<T, Capacity>` — wait-free очередь с одной записью и одним
  чтением, индексы на отдельных cache line; `ShardPool` — пул per-thread
  shard'ов для многопроизводительных путей. Оба остаются header-only: их
  тела — шаблоны на recording path.
- `affinity::pin_self`/`self_affinity` — uint64-маска поверх
  `pthread_*affinity_np`.
- `worker_tuning` — общая политика idle-backoff фоновых потребителей.

**Горячий/холодный путь.** `SpscRingBuffer`/`ShardPool` — hot path и остаются
inline. `affinity`, `thread_management`, нешаблонные части `worker_thread` и
`worker_tuning`, а также `ThreadSpec` settings helpers компилируются в
`src/runtime/`; JSON и `std::formatter` — cold-path companion-заголовки
(`thread_management_json.hpp`, `worker_thread_json.hpp`,
`thread_spec_settings_json.hpp`, `worker_thread_format.hpp`).

**Зависимости.** `core` (PUBLIC) и `Threads::Threads` (PRIVATE).

**Namespace.** Все типы объявлены в `nexigen::runtime`; подпространства —
`nexigen::runtime::affinity`, `nexigen::runtime::thread_management_detail`,
`nexigen::runtime::settings_io`. Таблицы `EnumTraits<SchedulingPolicy>` и
`EnumTraits<ThreadApplyMode>` остаются в `nexigen::core`, потому что
специализируют шаблон `core::EnumTraits` (ADR 0026). Соответствие namespace и
модуля проверяет `cmake/check_module_namespace.py`.

**Capabilities (5 + boundary):** `affinity`, `spsc-ring-buffer`,
`thread-management`, `worker-thread`, `worker-tuning`; граница модуля
описана в `core/runtime-boundary`.

### 4.2 `chrono` — время и калиброванный TSC

**Ответственность.** Монотонное время, гражданское время и UTC, калибровка
TSC, эталонные часы процесса, периодические снимки смещения UTC и контроль
пересинхронизации системных часов.

**Ключевые типы.**

- `Timestamp` — наносекунды монотонного времени; `CivilTime` и
  `utc_offset` — форматирование и преобразование монотонного штампа в UTC по
  снятому смещению.
- `TimeDomainClass` (`system_clock`, `cycle_counter`, `device_clock`) и
  `TimeDomain` (`monotonic_raw`, `monotonic`, `tai`, `realtime`,
  `host_counter`; аппаратные домены — `device_domain_base + index`) —
  двухуровневый словарь доменов. `clock_domain<T>` заменён на
  `time_domain<T>`; `ClockId` и `DomainKind` удалены.
- `StampSource` — hot-path источник штампа: `__rdtsc()` плюс
  зафиксированная при калибровке пара `(tsc_anchor, mono_anchor)` и
  fixed-point множитель; периодическая перекалибровка, монотонный clamp и
  безопасный откат на `Timestamp::now()` при ошибке или на не-x86.
- `Provider<MaxSources>` — «беспоточный» авторитет времени: выдаёт stamper'ы
  производителям, снимает UTC-смещение на холодном пути и доставляет
  снимки в sink по триггеру. Банк источников фиксирован; исчерпание —
  `ResourceExhausted`.
- `Worker` — опциональная демон-обёртка для периодических снимков.
- `TimeBaseBlock` / `DomainCoefficient` — опубликованная таблица доменов:
  хаб `CLOCK_MONOTONIC_RAW` (`monotonic_raw`, identity), системные строки
  `monotonic`/`tai`/`realtime`, TSC (`host_counter`) и аппаратные таймеры,
  каждая с прямыми и обратными Q32-коэффициентами, неопределённостью,
  статусом блокировки, эпохой и интервалами валидности в обеих шкалах.
  Строка — 128 байт; блок — 5120 байт: заголовок, 32 строки, встроенный
  `TimeSnapshot` (896 байт). Блок читается через seqlock без блокировки
  писателя. Транспорт (`TimeBaseSegment`, seqlock) живёт в `chrono::detail`,
  а не в `core`: он типизирован `TimeBaseBlock`, и перенос создал бы обратную
  зависимость `core → chrono`. Это уточнение design D-B.

  Раскладка блока:

  | Смещение | Размер | Поле |
  |---:|---:|---|
  | 0 | 24 | `magic`/`version`/`capacity`/`domain_count` |
  | 24 | 40 | `generation` (24) и `status`/флаги |
  | 64 | 64 | `heartbeat_ns` (отдельная cache line) |
  | 128 | 4096 | 32 × `DomainCoefficient` (128 байт) |
  | 4224 | 896 | `last_snapshot` (`TimeSnapshot`) |

  `TimeSnapshot` публикуется на 1 Гц и содержит поколение карт, boot token,
  `sync_mode`, `ServiceFlags`, системные инстанты, смещения TAI/UTC и
  epoch/value/lock каждого домена; таблицу коэффициентов он не дублирует.
- `TimeBaseEstimator` / `TimeBasePublisher` — оценка карты аппаратного домена
  по парам «тики ↔ хаб» (min-residual) и цикл публикации 10 Гц с историей
  только по изменениям, явными gap'ами, четырьмя системными строками и
  снимком 1 Гц. `DeviceAccessMode` задаёт способ получения пары:
  `phc_cross_timestamp` (`PTP_SYS_OFFSET_PRECISE`), `register_pair`
  (D1–D3 latch под sequence/CRC) или `manual_pair` (счётчик и
  `CLOCK_MONOTONIC_RAW` читаются программно, окно чтения становится
  неопределённостью). У каждого объявленного домена свой backend, оценщик,
  эпоха, строка и история; отсутствующий объявленный домен даёт `Degraded`.
  `ValidatedProviderConfig`/`ValidatedTimeBaseDaemonConfig` создаются через
  вложенные `Builder`, валидированный JSON и validated loader/factory из
  приватного `src/chrono/chrono_config_validation.hpp` (вложенный
  `HardwareDomainConfig` валидируется родителем); бывшие сырые DTO удалены
  (ADR 0120), а
  `chrono-provider-config`/`time-base-daemon-config` зарегистрированы как
  JSON-схемы (ADR 0117).
- `nexigen-chronod` — COM-only инфраструктурный демон: формирует единую
  монотонную шкалу, публикует блок в POSIX shared memory, ведёт
  `chrono.jsonl` и сообщает статус `not_ready/ready/degraded/lost`. Демон
  владеет единственным `chrono::Provider`, снимает им UTC-смещение и передаёт
  его в `TimeBasePublisher`; приложения провайдера не создают. Собирается при
  `NEXIGEN_ENABLE_COM=ON` и отсутствует в COM-free профиле (spec `packaging`).

  Режимы синхронизации: `Standalone` — мастер локальный осциллятор/RTC;
  `PtpSynced` — внешний IEEE 1588 GM через PHC сетевой карты (`ptp4l` и
  `phc2sys` остаются внешними службами, демон их не запускает и не ищет
  процессы); `Holdover` — lock потерян, используется последняя модель дрейфа
  до истечения окна. Политика (`sync_mode` в конфигурации) задаёт ожидание:
  `Standalone`/`Holdover` публикуются как есть, а `PtpSynced` выводится на
  каждом интервале из состояния `CLOCK_TAI` — дисциплинированный TAI даёт
  `PtpSynced`, потеря — `Holdover` на `holdover_window_ns`, затем `Standalone`. `ServiceFlags` отражают наблюдаемое состояние
  (`phc_present`, `tai_available/synchronized`, `host_counter_*`,
  `ptp4l_required`/`phc2sys_required`, `ptp_stack_ready`, `step_detected`,
  `slew_active`, `rt_sched_applied`, `mlock_applied`,
  `declared_domains_complete`), а не наличие процессов.

  Исполнение: `runtime::ThreadSpec` (`SCHED_FIFO`, опциональная affinity),
  best-effort `mlockall(MCL_CURRENT|MCL_FUTURE)` и абсолютные дедлайны
  `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`; обязательный отказ
  атрибута останавливает старт, а `rt_sched_applied`/`mlock_applied` берутся из
  фактического отчёта применения (`DaemonRuntimeReport`), не выставляются
  безусловно. Пороги `TimeSyncMonitor` задаются в конфигурации (`time_sync`).

  Аппаратные домены: `phc_cross_timestamp` читает `PTP_SYS_OFFSET_PRECISE`;
  `register_pair` проходит контракт D1–D3 (двойное чтение `pair_sequence`,
  проверка CRC-32C по D1+D2, отбрасывание torn/stale пар) — при `simulate: true`
  демон поднимает simulated-устройство; `manual_pair` читает счётчик и
  `CLOCK_MONOTONIC_RAW` программно и публикует окно чтения как неопределённость.
  Каждый домен имеет свой backend, оценщик, эпоху, строку и историю.

  Запись сессии: при заданном `record_session_path` демон создаёт
  `recorder::SessionWriter` и через `TimeBaseSessionBridge` пишет по одному
  `TimeBase` на поколение (потеря базы — явный gap) и `TimeSnapshot` на каждый
  новый 1 Гц снимок.
- Sinks: `ConsoleSink`, `JsonFileSink`, `NullSink`, `CompositeSink`;
  `settings` и `snapshot` описывают загрузку конфигурации и сохранение
  смещения.
- `TimeSyncMonitor` сравнивает `CLOCK_REALTIME − CLOCK_MONOTONIC_RAW` и
  классифицирует переходы как `Ok`, `Stepped`, `GoingBackwards`,
  `RateExceeded`; по умолчанию порог шага 1 мс, скорость 500 ppm, окно
  100 мс. Демон вызывает его на каждом 10 Гц сэмпле и переносит вердикт в
  `step_detected`/`slew_active` и lock-состояние строки `realtime`.
  Fixed-point 2-state Kalman (offset, drift, Q12) сглаживает смещения
  `MONOTONIC`/`TAI`/`REALTIME` и даёт неопределённость UTC.

**Зависимости.** `core`.

**Capabilities (12):** `chrono-settings`, `chrono-sink`, `chrono-snapshot`,
`config-api`, `provider`, `stamp-source`, `time-base`, `time-domain`,
`time-format`, `timestamp`, `time-sync`, `worker`.

### 4.3 `com` — межпроцессный обмен (gate)

**Ответственность.** Транспортно-нейтральный публичный SOA-фасад
(`components -> nexigen::com transport-free facade -> private backend seam ->
iceoryx2 | stub`): установленные заголовки не включают и не называют transport,
публичные типы используют opaque handles и raw byte views, а механика
транспорта компилируется в приватном backend unit. CMake выбирает backend во
время configure через `NEXIGEN_COM_BACKEND` (`iceoryx2` по умолчанию,
`stub` — non-production seam smoke); см. ADR 0136.

```mermaid
flowchart LR
    CMP["components: app · sm · phm · exec · hw_can_com · synchro · logging_com"] --> COM["nexigen::com<br/>transport-free facade<br/>opaque handles · raw byte views"]
    COM --> SEAM["private backend SPI<br/>src/com/backend"]
    SEAM --> IOX["iceoryx2 backend<br/>default · production"]
    SEAM --> STUB["stub backend<br/>explicit · non-production smoke"]
```

**Раскладка.** Публичные заголовки сгруппированы по темам:
`com/pubsub/` (издатели, подписчики, sample, waitset, сервисы, ошибки),
`com/event/` (события и их счётчики), `com/field/`, `com/schema/`,
`com/video/` и `com/e2e/`; `com/concepts/` и `com/detail/` остаются
сквозными. Исходники повторяют темы в `src/com/{pubsub,event}/`. Старые
плоские пути удалены (ADR 0021): без релиза shim'ы не нужны; ранг модуля и
`cmake/layering.tsv` не меняются.

**Ключевые типы.**

- `Node` — участие процесса в коммуникационной фабрике.
- `Publisher<T>`/`Subscriber<T>` — публикация и подписка без копирования;
  `Sample<T>`/`SampleMut<T>` — read-only и loaned-представления слота.
- `VariablePublisher<T>`/`VariableSubscriber<T>` — bounded variable-size
  payload: издатель объявляет `max_payload_bytes`, каждый sample несёт явную
  длину, подписчик получает ровно эти байты. `RawSubscriber` понимает оба
  варианта (fixed-size и dynamic). `com::VideoFrameHeader` +
  `make_video_frame_schema_descriptor()` — контракт видео-кадра, который
  источник публикует как обычный `com`-поток.
- `Client<Req, Resp>`/`Server<Req, Resp>` — request/response;
  `PendingResponse` — отложенный ответ.
- `Event`/`EventId` — уведомления; `Field<T>` — последнее опубликованное
  значение; `WaitSet` — мультиплексирование ожиданий в ядре с callback
  progression и RAII-гардами вложений.
- `ServiceManifest`, `ServiceName` — архитектурные параметры сервисов
  (глубина истории, число подписчиков, QoS); размеры payload выводятся из
  типа на этапе компиляции.
- `com/e2e` — E2E-защита: `E2eHeader` (16 байт), профили `None`, `P04`,
  `P05`, `P06`, `P07`, обёртки `E2ePublisher`, `E2eSubscriber`, `E2eClient`,
  `E2eServer`, счётчики и `max_delta_counter`.
- `com::Error` — собственная модель ошибок без утечки transport-типов;
  `map_error` остаётся приватным в `src/com/backend/iceoryx2/`.
- `com::backend` (`transport_backend.hpp`) — единственный установленный seam:
  opaque handles и декларации операций node/service-name, pub-sub, event,
  WaitSet, request-response, field/blackboard и service-shape query.
- `com::ValidatedTelemetrySpoolConfig` — холодная конфигурация raw-frame spool,
  создаваемая через вложенный `Builder` или валидированный `from_json` из
  приватного `src/com/telemetry_spool_config_validation.hpp`;
  `TelemetrySpool::open` принимает только validated-конфиг, бывшие сырые DTO и
  перегрузка удалены (ADR 0120), а JSON-диалект зарегистрирован как
  `telemetry-spool-config` (ADR 0118).

**Особенности.** Модуль собирается только при `NEXIGEN_ENABLE_COM=ON`.
Публичный wire-type helper (`wire_type_name<T>()`) сохраняет `IOX2_TYPE_NAME`,
`void -> "()"` и `"__cxx__abi__" + typeid(T).name()` под единственным
reviewed `// NX_ALLOW_RTTI COM wire identity` маркером; COM-сборка включает
`-frtti` через `nexigen_options`, COM-free остаётся на `-fno-rtti` (ADR 0048
не меняется). Iceoryx2 подключается только приватно (link-only) для backend
`iceoryx2`; stub собирается без iceoryx2 и закрывает неподдерживаемые
транспортные вызовы структурированным `com::Error`. Установленный пакет с
backend `iceoryx2` самодостаточен: `FetchContent` использует
`EXCLUDE_FROM_ALL` (требуется CMake 3.28+), в `<libdir>/nexigen/private/`
устанавливаются только приватные архивы `libiceoryx2_cxx.a` и
`libiceoryx2_ffi_c.a` и лицензии/уведомления iceoryx2 под
`share/doc/nexigen/third-party/iceoryx2/`, а сгенерированный
`nexigenConfig.cmake` определяет `nexigen::_com_backend_iceoryx2` до
`nexigenTargets.cmake` без `find_dependency(iceoryx2-cxx)`; публичные
заголовки, `.so`, CMake-конфиги и модули iceoryx2 не устанавливаются (ADR 0140).
Stub-пакет не содержит ни приватной цели, ни архивов, ни зависимостей
iceoryx2.

**Зависимости.** `core`, `runtime`; приватно (link-only) через
`nexigen::_com_backend_iceoryx2` (`iceoryx2-cxx::static-lib-cxx` и
`libiceoryx2_ffi_c.a`) для backend `iceoryx2`.

**Capabilities (9):** `e2e`, `event-system`, `field`, `publish-subscribe`,
`request-response`, `service-management`, `spool-config-api`,
`transport-backend`, `waitset`.

### 4.3a `com/event-system` — событийные каналы

`EventChannel<T>` — прикладная фабрика `producer()`/`consumer()` поверх
`com::Publisher`/`Subscriber`, `EventNotifier`/`EventListener` и `WaitSet`.
Создание идёт только через `EventChannel<T>::create(node, name, config)`,
который валидирует `ChannelConfig` до открытия сервисов.

`EventHeader` (64 B) несёт transport sequence, каноническое время события и
его домен, producer epoch, host ingest time и опциональные FPGA-поля
(`hardware_sequence`, `hardware_timestamp_ns`, `hardware_event_code`).
`EventProducer<T>` назначает sequence только после успешной отправки,
возвращает `Notified`/`NotifyFailed` и умеет повторить wake без повторной
публикации. `EventConsumer<T>` отслеживает потери по transport sequence:
первый sample задаёт baseline, gap даёт точный `lost_count`, duplicate
отбрасывается, sequence reset и смена epoch классифицируются отдельно.
`EventConsumerSet<MaxConsumers>` мультиплексирует до 16 consumer'ов в одном
потоке, поддерживает timeout и `wake_up()` для штатной остановки.

```mermaid
flowchart LR
    P[producer / gateway] --> EP[EventProducer]
    EP --> PUB[Publisher + EventHeader]
    EP --> N[EventNotifier]
    PUB --> SM[(COM shared memory)]
    N --> K[event wake-up]
    SM --> SUB[Subscriber + EventHeader]
    K --> L[EventListener]
    SUB --> EC[EventConsumer]
    L --> CS[EventConsumerSet / WaitSet]
    EC --> CB[event callback]
    EC --> LC[loss callback]
```

Подробности: [com-event-system.md](com-event-system.md).

### 4.3b `synchro` — фазовая синхронизация (gate)

**Ответственность.** Прикладной слой над `com/event-system`: публикует
события по абсолютной фазовой сетке и превращает поток этих событий в
проверяемую временную опору для потребителей. Модуль решает ровно одну
задачу — «какая фаза сейчас и насколько мы от неё отклонились», не подменяя
собой транспорт и не добавляя собственный брокер.

**Ключевые типы.**

- `SyncPayload` — 32-байтовый trivially-copyable payload: номер цикла, индекс
  и общее число фаз, исходный дедлайн и период цикла. Передаётся zero-copy.
- `SyncSchedule` — арифметика сетки: `T(c, p) = T_start + c·Tc + ⌊p·Tc/N⌋`,
  `classify_overrun` для пропуска устаревших слотов и `resolve_start` для
  политик `NextCycle`/`AtTarget` (включая `Reject` и
  `RealignToNextCycle`).
- `SyncGenerator<Logger>` — declaration surface over opaque
  `detail::SyncGeneratorImpl`; both sides are COM-only, with the former inline
  state and template bodies in installed
  `synchro/detail/sync_generator_impl.hpp` (закрытие 86, ADR 0053/0065/0077).
- `SyncConsumer<Logger>` — declaration surface over opaque
  `detail::SyncConsumerImpl` implementing `com::IEventConsumer` with the
  endpoint, handler table, tracker, watchdog and latency counters in installed
  `synchro/detail/sync_consumer_impl.hpp` (закрытие 75, ADR 0053/0065/0077). Считает
  IPC- и end-to-end-задержки, классифицирует опоздания (`DropAndWarn` /
  `DeliverWithFlag`), ведёт watchdog (`initial_sync_timeout_ns`,
  `sync_loss_timeout_ns`) и вызывает обработчики фаз.
- `SyncRunner<Logger>` — declaration surface over opaque
  `detail::SyncRunnerImpl`: ровно один consumer и один
  `EventConsumerSet<16>` in installed `synchro/detail/sync_runner_impl.hpp`
  (закрытие 84, ADR 0053/0065/0077). `run_once()` возвращает `com::WaitOutcome`,
  `run()` крутится до `stop_token`, `wake_up()` будит ожидание при остановке.
  Несколько каналов обслуживаются несколькими runner'ами.
- `SyncError`/`SyncResult` — собственная модель ошибок с `SyncErrorKind`,
  транспортом `com::Error` и `core::ErrorCode`.

**Непрерывность.** Абсолютная позиция фазы — `cycle_number * phases_total +
phase_index`. `transport gap` объясняет часть скачка, остаток относится к
перегрузке генератора (`generator_skips`); смена epoch, изменение
`phases_total`, обратный ход цикла и неожиданный reset дают `resync` без
ложного пропуска. Это позволяет отличить потерю транспорта от пропуска
дедлайна, не смешивая два разных класса отказов.

```mermaid
sequenceDiagram
    participant G as SyncGenerator (worker)
    participant C as EventChannel (COM)
    participant R as SyncRunner (one thread)
    participant U as phase handlers

    G->>G: resolve_start(now, StartPolicy)
    loop each absolute phase
        G->>G: ppoll deadline + final spin
        G->>C: publish(SyncPayload{scheduled_time_ns}, header ptime)
        C-->>R: EventConsumerSet wait_for -> Events
        R->>R: SyncConsumer.handle_event
        R->>R: SyncTracker.observe -> skips / resync
        R->>R: latency + late policy + watchdog lock
        R->>U: on_any_phase -> on_cycle_start/on_phase
    end
    Note over R: Timeout -> check_sync_loss -> Unsynced + WARN
```

**Declaration surfaces.** Публичные заголовки generator/consumer/runner —
declaration surfaces (закрытия 86/75/84), а inline-состояние и тела шаблонов
лежат в трёх установочных COM-only definitions-support заголовках
`synchro/detail/{sync_generator_impl,sync_consumer_impl,sync_runner_impl}.hpp`
(реестр ADR 0051; ADR 0053, ADR 0065, ADR 0077). Потребитель включает нужный
support-заголовок; declaration-only TU компилируется и линкуется без него, а
пропуск даёт диагностируемую ошибку линковки. Non-template `register_metrics`
живёт в `src/synchro/endpoint_stats.cpp` (с `metrics/detail/meter_impl.hpp`),
оставляя сырые указатели инструментов и inline increment/observe на горячем
пути; generator создаёт `EventProducer`, consumer — `EventConsumer` напрямую,
сохраняя порядок регистрации метрик, маппинг ошибок и inline горячий путь.

**Особенности.** Модуль собирается только при `NEXIGEN_ENABLE_COM=ON`.
Каждый канал требует собственного `metrics::Meter`: имена инструментов
фиксированы, дубликат регистрации — ошибка создания. Все инструменты
`MultiThreaded`, горячий путь не выделяет память и не берёт блокировки.
Жёсткий предел v1 — 16 потребителей в одном наборе и минимальный период
фазы 1 мс; масштабирование идёт каналами и runner'ами.

**Зависимости.** `com`, `chrono`, `logging`, `metrics`, `core`.

**Capabilities (3):** `consumer`, `generator`, `protocol`.

### 4.3c `contracts` — общая лексика состояний и recovery

**Ответственность.** Rank-1 модуль, который владеет plain payload'ами и
enum'ами, отправляемыми между двумя и более из `exec`, `sm`, `phm`, `app` и
`tracing`. Благодаря ему эти модули зависят от общей лексики, а не друг от
друга.

**Ключевые типы.**

- Состояние: `AppState`, `StateResult`, `StateAck`, `StateCommand`,
  `InitialRootStateTransitionResultResponse`, а также чистый helper
  `application_state_service`.
- Recovery: `RecoveryReason/Action/Outcome`, `RecoveryRequest/Response/Ack`.
- Группы и триггеры: `GroupStatePayload`, `RecoveryNotification`,
  `TriggerRequest/Response`, `TransitionResult`, а также словарь `RootFG`
  (`k_root_state_*`, `is_root_function_group`).

**Границы.** Только `core` и его концепты (`core::concepts::Message`);
`nexigen_contracts` линкует только `nexigen_core` и не включает `com`. Типы с
поведением (`StateClient`, `SupervisedEntity`, `RecoveryAckTracker`,
`StateManager`, `RecoveryClient`) остаются в своих модулях, как и `suite_state`;
COM-зависимый `ApplicationStateReporter` живёт в COM-gated `sm`
(`<nexigen/sm/application_state_reporter.hpp>`, namespace `nexigen::sm`).

**Совместимость.** Старые пути (`exec/`, `phm/`, `sm/`) и
старые заголовки application-state контрактов удалены без shim, потому что релиз их не
выставлял (ADR 0021, ADR 0045); layout, JSON, `to_string` и `std::formatter`
заморожены `tests/contracts/payload_golden_test.cpp`.
Transport type identity iceoryx2 выводит из mangled C++ имени, поэтому
процессы одной сборки совместимы, а старые и новые бинарники — нет
(ADR `docs/adr/0015-module-layering.md`).

**Capabilities:** `contracts/shared-contracts`; гейт — `quality/module-layering`.

### 4.4 `logging` — асинхронные логи

**Ответственность.** Запись логов без блокировок на горячем пути:
производитель кладёт отложенный формат в свой shard, фоновый потребитель
форматирует и отдаёт запись в sink.

**Ключевые типы.**

- Концепт логгера и семейство: `ConsoleLogger`, `FileLogger`,
  `CompositeLogger`, `NullLogger`, `ComLogger`.
- `detail::LoggerCore` — общий shell асинхронных логгеров: `Producer` +
  `AsyncWorker`, запись/уровни, `flush`/`quiesce`, снимки потерь, диагностика
  writer'а и привязка meter'а; конкретные логгеры владеют только конфигом,
  валидацией и sink-спецификой. Хук `bind_meter()` есть у каждого логгера:
  у `NullLogger` это успешный no-op, у `CompositeLogger` он раздаётся всем
  членам (первая ошибка побеждает), поэтому композит годится на роль
  `Logger` инфраструктурной политики.
- `detail::AsyncWorker` сигнализирует необязательный `on_batch_end() noexcept`
  после непустого bounded-батча и после shutdown-дренажа: `FileSink` сбрасывает
  16-КиБ батч готовых JSON-строк одним `write`, а `ComSink` шлёт одно
  event-уведомление и одну дельту дропов на батч. Хук без `noexcept` не
  вызывается из `noexcept`-воркера и трактуется как отсутствующий.
- `LogRecord` — payload между производителем и потребителем с отложенным
  набором аргументов; `format_with_location` добавляет место вызова.
- `LoggerOptions` — настройки инициализации, проверяемые против
  compile-time ёмкостей логгера (пороги, `ThreadSpec`, anti-spam); после
  старта читаются только relaxed atomics.
- Многопроизводительный режим: до `MaxThreads` (по умолчанию 32) потоков,
  у каждого свой SPSC-shard, единственный потребитель — внутренний worker.
  Слот проходит `Active → Draining → Free`: выход потока помечает shard
  draining, worker освобождает слот только после опустошения ring, после чего
  его может занять новый поток.
- Anti-spam: квоты, окна throttle, `SpamProtectionConfig`,
  `ThrottleConfig`; статистика потерь — `DroppedStats`.
- Ротация: `RotationConfig`, `RotationSchedule`, размерные сегменты
  `app.jsonl → app.1.jsonl → …` и почасовые директории.
- Публичные конфиги логгеров объявлены в заголовках самих логгеров
  (`file_logger.hpp`, `console_logger.hpp`, `com_logger.hpp`) и
  компонуют общие вложенные политики: `LoggerPolicyConfig` (уровень,
  poll ceiling, `SpamProtectionConfig`) в `logger_options.hpp` и
  `FileLogPolicy` (ротация, размер, retention) в `rotation_config.hpp`.
  Размещение задаётся единственным каноническим `worker_thread`/`main_thread`
  (`runtime::ThreadSpec`); `background_cpus`/`bg_cpu_affinity` и fallback-
  хелперы удалены, legacy JSON-ключи читаются для совместимости. Реестр
  `quality/config-api.tsv` (`# config_api 3`) и `cmake/check_config_api.py`
  фиксируют поверхность validated-типов, неизменяемых policy/loader
  снимков и builder-методов (0 raw rows, ADR 0114/0120/0121), а неизменяемые
  `Validated*Config`/policy/loader значения с вложенными `Builder`,
  read-only accessor'ами, валидированным JSON, settings фабриками, приватным
  staging `src/*/settings_staging.hpp` и единым приватным
  `src/logging/logger_config_validation.hpp` реализуют parse-don't-validate;
  четыре JSON-диалекта конфигов логгеров зарегистрированы в
  `quality/json-schemas.tsv` (ADR 0112, ADR 0113, ADR 0114, ADR 0120,
  ADR 0121, правила 7.9 и 8.7).
- `LogFrame`/`ValidatedLogDaemonConfig` — фиксированный кадр и конфигурация
  центрального демона `nexigen-logd`. Заголовок `logging/log_daemon_config.hpp`
  объявляет JSON-пару через `nlohmann/json_fwd.hpp` (тела в
  `src/logging/log_daemon_config.cpp`, closure 12; ADR 0059).
- Форма лог-сервиса: `log_service_capacity.hpp` задаёт 4 подписчика,
  64 паблишера, 64 узла, глубину 16 384 и safe overflow, а
  `log_service_options()` отдаёт их как `com::PublishSubscribeOptions`.
  Первый участник фиксирует форму; демон, рекордер, вьюер и каждый
  `ComLogger` обязаны использовать один и тот же набор.
- `logging_settings` — загрузка единственного settings-JSON и `NEXIGEN_LOG_*`
  окружения с best-effort диагностикой.

**Зависимости.** `core`, `chrono`; `ComLogger` доступен только через
интерфейсную цель `nexigen_logging_com`.

**Capabilities (16):** `composite-logger`, `config-api`, `console-logger`,
`file-logger`, `format-api`, `com-logger`, `log-daemon`,
`logger-concept`, `logger-options`, `logger-quiescence`, `logging-settings`,
`log-level`, `log-record`, `multi-producer`, `null-logger`,
`spam-protection`.

### 4.5 `metrics` — метрики

**Ответственность.** Инструменты измерения, фоновый сбор и доставка
снимков в sinks без выделения памяти и блокировок на пути записи.

**Ключевые типы.**

- `Counter`, `Gauge`, `StateGauge`, `ObservableCounter` (absolute observations
  `uint64_t`/`double`, `MetricKind::ObservableCounter`).
- `ExplicitHistogram`, `ExponentialHistogram`, `DescriptiveStatistics`
  (включая `StatisticsSnapshot::last_value`), снимки `HistogramSnapshot`,
  `StatisticsSnapshot`.
- `contracts/metric_labels.hpp` — `nexigen::contracts::MetricLabels`
  (до 8 меток, ключи ≤ 15, значения ≤ 127 байт, canonical order, reserved keys
  `app`/`meter`/`metric`/`version`/`pid`/`unit`), встроенный в `MetricIdentity`.
- `MetricValidity`/`MetricGapReason` и поля `validity`/`gap_reason`/
  `gap_start_ns`/`gap_end_ns`/`lost_count` в `MetricRecord` перед union;
  `ComMetricSink` публикует gap/reset кадры явными `publish_frame`/
  `publish_batch`.
- `Meter` — фабрика инструментов и владелец идентичности метрики; публичный
  `metrics/meter.hpp` — декларационная поверхность (closure 11, бюджет ≤ 20),
  которая объявляет `MeterPasskey`, `Meter` и семь шаблонов `create_*` (включая
  label-aware `create_*` и `create_observable_counter`) поверх лёгких
  identity/policy/core-заголовков и forward-деклараций инструментов.
- `MetricProvider` — реестр, фабричный корень и фоновый harvester: один
  выровненный блок памяти на арены, таблицы слотов и буфер сбора; поток
  применяет `ThreadSpec` до первой партии. Публичный
  `metrics/metric_provider.hpp` — декларационная поверхность (closure 20,
  бюджет ≤ 30) над непрозрачным `detail::MetricProviderImpl`; все
  нешаблонные тела и деструктор скомпилированы в `src/metrics/provider.cpp`.
  Ёмкости из конфигурации применяются к своим kind-пулам через единую таблицу
  дескрипторов; публикация реестра и снимок защищены `registry_mutex_`, а
  доставка sink'у сериализуется отдельным `delivery_mutex_` вне реестрового
  лока, поэтому блокирующий sink не задерживает создание инструментов.
  Конкретные заголовки инструментов и тела шаблонов `Meter::create_*` живут в
  установочном definitions-support `metrics/detail/meter_impl.hpp` (COM-free,
  устанавливается в обоих режимах COM, не входит в публичный `FILE_SET
  HEADERS`); потребитель, создающий инструменты, включает этот support, а
  declaration-only потребители остаются на лёгких декларациях.
- Sinks: `ConsoleMetricSink`, `JsonFileMetricSink`, `ComMetricSink`,
  `NullMetricSink`, `CompositeMetricSink`; тип-стёртая привязка через
  указатели на функции, без виртуальности и RTTI.
- Parser-free contract (ADR 0059): `metrics/metric_record.hpp`,
  `metrics/instrument_helpers.hpp` и конкретные заголовки инструментов
  включают только `nlohmann/json_fwd.hpp`, а построение classification/payload
  JSON делегировано нешаблонным writers в `src/metrics/snapshot_format.cpp`
  (`write_classification_json`, шесть payload-хелперов). 17 публичных
  `metrics`-заголовков стали parser-free; closures `metric_record` 13,
  `metric_snapshot` 17, `instrument_helpers` 20.
- `MetricFrame` — фиксированный 5 664-байтовый кросс-процессный кадр с labels и
  gap/validity-метаданными; `ValidatedMetricDaemonConfig` и `metrics_settings` —
  конфигурация демона и загрузчик настроек. `ValidatedMetricProviderConfig`,
  `ValidatedMetricDaemonConfig` и `ValidatedComMetricSinkConfig`
  создаются через вложенные `Builder` и валидированный JSON из приватного
  `src/metrics/metric_config_validation.hpp` (сырые DTO удалены, ADR 0120),
  ёмкости провайдера сгруппированы в `MetricCapacityConfig capacity()`, а
  `metric-provider-config`/`metric-daemon-config`/
  `iceoryx2-metric-sink-config` зарегистрированы как JSON-схемы (ADR 0115).
- Cold-path запись JSONL-истории.

**Зависимости.** `core`, `contracts`, `chrono`; COM-sink — через
`nexigen_metrics_com`. Демон истории не имеет HTTP-фронта; публичная
поверхность и ранги модулей не меняются.

**Capabilities (17):** `config-api`, `counter-gauge`,
`descriptive-statistics`, `examples`, `explicit-histogram`,
`exponential-histogram`, `com-metric-sink`, `metric-concepts`,
`metric-labels`, `metric-provider`, `metrics-daemon`, `metric-sinks`,
`metrics-settings`, `observable-counter`, `policy-enums`, `snapshot-format`,
`state-gauge`.

### 4.6 `tracing` — трассировка

**Ответственность.** RAII-спаны, распространение контекста между потоками и
процессами, доставка записей в sinks и аварийные снимки trace-демона.

**Ключевые типы.**

- `TracerProvider<ShardCapacity = 1024, MaxThreads = 32>` — владеет всем
  объёмом памяти трассировки: per-thread SPSC-shards, отдельный `StampSource`
  на слот, счётчики потерь и пул tracer'ов; объект порядка 10 MiB, поэтому
  живёт в статической памяти или на куче. Публичный
  `tracing/tracer_provider.hpp` объявляет класс, inline горячие методы и
  formatter; out-of-line холодные члены определены в установочном COM-free
  definitions-support `tracing/detail/tracer_provider_impl.hpp`, а
  `src/tracing/provider.cpp` несёт явную инстанциацию `TracerProvider<1024, 32>`
  (ADR 0090).
- `Tracer`, `ScopedSpan` — старт/завершение спана; `SpanContext`, `TraceId`,
  `SpanId`, `TraceHeader` — распространение контекста.
- `SpanRecord`, `SpanFrame`, `SpanKind`, `SpanStatus`, `SamplingDecision`.
- Sinks: `ConsoleTraceSink`, `JsonFileTraceSink`, `ChromeTraceSink`
  (Perfetto-совместимый), `ComTraceSink`, `NullTraceSink`,
  `CompositeTraceSink`; `RotationPolicy` управляет ротацией файлов.
- `ValidatedTraceDaemonConfig` и `trace_daemon_session` — RAM-ring последних
  секунд и версионированный снимок по аварийному событию PHM.
  `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` и
  `ValidatedComTraceSinkConfig` создаются через вложенные `Builder` и
  валидированный JSON из приватного `src/tracing/tracing_config_validation.hpp`
  (сырые DTO удалены, ADR 0120), а `tracer-provider-config`/`trace-daemon-config`/
  `iceoryx2-trace-sink-config` зарегистрированы как JSON-схемы (ADR 0116).
- Parser-free contract (ADR 0059): `span_record.hpp` использует
  `nlohmann/json_fwd.hpp` + `core/enum_engine.hpp`, ADL-тела
  `SpanAttributeType` вынесены в `src/tracing/vocabulary_json.cpp`;
  `tracer.hpp`, `scoped_span.hpp` и `composite_trace_sink.hpp` оставляют
  inline `to_json`-шаблоны, но делегируют построение объектов compiled-writers
  из `src/tracing/record_format.cpp` (без `from_json` для live handles).
  Closures `span_record` 9, `tracer` 15, `scoped_span` 13,
  `composite_trace_sink` 15; 12 публичных `tracing`-заголовков parser-free.

**Зависимости.** `core`, `chrono`; COM-sink — через
`nexigen_tracing_com`.

**Capabilities (13):** `config-api`, `examples`, `com-trace-sink`,
`record-format`, `scoped-span`, `span-context`, `span-enums`,
`trace-daemon`, `trace-propagation`, `tracer-concepts`, `tracer-provider`,
`trace-sinks`, `tracing-settings`.

### 4.7 `diagnostics` — измерения интервалов

**Ответственность.** Дешёвое измерение длительности операций и бюджетов
реального времени.

**Ключевые типы.** `Stopwatch` — один cache line, trivially copyable, без
атомиков, блокировок и кучи; источник штампа — `Timestamp::now()` или
внедрённый `StampSource`. `ScopedStopwatch` — RAII-гард с `OutRefSink` для
записи результата. `StopwatchState`, `LapSnapshot` — состояние и снимки.

**Зависимости.** `core`, `chrono`.

**Capabilities (4):** `examples`, `scoped-stopwatch`, `stopwatch`,
`stopwatch-state`.

Модуль остаётся публичным листом: `Ca = 0` — ожидаемое состояние, потому что
его потребители лежат вне графа модулей (примеры, тесты и packaging-consumer).
Решение и критерий пересмотра — `docs/adr/0037-diagnostics-as-leaf-module.md`.

### 4.8 `app` — прикладной слой

**Ответственность.** Запуск приложения: разбор командной строки, слияние
настроек, телеметрическая раскладка и владение подсистемами телеметрии.

**Ключевые типы.**

- `parse_command_line` (`command_line`), `CommandLineOptions`,
  `CommandLineError`, `CommandLineDiagnostic` — холодный парсер аргументов
  (`-h/--help` короткозамыкает разбор).
- `app::Settings` (`app_settings`), `AppSettingsPaths` — слияние
  шести подсистем из файлов снимка (`logging.json`, `metrics.json`,
  `tracing.json`, `chrono.json`, `supervision.json`, `application.json`) в
  порядке `defaults -> snapshot -> narrow env -> CLI`; `load_app_settings`
  принимает `apply_environment = false` для сборки снимка без влияния
  окружения EM.
- `ValidatedAppSettings` / `ValidatedSupervisionSettings` — неизменяемые
  приватные значения, создаваемые фабриками `make_validated_app_settings` /
  `make_validated_supervision_settings` и строгими
  `load_validated_app_settings` / `load_validated_supervision_settings` поверх
  сохранённых best-effort загрузчиков; `Application`/`TelemetryCore`/
  `ApplicationSupervision` потребляют validated-значения, сырые перегрузки
  совместимы, а `suite_telemetry_profile` сохраняет документированное
  best-effort исключение (ADR 0119).
- `RunIdentity`, `telemetry_layout` (load/validate/resolve), `TelemetryPaths` —
  идентичность запуска из `NEXIGEN_*` окружения и пути трёх JSONL-потоков
  (metrics, traces, chrono).
- `TelemetryCore<Policy>` — heap-only сервис, создаваемый только через
  `make_telemetry_core<Policy>()`. Публичный `app/telemetry_core.hpp` —
  декларационная поверхность (бюджет замыкания ≤ 15) с непрозрачным
  `detail::TelemetryCoreImpl`, а определения и сигнальный watcher живут в
  установочном support-заголовке `app/detail/telemetry_core_impl.hpp`; для
  встроенных политик библиотека компилирует явные инстанциации
  `src/app/telemetry_core*.cpp`. Владеет логгером, метриками, трассировкой и
  chrono в безопасном порядке, монопольно владеет обработкой
  `SIGINT`/`SIGTERM`/`SIGHUP` через `signalfd`, выполняет `run(tick)`
  (time-base gate делегирован `begin_tick()`), фиксирует причину остановки и
  детерминированно освобождает ресурсы в обратном порядке. Второй
  инициализированный экземпляр получает `ErrorCode::Conflict`.
- `Application<Policy>` — фасад для минимальных приложений: `create` → instruments/ports
  → `run` → `shutdown`; поддерживает `External`/`Embedded` time base, один вход
  и опциональный выход, диагностику объявлений и `SIGPIPE`. При непустом
  `supervision.function_group` из снимка (с приоритетом над устаревшей
  `NEXIGEN_FUNCTION_GROUP`) он дополнительно открывает надзорные каналы PHM
  (checkpoint/health), EM (readiness) и SM (group state + trigger) и отдаёт их
  через `supervised()`, `report_checkpoint`, `report_health`, `report_ready`,
  `group_state` и `trigger`; когда оба источника пусты, приложение остаётся
  обычным рантаймом без надзорных хэндлов.

```mermaid
flowchart TD
    CLI["CLI / defaults"] --> CREATE["Application::create"]
    CREATE --> TB{"TimeBaseMode"}
    TB -->|External| EXT["attach published base"]
    TB -->|Embedded| EMB["publish local base"]
    EXT --> INIT["TelemetryCore::initialize"]
    EMB --> INIT
    INIT --> DECL["counter / gauge / subscribe / publish"]
    DECL --> SUP{"snapshot supervision.function_group<br/>or NEXIGEN_FUNCTION_GROUP set?"}
    SUP -->|yes| HANDLES["open PHM + EM + SM supervision handles"]
    SUP -->|no| GATE
    HANDLES --> GATE{"diagnostics empty?"}
    GATE -->|no| INVALID["InvalidArgument"]
    GATE -->|yes| RUN["Application::run / run(tick)"]
    RUN --> STOP{"stop reason"}
    STOP --> SHUT["Application::shutdown + supervision release + SIGPIPE restore"]
    SHUT --> CODE["exit_code: 0 / 75"]
```

**Порядок и остановка.** `TelemetryCore` получает `background_cpus` из
`app::Settings` (файл `application.json`), и каждый фоновый поток — writer
логгера, harvester метрик, worker трассировки и signal watcher — применяет
только affinity из этого пула (`SCHED_OTHER`, без policy/priority). Поток
`run`/tick не пинится. Инициализация: time base → логгер → метрики →
трассировка → watcher. Остановка: watcher → финальная запись в лог →
`tracer.quiesce()` → `metrics.quiesce()` → `logger.flush()` →
`logger.quiesce()` → `TimeBaseClock::detach()`. `shutdown()` не уничтожает
провайдеры и sink'и: память освобождает только деструктор
`TelemetryCore`, поэтому уже выданные хэндлы остаются memory-safe до конца
`main`. После shutdown запись метрик принимается и не собирается, спаны
отвечают `NotInitialized`, записи лога дропаются, а `meter()`/`tracer_for()`
закрыты. Ошибки quiesce трассировки и метрик логируются, пока логгер ещё
активен.

```mermaid
sequenceDiagram
    autonumber
    participant U as main
    participant I as TelemetryCore
    participant C as chrono (time base)
    participant L as logger
    participant M as metrics
    participant T as tracing

    U->>I: initialize(settings)
    I->>C: TimeBaseClock::attach
    I->>L: emplace + start (первым)
    I->>M: provider start
    I->>T: provider start
    U->>I: run(tick)
    U->>I: shutdown()
    I->>L: flush + финальная запись
    I->>T: quiesce (flush -> stop -> seal)
    I->>M: quiesce (stop -> collect -> flush -> seal)
    I->>L: flush + quiesce (последним)
    I->>C: detach
    U->>I: ~TelemetryCore
    I->>T: destroy (storage)
    I->>M: destroy (storage)
    I->>L: destroy (storage)
```

Опциональное владение надзорными хэндлами PHM/EM/SM объявлено как
`detail::ApplicationSupervision` в установочном COM-only support-заголовке
`app/detail/application_impl_state.hpp`; жизненный цикл приложения делегирует
ему создание, отчётность и упорядоченный shutdown.

Публичные policy-заголовки (`console_policy.hpp`, `file_policy.hpp`,
`null_policy.hpp`, `com_policy.hpp` и `policies.hpp`) — декларационные
поверхности: общие forward-декларации компонентов живут в
`telemetry_identity.hpp`, `policies.hpp` остаётся COM-free зонтиком,
вложенные алиасы, сигнатуры хуков, `to_string`, formatter и JSON-объявления
остаются на публичных путях, а тела хуков и шаблонный JSON — в
support-заголовках `app/detail/policies_impl.hpp` (COM-free) и
`app/detail/com_policy_impl.hpp` (COM-only). Установочный
`app/detail/application_impl_state.hpp` объявляет `ApplicationImpl<Policy>`
поверх непрозрачного `std::unique_ptr<detail::ApplicationImplState<Policy>>`
и несёт `ApplicationImplState<Policy>` и `ApplicationSupervision`;
core-определения custom-policy — в `application_impl_definitions.hpp`,
опциональные инструменты — в `application_instruments_definitions.hpp`,
события — в публичном `application_events.hpp`. Шесть установочных
`app/detail/` support-заголовков и остальные шесть support-заголовков
(`metrics/detail/meter_impl.hpp`, четыре synchro и
`tracing/detail/tracer_provider_impl.hpp`) с режимом установки
(`both`/`com_only`) объявлены один раз в `cmake/definitions-support.tsv`
(ADR 0051; ADR 0077, ADR 0090, ADR 0130: двенадцать строк — четыре `both`,
восемь `com_only`) и не входят в публичный `FILE_SET HEADERS`; CMake install, `check_layering.py`,
`install_surface_test.py` и packaging smoke читают этот реестр, а не
дублируют список. `both`-заголовки устанавливаются в обоих режимах COM,
`com_only` — только в COM.
ADR 0077, ADR 0082, ADR 0086, ADR 0090, ADR 0098, ADR 0112, ADR 0122, ADR 0130, ADR 0131 и ADR 0133 уменьшают публичный набор до 480 заголовков (всего 534, detail 54; `app` 25, `canopen` 32, `chrono` 44, `com` 64, `core` 28, `diagnostics` 4, `exec` 41, `hw` 13, `logging` 34, `metrics` 43, `phm` 27, `recorder` 24, `runtime` 7, `synchro` 18, `tracing` 28, `wire` 10; `contracts` 23, `sm` 15). `app/supervision_settings.hpp`
использует `nlohmann/json_fwd.hpp` с readers/`from_json` в
`src/app/supervision_settings.cpp`; `app_settings.hpp`, `supervision_channels.hpp`,
`supervision_settings.hpp` parser-free. `ApplicationSupervision` и
`ExecutionTimeMonitor` — declaration surfaces над скомпилированными pimpl в
`src/app/settings_bootstrap.cpp` и `src/exec/control/execution_time_monitor.cpp`;
`SignalWatcher` и загрузчик command-line настроек — в `src/app/telemetry_core.cpp`.
Фиксированное time-base/bootstrap-состояние вынесено в компилируемый
`detail::TelemetryCoreRuntime` (`src/app/telemetry_core.cpp`, ленивая холодная
аллокация на `initialize`); `ApplicationConsumerSet` и `EmbeddedTimeBaseGuard`
скрыты в `src/app/settings_bootstrap.cpp`. Измеренные closures:
`application_impl_definitions.hpp` 111, `application_impl_state.hpp` 59,
`telemetry_core_impl.hpp` 79, `application_instruments_definitions.hpp` 81
(ADR 0059, ADR 0062, ADR 0065, ADR 0077, ADR 0098). Шаблоны Policy, порядок
build/quiesce/signal, hot/query-пути allocation-free и фабрика аллокаций
сохранены.

**Диагностика.** Все подсистемы сообщают о переходах через общий
`core::DiagnosticBinding` (16 байт, borrowed, null = no-op). Событие несёт
`DiagnosticSource`, `DiagnosticKind` и `ErrorCode`; эмиссия — только холодный
путь и только на переход (`Started`, `Degraded`, `Recovered`, `Quiesced`).
Провайдеры не знают о логгере: приложение подставляет
`app::detail::DiagnosticForwarder<Logger>`. До появления логгера провал attach
time base пишется синхронным `app::detail::BootstrapDiagnostics` в stderr.

```mermaid
flowchart LR
    C[chrono client] -->|transitions| B[DiagnosticBinding]
    M[metrics provider] -->|transitions| B
    T[tracing provider] -->|transitions| B
    B --> F[DiagnosticForwarder]
    F --> L[policy logger]
    C -. attach failure .-> BS[BootstrapDiagnostics]
    BS --> E[stderr]
```

Runtime-пути не читают `CLOCK_REALTIME`: метрики резолвят UTC через
`TimeBaseClock` и несут `utc_resolved`, демон трейсов использует attached
time base, а startup-offset — только как fallback, отчитываясь один раз.

**Зависимости.** `core`, `chrono`, `logging`, `metrics`, `tracing`.

**Capabilities (5):** `application`, `command-line`, `settings`,
`telemetry-layout`, `validated-settings`.

### 4.9 `exec` — исполнение и супервизия

**Ответственность.** Управление жизненным циклом suite и приложений:
манифесты, запуск, readiness, остановка, рестарты, Function Groups и
артефакты запуска.

**Раскладка.** Заголовки и исходники сгруппированы по темам:
`exec/suite/` (манифест, control, статусы, отчёты), `exec/instance/`
(жизненный цикл, layout, настройки), `exec/process/` (дочерние процессы и
модель состояний), `exec/resource/` (бюджеты, capacity, метаданные),
`exec/control/` (ExecutionManager, Function Groups, ControlHost) и
`exec/state/` (state client, трекер, переходы). Внутри ранга 6 модуль разделён
на ациклические STATIC-подцели `nexigen_exec_manifest` (manifest/layout),
`nexigen_exec_state_control` (трекер) и `nexigen_exec_supervision`
(супервизия), которые связывает INTERFACE-зонтик `nexigen_exec`; все три
экспортируются и устанавливаются, ownership каждой шапки проверяет
`check_link_graph.py` (ADR 0046). `ExecutionStateTracker` определён вне
строки в `src/exec/state/execution_state_tracker.cpp`; `suite_manifest.cpp`
разделён на сериализацию/парсинг и validation-юнит, а `execution_manager.cpp`
— на оркестрацию и launch-юнит `fork`/`setsid`/`execvp`. Каждый модуль
определяет цель, источники, header file set, зависимости и PCH в
`src/<module>/CMakeLists.txt`; корневой файл только оркестрирует. Старые
плоские пути удалены вместе с shim'ами (ADR 0021). Parser-free и
declaration-surface требования (ADR 0059, ADR 0062, ADR 0065):
`exec/instance/detail/instance_stop.hpp` включает
`exec/resource/resource_metadata.hpp` напрямую (closure 7), сам `.cpp` держит
JSON/файловые include; публичные `exec/control/execution_manager_metrics.hpp` и
`execution_manager_metric_sink.hpp` parser-free.
`exec/control/detail/execution_time_monitor.hpp` — declaration surface над
скомпилированным `Impl` в `src/exec/control/execution_time_monitor.cpp`
(cold-path allocation только в `initialize`; `sample`/`record_tick_duration_us`
wait-free и allocation-free); `exec/suite/detail/suite_runtime_state.hpp`
использует forward-декларации `SuiteManifest`/`ControlHost`/`ChildProcess`;
`execution_manager_metrics.hpp` — declaration surface над `Impl` в
`src/exec/control/execution_manager_metrics.cpp` (регистрация, синхронный
`publish()`, wait-free запись гистограммы и `to_string` сохранены).
Измеренные closures: `execution_time_monitor.hpp` 19,
`suite_runtime_state.hpp` 22; принятые остаточные floor'ы (closure >50 закрыт
до 0 по ADR 0132: `application.hpp` 24, `application_events.hpp` 49,
`com_logger.hpp` 49; CAN bridge closures 36/36; 8 JSON carriers / 10
reachable public headers; closures `telemetry_core_impl` 75,
`application_impl_definitions` 103, `application_impl_state` 42,
`application_instruments_definitions` 72, synchro supports 86/75/83, exec
supports 19/22) перечислены в
[`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors).

**Ключевые типы.**

- `ExecutionManager` — stateless-контроль одного instance через его
  директорию: `start` создаёт layout, генерирует настройки, делает
  `fork`/`setsid`/`execvp` и пишет `resource.json`; `stop`/`status`
  работают только с диском.
- `SuiteManifest`, `AppSpec`, `FunctionGroupConfig` — suite-манифест,
  приложения, Function Groups и `initial_state`.
- `start_suite`/`stop_suite` (`suite_control`), `ChildProcess`,
  `ExecutionStateTracker` — detached-супервизор, состояние каждого ребёнка и
  подтверждение готовности.
- Модель процессов: `ProcessType` (`daemon`/`oneshot`), `ProcessState`,
  `AppState`, `SuiteState`, `SuiteStatus`, `UnrecoverableState`; readiness
  приложений отчитывает `sm::ApplicationStateReporter`.
- Раскладка и артефакты: `suite_paths`, `instance_layout`,
  `instance_settings`, `instance_file_io`, `SuiteMetadata`,
  `SuiteAppMetadata`, `SuiteExit`, `ResourceMetadata`, `ExitMetadata`,
  `run`-лог.
- `ManifestAccessor` — определение JSON/ARXML и единый путь
  `from_json` + `validate_suite_manifest`; `MachineManifest` —
  кросс-проверка ссылок на процессы машины (`nexigen-exec --machine`).
- `ControlHost` — COM-свободная граница супервизора; конкретная
  COM-реализация живёт в `nexigen_exec_control`.
- `StateClient` — приёмная сторона `SetState`; `FunctionGroupRegistry`,
  `StateCommand`/`StateAck`/`StateResult`, `state_dependent_startup_config`,
  `request_id` и access control по `function_group_port_mapping`.
- Platform controls: `ResourceGroupConfig` (RLIMIT_AS, cgroup v2
  CPU/memory, CPU set, working folder), `cgroup_budget` (run-scoped accounting
  hierarchy `<cgroup_root>/nexigen/<run_id>/<suite_id>/...`, declared limits
  only, fatal budget vs degraded accounting, scoped cleanup),
  `cgroup_accounting` (CPU/memory/I/O/PSI readers, CFS-vs-RT classification),
  `sha256_file`/`executable_digest`, `SettingsDigest`,
  `TrustedPlatformConfig`, `uid`/`gid` и сброс `CAP_SYS_NICE`.
- Наблюдаемые снимки: `SuiteStatusSnapshot`/`SuiteStatusApp` на
  `Nexigen/<run_id>/EM/Status` (переходы + 1 Гц heartbeat, TTL 3 с) и
  `ApplicationLifecycleReporter`/`ApplicationLifecycleEvent` на
  `Nexigen/<run_id>/EM/State/<app>` (ранние фазы до `TelemetryCore::initialize`,
  без отдельного heartbeat приложения).
- Execution-time supervision: `ExecutionTimeMonitor` читает `cpu.stat` на
  tick'е супервизора, пишет `exec.cpu.throttled_usec.<group>` в meter EM и
  логирует вход в throttling (`execution_time_budget_violation`).
- Карта метрик `exec`: единственный владелец латентности тика —
  `nexigen_exec_supervision`; `exec.supervisor.tick_jitter_us` (unit `us`,
  `ExplicitBucketHistogram`, `MultiThreaded`/`Readable`/`Cumulative`, p99.9 на
  meter `exec`/`1.0.0`) регистрируется до открытия control-transport, пишется
  wait-free без аллокаций/форматирования/локов на каждом `supervisor_tick` и не
  дублируется счётчиками в `com` или `logging`.
- `ExecutionManagerMetricSink` — COM-свободная фабричная граница метрик;
  `nexigen_exec_control` устанавливает COM-сенк в поставляемых
  исполняемых файлах.
- `DeterministicClient` — фиксированный такт, seeded splitmix64 и работа
  без выделений для одного execution-потока.
- `root_function_group`/`root_state_query` — словарь имён и состояний RootFG
  и payload результата начального перехода.

**Снимок настроек приложения.** `resolve_suite_launch`
(`src/exec/suite/suite_launch_plan.cpp`) разрешает источник настроек (suite
`settings_path`, заменённый при наличии `AppSpec::settings_path`), эффективный
`log_level`, `function_group`, `background_cpus`, путь снимка
`<instance_dir>/settings` и `time_base_segment` (когда `time_base.process`
задан) в `StartOptions`. `write_suite_settings`
(`src/exec/control/execution_manager.cpp`) загружает пять исходных файлов
(`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
`supervision.json`) через `load_app_settings(..., apply_environment = false)` —
окружение процесса EM в снимок не попадает — затем накладывает только
EM-поля: путь attempt-артефактов для `log_root_directory` и sink'ов,
`initial_log_level`, `chrono.segment_name` из `time_base.segment` (с
сохранением `required_domains`/timeout'ов), `supervision.function_group` из
`AppSpec` (с сохранением override-каналов) и `background_cpus` в
`application.json`. Все шесть файлов пишутся в `instance/settings/`, а
`ExecutionManager::build_argv` добавляет `--settings
<instance_dir>/settings` после аргументов манифеста и `--app-name`/`--app-id`.
Дочернее приложение загружает снимок через `app::load_or_default_settings`:
`defaults -> snapshot -> narrow env -> CLI`; без `--settings` применяются
дефолты и те же узкие env-переопределения. `NEXIGEN_LOG_LEVEL` EM не
экспортирует; явный `startup_configs[].env` остаётся override'ом ребёнка.

```mermaid
flowchart LR
    SM["SuiteManifest<br/>settings_path · log_level · time_base"] --> PLAN["resolve_suite_launch<br/>StartOptions"]
    AS["AppSpec<br/>settings_path · function_group · background_cpu_affinity"] --> PLAN
    PLAN --> WSS["write_suite_settings<br/>load_app_settings(..., false)"]
    WSS --> SIX["instance/settings/<br/>logging · metrics · tracing<br/>chrono · supervision · application"]
    SIX --> ARGV["build_argv<br/>... --app-name --app-id --settings <dir>"]
    ARGV --> APP["Application::create<br/>load_or_default_settings"]
    APP --> ORDER["defaults → snapshot → narrow env → CLI"]
    APP --> SUP{"supervision.function_group<br/>non-empty or NEXIGEN_FUNCTION_GROUP?"}
```

**Фоновый пул ядер.** Единый пул задаётся в манифесте
(`background_cpu_affinity`), приложение может его переопределить
(`AppSpec::background_cpu_affinity`). Execution Manager разрешает пул на
приложение, проверяет `pool ⊆ cpus` (или `ResourceGroupConfig::cpus`) и пишет
результат в `settings/application.json` как `background_cpus`. Приложение
применяет набор к фоновым потокам через `runtime::WorkerThread`; логгер
получает пул как CPU-only `worker_thread` `ThreadSpec`, а его конфиг компонует
`LoggerPolicyConfig`/`FileLogPolicy` в заголовке логгера. Поля
`background_cpus`/`bg_cpu_affinity` в конфигах логгеров удалены; legacy
JSON-ключи читаются для совместимости (ADR 0112).

```mermaid
flowchart LR
    MAN["SuiteManifest<br/>background_cpu_affinity"] --> RES["resolve per app<br/>app override wins"]
    RES --> VAL{"pool ⊆ app cpus<br/>(or group cpus)?"}
    VAL -->|no| REJ["InvalidArgument<br/>nothing starts"]
    VAL -->|yes| APPJ["instance settings/application.json<br/>background_cpus"]
    APPJ --> CORE["TelemetryCore::initialize"]
    CORE --> LW["logger writer"]
    CORE --> MH["metrics harvester"]
    CORE --> TW["tracing worker"]
    CORE --> SW["signal watcher"]
    LW --> SPEC["WorkerThread spec:<br/>cpus only · SCHED_OTHER"]
    MH --> SPEC
    TW --> SPEC
    SW --> SPEC
    SPEC --> BUD["same cgroup<br/>cpu_quota_us caps total CPU"]
```

**Execution-time supervision.** Каждый тик detached-супервизора
(`supervisor_tick`, `suite_poll_interval_ms`) читает `cpu.stat` только у групп
с ненулевым `cpu_quota_us`. Разница монотонных счётчиков
`nr_throttled`/`throttled_usec` попадает в метрику EM
`exec.cpu.throttled_usec.<group>`, а переход «не throttled → throttled»
пишет ровно одну запись в `execution_manager.jsonl`; пока группа остаётся
throttled, счётчик растёт без новых записей, а тик без прироста снова
взводит edge. Baseline снимается при инициализации до запуска приложений,
поэтому throttling на старте не теряется. В COM-сборке sink создаётся
незапущенным: `initialize()` сначала регистрирует все счётчики, затем вызывает
`start()`, и только после этого `publish()` на том же тике отправляет батч в
COM-сервис `Nexigen/<run_id>/Metrics`, который читает `nexigen-metricsd`;
без COM остаётся in-process счётчик и edge-лог.

```mermaid
flowchart LR
    TICK["supervisor_tick<br/>suite_poll_interval_ms"] --> BUDGET{"group<br/>cpu_quota_us > 0?"}
    BUDGET -->|no| SKIP["skip<br/>cpu.stat never read"]
    BUDGET -->|yes| STAT["read cgroup/cpu.stat<br/>nr_throttled · throttled_usec"]
    STAT --> DIFF{"counters<br/>advanced?"}
    DIFF -->|no| REARM["re-arm the edge<br/>recovered"]
    DIFF -->|yes| METER["EM meter (multi-threaded)<br/>exec.cpu.throttled_usec.group<br/>+= Δ throttled_usec"]
    TICK --> JITTER["EM meter exec/1.0.0<br/>exec.supervisor.tick_jitter_us<br/>ExplicitBucketHistogram · us · p99.9"]
    JITTER --> SINK["publish COM batch<br/>Nexigen/&lt;run_id&gt;/Metrics"]
    METER --> SINK
    METER --> EDGE{"entered<br/>throttling?"}
    EDGE -->|yes| LOG["execution_manager.jsonl<br/>event=execution_time_budget_violation"]
    EDGE -->|no| SILENT["counter grows<br/>no new log"]
```

Единственный владелец `exec.supervisor.tick_jitter_us` — `exec`
(`nexigen_exec_supervision`); `com` и `logging` не создают дублирующего
счётчика, а benchmark-harness не регистрирует инструмент.

**Границы.** `nexigen_exec` — INTERFACE-зонтик без собственных шапок; его
подцели `nexigen_exec_manifest`, `nexigen_exec_state_control` и
`nexigen_exec_supervision` не содержат COM-символов и собираются при
выключенном gate. `state_client.cpp`, `control_host_com.cpp`,
`execution_manager_metric_sink_com.cpp` и `recovery_handler.cpp` вынесены в
отдельные цели, подключаемые только к инструментам при
`NEXIGEN_ENABLE_COM=ON`.

**Зависимости.** `core`, `runtime`, `chrono`, `app`, `contracts`, `logging`,
`metrics`; COM-части — `com`, `metrics_com`.

**Capabilities (20):** `application-state`, `app-suite`,
`deterministic-execution`, `execution-time-supervision`, `function-group-state`,
`instance-lifecycle`, `logging`, `machine-manifest`, `manifest-accessor`,
`process-lifecycle-events`, `process-supervision`, `process-types`,
`resource-groups`, `root-function-group`, `state-client`,
`state-client-access-control`, `state-request-ids`, `subareas`,
`trusted-executable`, `update-state`.

### 4.11 `phm` — здоровье и восстановление (gate)

**Ответственность.** Замкнутый контур «обнаружение → реакция»: супервизия
процессов, проверка identity, запись отказов, watchdog и восстановление
через EM.

**Ключевые типы.**

- `PhmManifest` — декларативное описание наблюдаемых сущностей.
- `Supervisor` — по одной headless-машине на процесс: `Alive` (счётчики за
  окно и допуски), `Logical` (граф разрешённых переходов и fork/join),
  `Deadline` (пары source→target), толерантность `Ok → Failed → Expired`.
  Все горячие пути O(1) по размеру манифеста, без выделений и блокировок.
- `CheckpointEmitter`, `HealthChannel`, `SupervisedEntity` — клиентская
  сторона: checkpoints, отчёты о здоровье, чтение состояния Function Group,
  периодическая публикация claim.
- `ClaimPublisher`, `ClaimRegistry`, `ClaimVerdict`,
  `SecurityEvent` — проверка `{name, pid, uid}` через `/proc` и события
  безопасности при чужом или неизвестном claim.
- `RecoveryClient`, `RecoveryRequest`, `RecoveryResponse`, `RecoveryAction` —
  `RestartProcess` (через EM, без расхода retry-бюджета) и локальный
  `TriggerWatchdogReset`.
- `FaultStorage`, `FaultKind`, `verify_fault_log`/`FaultLogReport` —
  неблокирующая запись отказов с монотонным номером и CRC-32C; проверка
  целостности журнала.
- `Watchdog`, `WatchdogDevice`, `PosixWatchdogDevice`, `WatchdogState`,
  `WatchdogConfig` — `/dev/watchdog`, период кормления не более половины
  таймаута, отключён по умолчанию, magic close при остановке.
- `LogicalFork`, `EmLifecycleState`, `SupervisionStatus` — логические
  fork/join-регионы и приостановка супервизии на время штатной остановки.

**Зависимости.** `com`; словари `sm` — только на уровне заголовков.

**Capabilities (7):** `health-channel`, `identity`, `manifest`, `recovery`,
`supervised-entity`, `supervision`, `watchdog`.

### 4.12 `sm` — управление состояниями (gate)

**Ответственность.** Центральный арбитр Function Groups: проверка переходов,
приоритеты запросов, публикация состояний, аудит, RootFG, лёгкие
декларативные машины и координация обновлений UCM.

**Ключевые типы.**

- `SmManifest`, `StateManager` — по одной headless-машине на группу,
  проверка перехода по графу и арбитраж по приоритету текущего держателя;
  startup/shutdown — явные шаги, а не рёбра графа. Прикладная группа не
  покидает off-like состояние, пока `RootFG` не достиг `Run`.
- `GroupStatePayload`, `StatePublication` — публикация состояния как
  `Field`; `TriggerRequest`/`TriggerResponse` — входящие запросы;
  `TransitionPreparation` — handshake подготовки.
- `TransitionResult`, `TransitionRecord`, `TransitionAudit` — результат,
  запись и неблокирующий журнал аудита; `SmMetrics` — метрики арбитража.
- `LightweightStateMachine`, `LsmRuntime` — декларативные таблицы
  переходов, действий и recovery для группы.
- `RootFG` (enum), `RootLifecycleClient` — словарь `Off`/`Startup`/`Verify`/
  `Run`/`Shutdown`/`Restart` и клиент начального перехода EM.
- `UpdateRequest`/`UpdateResponse`, `UpdateCoordinator` — `Start`/`Complete`/
  `Cancel` обновления: блокировка группы, состояние `Update`, отказ
  `RejectedByUpdate`, единственный активный update.
- `RecoveryHandler`, `RecoveryNotification` — обработка восстановления от
  PHM.
- `ApplicationStateReporter` (`<nexigen/sm/application_state_reporter.hpp>`) —
  COM-gated отчёт готовности приложения в EM типизированным
  `ApplicationLifecycleEvent` через pub/sub-канал
  `Nexigen/<run_id>/EM/State/<app>` (в suite-режиме; без run scope допустим
  standalone-имя); EM дренирует `Subscriber` на readiness-poll; чистый helper
  имени канала остаётся в `contracts/app_state.hpp`.

**Зависимости.** `com`, `contracts`, `runtime`, `core`.

**Capabilities (9):** `ipc`, `lifecycle`, `lightweight-state-machine`,
`lsm-runtime`, `manifest`, `recovery-handler`, `state-machine`,
`telemetry`, `ucm-coordination`.

### 4.13 `recorder` — сырые сессии и конвертер

`nexigen_recorder` — self-contained хранилище сессий: `session.json` плюс
триплеты `.nxrec` (append-only записи), `.nxidx` (разреженный индекс) и
`.nxvid` (кадры с выравниванием 4 KiB). Модуль не зависит от COM, media,
MCAP или FFmpeg; всё, что нужно для чтения, лежит внутри сессии.

- **Горячий путь.** Один writer владеет порядком и индексом; все буферы
  выделены в `create()`, `append()` не аллоцирует и не блокируется.
  Производители передают записи через SPSC `RecordShard`, переполнение
  превращается в `GapMarker` (`IoBackpressure`).
- **Формат.** Каждая запись покрыта CRC-32C; метаданные — `RecordHeader`
  (48 B), `VideoFrameRef` (120 B), `VideoStreamConfig` (1120 B),
  `SegmentFooter` (64 B). Видео хранится как непрозрачные байты с
  необязательным per-frame CRC; запись не декодирует и не перекодирует
  битстрим. `VideoFrameRef` и `VideoStreamConfig` несут `stream_name`.
  Текущий формат — `kFormatVersion = 4`: манфесты ниже 4 отвергаются с
  `UnsupportedFormat`, legacy metric/video fallback отсутствует; встроенный
  дескриптор `nexigen.metrics.MetricFrame` имеет версию 2 и описывает
  labels/gap/`last_value` 5 664-байтового кадра. Spool использует
  `kTelemetrySpoolVersion = 2` и payload 8 192 байта; старый spool стартует
  как свежее кольцо.
- **Ротация и восстановление.** Сегмент закрывается по байтам (`.nxrec` +
  `.nxvid`), длительности или числу записей; `circular` удаляет только
  закрытые триплеты, `stop` финализирует и останавливает приём,
  `min_free_bytes` не даёт открыть новый сегмент. Повреждённый хвост
  читается как префикс, отсутствующий `.nxidx` перестраивается.
- **Чтение и конвертация.** `SessionReader` строит инвентарь датасетов,
  фильтрует по каналу и event-time, проверяет CRC и читает видео по
  `VideoFrameRef`. `nexigen-export` — on-demand CLI: `inspect`, `list`,
  `info`, `extract`, `verify`; выходы JSONL, Perfetto, MCAP (опционально)
  и elementary video. MP4/MKV отложены до `nexigen_media`.
- **Именованные видео-потоки через `com`.** Каждый источник публикует
  именованный поток на своём сервисе
  `Nexigen/<run_id>/Video/<stream_name>`; `stream_name` — `safe_id`
  (`[A-Za-z0-9._-]`, непустой, без `..`, ограничен). `nexigen-recd` либо
  подписывается на явные топики (`--video-service`, `--video-raw-service`,
  `--video-max-bytes`), либо в run-scoped режиме (`--video`) открывает
  каждый `Video/<name>` по schema-анонсу. Sample = 48-байтный
  `VideoFrameHeader` (`capture_mono_ns`, `source_sequence`, `config_epoch`,
  codec/bitstream, W×H) + байты битстрима. Drain выводит
  `VideoStreamConfig` при смене `config_epoch` и пишет кадр в `.nxvid`
  через `SessionWriter::append_video`; источник аннонсирует схему
  `nexigen.recorder.VideoFrame` и конфигурацию
  `nexigen.recorder.VideoStreamConfig` (stream name, codec, bitstream,
  размеры, timebase, extradata) на schema-канале для каждого
  `config_epoch`. `nexigen-videoview` подписывается на выбранный
  `Video/<name>`, декодирует raw-кодеки на capture-потоке и отдаёт кадры в
  render-поток через latest-frame hand-off. Библиотека `nexigen_recorder`
  при этом остаётся COM-free; зависимость от `com` есть только у демона и
  viewer backend.

**Зависимости.** `core`, `chrono`; `nexigen-recd` дополнительно `com`;
MCAP — только в `nexigen-export`.

**Capabilities (3):** `recorder/raw-storage`, `recorder/video-storage`,
`recorder/export`.

Подробности формата и CLI: [recorder.md](recorder.md), раздел 10.

## 5. Взаимодействие компонентов

### 5.1 Карта процессов и каналов

```mermaid
flowchart TB
    subgraph PROC["Процессы приложений"]
        APP["Application<br/>Application::run(tick) + app::TelemetryCore"]
        ENT["phm::SupervisedEntity<br/>checkpoints · claims · health"]
        APP --- ENT
    end

    subgraph PLANE["Плоскость управления"]
        EM["nexigen-exec / nexigen-em<br/>detached suite supervisor + ControlHost"]
        SM["nexigen-sm<br/>StateManager"]
        PHM["nexigen-phmd<br/>Supervisor + Watchdog"]
        WD["/dev/watchdog"]
    end

    subgraph OBS["Плоскость наблюдаемости"]
        SINKS["sinks: console · JSONL · COM"]
        BUS(("COM"))
        LOGD["nexigen-logd"]
        MD["nexigen-metricsd"]
        TD["nexigen-traced"]
        DISK[("run directory<br/>JSONL · suite.json · fault log")]
        OBSERVE["nexigen-observe"]
        UI["HTTP/JSON/SSE · Web UI"]
    end

    EM -->|"fork/exec · setsid<br/>SIGTERM → SIGKILL"| APP
    SM -->|"SetState<br/>Nexigen/&lt;run_id&gt;/EM/StateCommand"| EM
    EM -->|"StateAck · readiness<br/>Nexigen/&lt;run_id&gt;/EM/State/&lt;app&gt;"| SM
    SM -->|"SmStatusSnapshot Field · 1 Hz · TTL 3 s<br/>Nexigen/&lt;run_id&gt;/SM/Status"| APP
    APP -->|"phases Created…Terminated<br/>Nexigen/&lt;run_id&gt;/EM/State/&lt;app&gt;"| EM
    EM -->|"SuiteStatusSnapshot Field · 1 Hz · TTL 3 s<br/>Nexigen/&lt;run_id&gt;/EM/Status"| OBSERVE
    APP -->|"checkpoints · resolved health · claims<br/>Nexigen/&lt;run_id&gt;/PHM/*"| PHM
    PHM -->|"PhmStatusSnapshot Field · 1 Hz · TTL 3 s<br/>Nexigen/&lt;run_id&gt;/PHM/Status"| OBSERVE
    PHM -->|"RestartProcess<br/>Nexigen/&lt;run_id&gt;/PHM/Recovery"| EM
    PHM -->|"SafeState<br/>Nexigen/&lt;run_id&gt;/SM/Recovery"| SM
    PHM --- WD

    APP --> SINKS
    SINKS -->|"JSONL"| DISK
    SINKS -->|"fixed frames<br/>Nexigen/&lt;run_id&gt;/{Log,Metrics,Tracing,Events}"| BUS
    BUS --> LOGD
    BUS --> MD
    BUS --> TD
    LOGD --> DISK
    MD --> DISK
    TD -.->|"dump on PHM event"| DISK
    EM -->|"suite metadata<br/>execution_manager.jsonl"| DISK
    EM -->|"exec.cpu.throttled_usec<br/>exec.supervisor.tick_jitter_us"| BUS
    DISK --> OBSERVE
    OBSERVE --> UI
```

Ключевые потоки:

- **EM → приложение.** `nexigen-exec`/`nexigen-em` поднимают detached
  супервизор, который запускает каждое приложение в новой сессии и группе
  процессов и применяет остановку по таймауту (`SIGTERM` → `SIGKILL`).
- **SM → EM → приложение.** `nexigen-sm` отправляет `SetState` в
  `StateClient`; EM разрешает состояние в набор процессов через
  `FunctionGroupRegistry` и выполняет stop/restart/start через
  `ChildProcess`. Состояние групп публикуется одним `SmStatusSnapshot` на
  `Nexigen/<run_id>/SM/Status` (переходы + 1 Гц heartbeat, TTL 3 с);
  приложения и PHM читают его кешированным `FieldListener` без polling.
- **Приложение → EM.** Ранний `ApplicationLifecycleReporter` публикует
  `ApplicationLifecycleEvent` (`Created`/`Initializing` до
  `TelemetryCore::initialize`, затем `Initialized`/`Running`/
  `Terminating`/`Terminated`/`Failed`) в `Nexigen/<run_id>/EM/State/<app>`;
  EM обновляет строки `SuiteStatusSnapshot` на `Nexigen/<run_id>/EM/Status`
  (переходы + 1 Гц, TTL 3 с), пишет `event=app_phase` и остаётся владельцем
  lifecycle/restart-решений. Readiness каждого процесса и результаты
  переходов EM собирает через те же state-каналы; SM получает итог перехода.
- **Приложение → PHM.** Checkpoints, отчёты о здоровье и identity claims
  публикуются в `Nexigen/<run_id>/PHM/*`; PHM принимает checkpoints только
  после проверки claim, открывает health listener на
  `health_service`/`<service>/health` в существующем WaitSet, публикует
  `PhmStatusSnapshot` на `Nexigen/<run_id>/PHM/Status` (переходы + 1 Гц,
  TTL 3 с) и не меняет политику супервизии от `Error`/`Critical`.
- **Accounting cgroups.** Супервизор создаёт
  `<cgroup_root>/nexigen/<run_id>/<suite_id>/` с листом на каждое приложение
  (`groups/<group>/apps/<app>/<instance>` или `apps/<app>/<instance>`);
  объявленные лимиты resource group пишутся только в `groups/<group>` и их
  ошибка фатальна, остальные ошибки accounting деградируют наблюдаемость;
  cleanup после остановки удаляет только дерево своего run/suite.
- **Live recorder tail.** `recorder::SessionTail` читает `.nxrec` инкрементально
  ограниченными порциями (partial tail, rotation, CRC/gap, embedded schema),
  не меняя формат и оставляя `SessionReader`/`nexigen-export` офлайн-путём.
- **PHM → EM/SM.** При `Expired` PHM выполняет настроенное правило
  восстановления: `RestartProcess` через `Nexigen/<run_id>/PHM/Recovery` или
  SafeState-команду в SM; watchdog останавливает кормление, если есть
  просроченные сущности.
- **Телеметрия → диск → observe.** Sinks пишут JSONL в run-директорию или
  отправляют кадры в COM; демоны агрегируют их; `nexigen-observe` читает
  run-scoped каналы и артефакты и отдаёт HTTP/JSON/SSE-клиентам.

### 5.1b Пространство имён run-scoped каналов

Suite-компоненты получают один валидированный `com::RunScope` из
`SuiteManifest.run_id` (или `NEXIGEN_RUN_ID`) и выводят каждый канал через
`Nexigen/<run_id>/...`. `RunScope::create` принимает только безопасный
идентификатор (`[A-Za-z0-9._-]`, без `..`, в пределах бюджета 250 байт на
базовое имя сервиса с запасом на companion `Event`-суффикс); явные
переопределения вне активного scope отклоняются с `InvalidArgument` до
открытия транспорта.

| Область | Имена suite-каналов |
|---|---|
| Телеметрия | `Nexigen/<run_id>/Log`, `/Metrics`, `/Tracing`, `/Events`, `/Schema`, `/Video/<stream>` (+ companion `*Event`) |
| Recorder | `Nexigen/<run_id>/RecorderStatus`, `Nexigen/<run_id>/RecorderStatusEvent` |
| EM | `Nexigen/<run_id>/EM/Status`, `/EM/Health`, `/EM/State/<app>`, `/EM/StateCommand`, `/EM/StateCommandEmergency`, `/EM/InitialRootStateTransitionResult` |
| SM | `Nexigen/<run_id>/SM/Status`, `/SM/Health`, `/SM/TriggerIn`, `/SM/Preparation`, `/SM/Recovery`(+`Event`), `/SM/RecoveryAck`(+`Event`), `Nexigen/<run_id>/UCM/UpdateRequest` |
| PHM | `Nexigen/<run_id>/PHM/Status`, `/PHM/<app_id>`, `/PHM/<app_id>/health`, `/PHM/Claim`(+`Event`), `/PHM/ExecutionState`(+`Event`), `/PHM/Recovery` |

Standalone-исключение: процесс без suite run scope (нет manifest `run_id` и
переменная `NEXIGEN_RUN_ID` отсутствует) может сохранять явные или
исторические unscoped имена (`Nexigen/Log/nexigen`, `Nexigen/EM/State/<app>`
и т. п.). Присутствующая, но пустая или некорректная `NEXIGEN_RUN_ID`
всегда является ошибкой запуска (`InvalidArgument`), а не поводом
переключиться в standalone-режим; legacy fallback в suite-режиме отсутствует.

### 5.1a CAN data path

```mermaid
flowchart LR
    VBUS["nexigen-canvbus"]
    RX["nexigen-canrx<br/>driver -> COM"]
    TX["nexigen-cantx<br/>COM -> driver"]
    VBUS -->|"vbus/rx<br/>CanMessageBatch"| RX
    RX -->|"nexigen/hw/can/<ch>/rx<br/>CanMessageBatch"| BUS(("COM"))
    BUS -->|"nexigen/hw/can/<ch>/tx<br/>CanMessageBatch"| TX
    TX -->|"enqueue_batch<br/>one slot per packet"| RING["CanTransmitter packet ring<br/>16 x 11 216 B"]
    RING -->|"submit_batch<br/>one driver call per packet"| VBUS
    BUS --> MON["nexigen-canmon"]
    BUS --> APPS["CanClient / user apps"]
    RX -->|"status"| BUS
```

Публичные `rx` и `tx` используют тот же bounded `CanMessageBatch` (до 100
сообщений, 11 216 B), что и `vbus/*`. `canrx` публикует пакеты. `cantx`
кладёт пакет целиком в bounded SPSC-кольцо канала (16 слотов) и отдаёт
драйверу одним `submit_batch`, без per-message pop/copy/re-batching.
`CanClient`/`CanPublisher` сохраняют per-message C++ API (`CanClient` — в
`tools/can-support`). `canmon` и
`canview` получают пакеты через `CanClient`/capture и разворачивают их в
отдельные записи. Timestamp, sequence, kind и payload каждого кадра
сохраняются; `first_sequence` позволяет отличить потерю пакета от потери
одного кадра. Это ломает совместимость старых бинарников на `rx`/`tx`, но
убирает per-message transport work из `canrx` и `cantx`.

Отдельный источник CPU — ожидание COM: waitset сообщает о сработавшем
listener через level-triggered `epoll`, и если не вызвать `try_wait()` для
этого listener, готовность остаётся выставленной, а `wait_for()` крутится без
сна. `EventConsumerSet` теперь потребляет активацию сработавшего consumer и
wake-listener до `drain()`, а `Events`/`WokenUp` отдаёт только при реальном
событии или выставленном wake-флаге. На демо 10 000 кадров/с (`20 000` кадров
за 2 с) это снизило `nexigen-cantx` с ~201 % до **2.5 %**, `nexigen-canrx` с
~101 % до **2.0 %**, `nexigen-canvbus` с ~100 % до **1.2 %**; `canview`
остаётся ~5.5 %. Пакетный submit-поток `cantx` занимает ~1 %.
`hw/can/com/virtual_can_driver.hpp`, `can_receiver.hpp` и
`can_transmitter.hpp` — declaration surfaces над скомпилированными `Impl` в
`src/hw/can/com/{virtual_can_driver,can_receiver,can_transmitter}.cpp`;
closures `virtual_can_driver` 16, CAN bridges 38/38 (budget 43) (ADR 0065, ADR 0079).
`header_closure_over_50` **0** (ADR 0132; `application.hpp` 24,
`application_events.hpp` 49, `com_logger.hpp` 49), header-cost sample
**48** (2027-01-01: max median 3 178.0 ms / max p95 3 321.6 ms < 5 000 ms,
худший spread 20.9 % (`hw/can/com/can_transmitter.hpp`) — timing corroborating only по ADR 0060, решают
closures), 42 closure-budget заголовка.

### 5.1b Log viewer data path

```mermaid
flowchart LR
    P["ComLogger<br/>publishers"] -->|"LogFrame + TransportHeader"| S["com::Subscriber"]
    S --> RX["capture thread<br/>SCHED_OTHER, nice 10"]
    RX -->|"IngressRecord (320 B)"| Q["SpscRingBuffer<br/>65 536 slots = 20 MiB"]
    Q --> UI["UI thread<br/>ingest"]
    START["startup splash<br/>1 s · embedded PNG"] --> IM
    UI --> R["shared RecordRing<br/>one mmap, absolute seq"]
    UI --> V1["LogView: All logs<br/>FilterIndex · find · selection<br/>bookmarks · minimap · pause · T0"]
    UI --> V2["LogView: source<br/>FilterIndex · find · selection<br/>bookmarks · minimap · pause · T0"]
    R --> V1
    R --> V2
    V1 --> IM["ImGui dock windows<br/>First/Last · auto-scroll<br/>ImGuiListClipper"]
    V2 --> IM
    V1 --> E["one ExportWriter<br/>4096-slot SPSC, nice 19"]
    R --> SNAP["FrozenHistory<br/>PAUSED clone ≤1 MiB"]
    SNAP --> V3["PAUSED LogView"]
    E --> FILE["JSONL / CSV / TXT"]
    FILE --> IMP["ImportSession<br/>bounded lines"]
    IMP --> R
    IM --> SCREEN["screen"]
```

The receive thread is the only producer and the UI thread the only consumer of
the ingress queue; the history ring has a single owner (the UI thread), so the
viewer needs no seqlock or torn-read protocol. Capture, the ring, the
application registry, colors, time base, ECO, and the export writer are shared.
Each `LogView` owns its visible index, find matches, selection/bookmarks
bitsets, minimap, pause position, T0, and time/delta modes, so eight LIVE views
can present different filters over the same records without duplicating the
capture path. A PAUSED view stores an immutable `FrozenHistory` (newest 1 MiB of
its source scope plus in-range gaps); paused-of-paused clones share that
snapshot by `shared_ptr`. Pause freezes the displayed range while ingest
continues, and the banner reports how many displayed records were overwritten.
Each view has First/Last navigation and a default-on auto-scroll toggle; the
startup splash is rendered for one second while capture and UI ingestion already
run, so it adds no lost-record window. `nexigen-logview` is read-only for the
platform: stopping it changes no service or on-disk state.

GUI-часть `nexigen-logview` разбита по доменам на приватные единицы
трансляции под `ui/` (ADR 0055). `logview_window.cpp` отвечает за жизненный
цикл GLFW/ImGui, раскладку, splash, обработку кадров модели, горячие клавиши,
цикл кадров и публичный `run_ui`; `logview_ui_state.hpp` держит общее состояние
`UiState` и межмодульные объявления; `logview_controls.cpp` — toolbar,
sources, навигацию и фильтры; `logview_table.cpp` — таблицу записей, строки,
tooltip и контекстное меню; `logview_panels.cpp` — inspector, minimap, status
и workspace; `logview_modals.cpp` — модалки save/clone/open/colors;
`logview_ui_tests.cpp` изолирует сценарный UI-тест-харнесс в GUI-цели.
Фиксированные панели идут в draw-order таблице `ui/pane_table.{hpp,cpp}`;
`draw_global_toolbar`/`draw_sources`/`draw_inspector`/`draw_minimap`/
`draw_status`/`draw_workspace` и dock-раскладка берут подписи через
`pane_label()`, а headless golden pane-list тест в
`tools/nexigen-logview/tests/pane_list_test.cpp` пинит точные метки, id и порядок. Динамические
per-view окна (`Log: …###logview-<id>`), модалки и popup'ы в таблицу не входят.
Публичный `logview_window.hpp`, CLI и выводимые UI-скриптами строки не
изменились; `tools/support/ui` не создаётся — общим слоем остаётся
`tools/viewer-common/` (ADR 0027, ADR 0056).

### 5.1c Просмотр CAN/CAN-FD (`nexigen-canview`)

`nexigen-canview` — read-only монитор шины: он подписывается на
`nexigen/hw/can/<channel>/rx` и `.../status`, не создаёт `tx`-сервисов и не
меняет состояние каналов. Один поток `canview-rx` владеет `com::Node` и
`EventConsumerSet<16>` (до 8 каналов × 2 потока событий), проверяет
`channel_id`, ведёт sequence/UTC-anchor состояние и складывает записи в
фиксированные SPSC-очереди. История — единый `mmap`-ring по 126 байт на слот с
абсолютным `seq`; UI — единственный писатель и читатель истории.

```mermaid
flowchart LR
    RX["nexigen/hw/can/&lt;ch&gt;/rx"] --> CAP["canview-rx<br/>EventConsumerSet&lt;16&gt;"]
    ST["nexigen/hw/can/&lt;ch&gt;/status"] --> CAP
    CAP --> Q["Ingress SPSC<br/>65 536 × 128 B"]
    Q --> HIST["CanRecordRing<br/>126 B/slot · absolute seq"]
    EDS["EDS library<br/>32 files · 32 MiB"] --> CORE["nexigen_canopen<br/>EDS/DCF · PDO unpack<br/>SDO codec/assembly<br/>PDO config tracker"]
    CORE --> MON["canopen::Monitor<br/>frame-order protocol state<br/>routes · SDO assembly"]
    MON --> DEC["CanOpenDecoder<br/>NMT · EMCY · PDO/SDO presentation"]
    MON --> ROUTE["CobIdRouter<br/>32 × 2 048 routes"]
    MON --> CFG["config snapshots<br/>16 epochs per binding"]
    CFG --> DEC
    HIST --> VIEWS["CanView<br/>All / Channel / Node"]
    HIST --> HEAT["Heatmap 2 048 columns<br/>Bit activity 4 096 frames"]
    DEC --> VIEWS
    VIEWS --> TRACE["Trace / Overwrite"]
    HIST --> SESSION["JSONL v1 session"]
    SESSION --> IMP["Import / offline replay"]
    IMP --> HIST
    TRACE --> SCREEN["ImGui docking workspace"]
    HEAT --> SCREEN
```

Пределы заданы заранее: 8 LIVE каналов, 32 профиля/offline-сессии, 8 LIVE и
16 PAUSED вью, 2 048 колонок heatmap, 4 096 кадров bit-activity, 4 096 слотов
async export. PAUSED-клон владеет неизменяемым снимком ≤1 MiB; динамический
CANopen remapping применяется только после успешного SDO-ответа и сохраняет
16 эпох маппинга. `ResourceGuard` переводит отрисовку в ECO (15 FPS, derived
recompute не чаще 250 мс), а ввод пользователя немедленно её будит.

CANopen-примитивы (`EDS/DCF`, распаковка PDO, SDO-кодек и сборка сегментов,
COB-ID routing) вынесены в transport-independent `nexigen_canopen`. Тот же core
владеет пассивным `canopen::Monitor`: он продвигает состояние протокола в порядке
кадров, разрешает маршруты через биндинги, собирает SDO и применяет успешные
записи к конфигурации PDO узла.

Слой композиции этих примитивов — `nexigen::canopen::decode` (цель
`nexigen_canopen_decode`): модель декодированного кадра, декодеры
SDO/PDO/NMT/EMCY, реестр узлов, перестройка router'а, EDS-кэш и 16-эпоховая
история конфигураций. Слой не зависит от viewer'а и GUI: CLI или демон
декодирует кадры, не линкуя `nexigen_canview_model`. Viewer оставляет себе
презентацию, record ring, reindex и свой sparse summary journal, вызывает
decode-слой и не дублирует разбор протокола. Тот же `Monitor` будет
использовать будущий `nexigen-canopend`.

Будущий CANopen bus runtime добавляет наблюдаемость поверх core, не внутрь
него: core возвращает `Status`/`Result`/структурированные события, а runtime
переводит их в метрики Tier 1 и в error gate. Каждая ошибка сначала
увеличивает счётчик, затем фиксированный gate решает, писать ли запись
(first error, смена кода, recovery, ограниченный повтор). Паттерны описаны в
[observability-embedding.md](observability-embedding.md) и
[ADR 0005](adr/0005-observability-embedding.md).

GUI-часть `nexigen-canview` разбита по доменам на приватные единицы
трансляции под `ui/` (ADR 0054). `canview_window.cpp` отвечает только за
жизненный цикл GLFW/ImGui, dock-раскладку, splash, pacing и публичный
`run_gui`; `canview_ui_state.hpp` держит общее состояние `UiState` и
межмодульные объявления; `canview_core.cpp` — сигналы/часы, ingest, mock и
инициализацию; `canview_session.cpp` — импорт/экспорт сессий;
`canview_config_ui.cpp` — toolbar/конфигурацию/EDS/minimap/filter/find;
`canview_trace_ui.cpp` — таблицы Trace/Overwrite; `canview_views_ui.cpp` —
вью/инспектор/статус/heatmap; `canview_modals_ui.cpp` — модалки и горячие
клавиши. Фиксированные панели идут в draw-order таблице
`ui/pane_table.{hpp,cpp}`; `draw_toolbar`, `draw_channels`, `draw_inspector`,
`draw_status`, `draw_heatmap` и dock-раскладка берут подписи через
`pane_label()`, а headless golden pane-list тест в
`tools/nexigen-canview/tests/pane_list_test.cpp` пинит точные метки, id и порядок. Динамические
per-view окна (`Can: …###canview-view-<id>`), модалки и условные
вспомогательные окна (`Configure channels`, `Import session`) в таблицу не
входят. Публичный `canview_window.hpp`, CLI и выводимые UI-скриптами строки
не изменились; `tools/support/ui` не создаётся — общим слоем остаётся
`tools/viewer-common/` (ADR 0027, ADR 0056).

```mermaid
flowchart LR
    FRAME["CAN frames<br/>hw::can transport"] --> CORE["nexigen_canopen<br/>EDS/DCF · PDO · SDO · routing<br/>structured results only"]
    CORE -->|"Status · Result · events"| RT["CANopen bus runtime<br/>будущий nexigen-canopend"]
    RT --> MET["nexigen_metrics<br/>meter canopen.&lt;bus&gt;<br/>25 counters · 4 gauges<br/>state · latency"]
    RT --> GATE["ErrorGate<br/>128 × 9 fixed episodes"]
    GATE --> LOG["nexigen_logging<br/>first · code change<br/>recovery · summary"]
    LOG --> RING["async log ring"]
    MET --> HARV["metric harvester"]
    RT -.->|"deferred OBS-SPAN"| TRACE["nexigen_tracing<br/>eds.load · sdo.transaction"]
    RT -.->|"deferred"| PHM["nexigen_phm<br/>bus-off · heartbeat · EMCY"]
```

### 5.1d Просмотр именованных видео-потоков (`nexigen-videoview`)

`nexigen-videoview` — realtime viewer поверх per-stream
`Video/<name>`-сервисов. Live-режим наполняет список метаданными из
schema-анонсов (без декодирования кадров), Replay-режим — инвентарём
`SessionReader::datasets()` открытой сессии. Активен ровно один поток:
capture-поток владеет подпиской, декодирует raw-кодеки (RGB24/BGR24/NV12/
YUV420p/Bayer8) и публикует кадр в latest-frame hand-off; render-поток только
загружает последний кадр в GL-текстуру и рисует aspect-fit. Сжатые кодеки
(H264/H265/AV1/JPEG XS) отклоняются явным статусом.

```mermaid
flowchart LR
    SVC["Nexigen/&lt;run&gt;/Video/&lt;name&gt;"] --> CAP["LiveCaptureThread<br/>VariableSubscriber · parse_video_frame"]
    CAP --> DEC["raw decode<br/>RGB24 · BGR24 · NV12<br/>YUV420p · Bayer8"]
    DEC --> HOF["FrameHandoff<br/>latest wins · drop oldest"]
    SES["SessionReader<br/>.nxvid frames"] --> REP["ReplayThread<br/>bounded lookahead"]
    REP --> HOF
    HOF --> UI["render loop<br/>glTexSubImage2D · aspect-fit"]
    UI --> PANES["pane_table · shared PaneSpec<br/>Streams · Video · Controls · Stats"]
    COMMON["viewer-common<br/>PaneSpec · process_cpu_ns() · ResourceGuard"]
    COMMON -.-> PANES
    COMMON -.-> GUARD
    GUARD["ResourceGuard<br/>ECO @ reduced fps"] --> UI
```

Viewer держит фиксированную таблицу панелей `ui/pane_table.{hpp,cpp}` над
общим `nexigen::viewer::PaneSpec`; `draw_pane` и
`tools/nexigen-videoview/tests/pane_list_test.cpp` пинят метки, id и порядок, а
`process_cpu_ns()` приходит из
`tools/viewer-common/` (ADR 0056).

Список ограничен `max_streams`; live-запись удаляется после TTL без
schema-анонса (по умолчанию 5 s), offline-записи живут, пока открыта сессия.
Hand-off и декод не аллоцируют на горячем пути; бюджет памяти задаётся
`max_memory_mb` (по умолчанию 256 MiB, 1080p double-buffer). Метрики
владеет сам tool: drops (hand-off + decode rejections), decode latency,
hand-off depth и transport errors; `com`/`logging` счётчики не дублируются.

### 5.2 Телеметрический конвейер

```mermaid
flowchart LR
    CALL["Hot path<br/>log · span · metric"] --> SHARD["Per-thread SPSC shard"]
    SHARD --> WORKER["Cold worker / harvester<br/>deferred formatting · serialization"]
    WORKER --> CONSOLE["Console sink"]
    WORKER --> JSONL["JSONL file sink"]
    WORKER --> FRAME["COM sink<br/>fixed frame"]

    FRAME --> LOGD["nexigen-logd"]
    FRAME --> MD["nexigen-metricsd"]

    APP["App startup<br/>late-bind logging/1"] -.-> SELF["Logger self-counters<br/>accepted · dropped.* · suppressed_*"]
    SELF --> MD
    FRAME --> TD["nexigen-traced"]

    LOGD --> FILES[("hourly JSONL")]
    MD --> HIST[("quota JSONL history")]
    TD --> RING[("RAM ring → dump on PHM event")]

    FILES --> OBSERVE["nexigen-observe"]
    HIST --> OBSERVE
    RING -.-> OBSERVE
    OBSERVE --> UI["HTTP/JSON/SSE · Web UI"]
```

Инварианты конвейера:

- производитель не выделяет память, не форматирует и не блокируется;
- при переполнении ring'а публикуется `GapMarker` с диапазоном потерянных
  последовательностей — потеря видима, а не маскируется;
- каждый модуль телеметрии имеет собственный shard и не блокирует
  соседние;
- JSON-сериализация, разбор имён и файловый ввод-вывод выполняются только
  на холодном пути.

### 5.3 Жизненный цикл suite и Function Groups

```mermaid
flowchart TD
    MAN["Suite manifest<br/>JSON или ARXML"] --> ACCESSOR["ManifestAccessor<br/>определение формата · разрешение ссылок"]
    ACCESSOR --> VALID["SuiteManifest<br/>from_json + validate"]
    VALID --> ADMIT["admission gate<br/>capacity = host или Machine Manifest<br/>CPU per-CPU · memory resident"]
    ADMIT --> ID["AppSpec.app_id<br/>1..16 · уникален в suite<br/>default = app"]
    ADMIT -->|"бюджет превышает capacity"| REJECT["InvalidArgument<br/>ничего не запускается<br/>resource.json не публикуется"]
    ID --> PRE["preflight потоков<br/>CPU-маски · приоритеты"]
    PRE --> SUP["Detached suite supervisor"]
    SUP --> HOST["ControlHost<br/>COM-граница"]
    HOST --> SC["StateClient<br/>+ readiness tracker"]
    SUP --> CHILD["ChildProcess на приложение<br/>setsid · fork · exec"]
    CHILD --> ARGV["argv: --app-name · --app-id"]
    ARGV --> FRAMES["LogFrame · MetricFrame · SpanFrame<br/>app_id[16]"]
    FRAMES --> DAEMONS["nexigen-logd · metricsd · traced · recd"]
    CHILD --> STATE["suite-state.json · suite.json<br/>suite-exit.json · run-лог"]
    STATE --> OBSERVE["nexigen-observe"]
    SC --> FG["FunctionGroupRegistry<br/>state → процессы"]
    FG --> CHILD
    SM["nexigen-sm"] -->|"SetState"| SC
    PHM["nexigen-phmd"] -->|"recovery"| SC
```

Порядок выполнения:

1. `nexigen-exec start --config` или `nexigen-em --config` загружают
   манифест, проверяют его, затем пропускают ресурсные бюджеты через admission
   gate (capacity берётся из хоста или из Machine Manifest) и при необходимости
   сверяют манифест с Machine Manifest. Отказ возвращает `InvalidArgument` до
   создания suite-каталога и запуска процессов.
2. Запускается detached-супервизор; при COM-сборке он устанавливает
   `ControlHost` и создаёт `StateClient` с трекером готовности.
3. Супервизор входит в `initial_state` через тот же движок переходов, что
   и любой `SetState`, а не прямым циклом запуска.
4. `daemon`-процессы обязаны сообщить `Run`, `oneshot` — завершиться с
   кодом 0; только после этого переход подтверждается.
5. `stop` останавливает приложения с grace-периодом, затем супервизор
   фиксирует `suite-exit.json` и причину остановки.

### 5.4 Последовательность `SetState`

```mermaid
sequenceDiagram
    autonumber
    participant SM as nexigen-sm (StateManager)
    participant EM as Suite supervisor (EM)
    participant REG as FunctionGroupRegistry
    participant APP as Application
    participant PHM as nexigen-phmd

    SM->>EM: SetState(group, state, requester_id, request_id)
    SM->>SM: start_requires guard (off-like → active)
    EM->>EM: access policy + request id arbitration
    EM->>REG: state → набор процессов
    REG-->>EM: процессы + startup config
    EM->>APP: stop / restart / start (ChildProcess)
    APP-->>EM: readiness (Run или exit 0)
    EM-->>SM: StateAck / StateResult
    SM->>SM: publish State field + audit record
    SM->>EM: on_state actions после подтверждения Success

    APP->>PHM: checkpoints · health · claims
    PHM->>EM: RestartProcess (recovery)
    PHM->>SM: SafeState
```

### 5.5 RootFG

`RootFG` — зарезервированная корневая Function Group: брокер сообщений, SM,
PHM, EM и рекордер. Манифест может объявить её с фиксированным набором
состояний; `Off` не имеет привязанных процессов, `Run` — целевое состояние,
`Restart` — быстрый перезапуск без прохода через `Off`.

Платформенные демоны (`chronod`, `recd`, `sm`, `phmd`) — обычные `apps[]` с
`function_group: "RootFG"`. Их порядок задаётся зависимостями того же
Function Group и подтверждается готовностью: `RootFG:Startup` завершается
только когда все привязанные процессы отчитались. Прикладные группы
остаются off-like до `RootFG:Run`; затем State Manager проверяет
`start_requires` и запрашивает переход, после подтверждения которого
выполняются `on_state` действия LSM.

EM резолвит `background_cpu_affinity` (переопределение приложения, иначе
набор suite) и экспортирует его каждому RootFG-ребёнку как
`NEXIGEN_BACKGROUND_CPUS` (канонический отсортированный JSON-массив CPU;
пустой пул удаляет переменную). Все четыре демона применяют один холодный
порядок старта: валидация конфигурации → запуск telemetry/spool и фоновых
worker'ов с разрешённой background-привязкой (`bg_thread.cpus` >
`NEXIGEN_BACKGROUND_CPUS` > унаследованный baseline без `main_thread.cpus`) →
применение `main_thread` и проверка `ThreadApplyReport` → опциональный
`mlockall` по `lock_memory` → публикация готовности и вход в главный цикл.
`required`-сбой завершает процесс кодом 1 до готовности (и до публикации
блока времени у `chronod`), `best_effort`-сбой логируется как
`event=thread_spec_warning thread=main ...`; неудачный `mlockall` не фатален
(`event=mlockall_failed`), а флаги `rt_sched_applied`/`mlock_applied` попадают
в статус/логи. Эталонная конфигурация всех четырёх демонов и resource envelope
лежит в `examples/rootfg-runtime/`.

```mermaid
flowchart LR
    EM["nexigen-exec"] -->|"NEXIGEN_BACKGROUND_CPUS = resolved pool"| D["RootFG daemon"]
    subgraph DAEMON["RootFG daemon startup"]
        V["validate config"] --> B["start telemetry / spool / workers<br/>with background placement"]
        B --> M["apply main_thread<br/>inspect ThreadApplyReport"]
        M --> L["mlockall if lock_memory"]
        L --> R["publish readiness / status"]
    end
    D --> V
```

```mermaid
flowchart LR
    subgraph SUITE["nexigen-exec suite (EM)"]
        EM["Execution Manager<br/>RootFG:Startup → Verify → Run"]
    end

    subgraph ROOT["RootFG foundation apps[]"]
        CHR["chronod<br/>time_base.process"]
        REC["recd<br/>recorder session"]
        SM["sm<br/>StateManager"]
        PHM["phmd<br/>health supervision"]
    end

    subgraph APPG["Application Function Group (Off)"]
        SIM["rt-simulation<br/>start_requires RootFG:Run"]
        VER["verify-rt-simulation-result<br/>start_requires rt-simulation:Shutdown"]
    end

    EM --> CHR
    CHR -->|"dependency chronod:running + time_base_ready"| REC
    REC -->|"recd:running"| SM
    REC -->|"recd:running"| PHM
    SM -->|"Trigger SetState после RootFG:Run"| SIM
    SIM -->|"on_state Shutdown → RequestFunctionGroupState"| VER
```

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Startup: начальный переход EM
    Startup --> Verify: SM SetState(Verify)
    Verify --> Run: SM SetState(Run)
    Run --> Shutdown: SM SetState(Shutdown)
    Shutdown --> Off: путь остановки EM
    Run --> Restart: рестарт SM
    Restart --> Startup: fast reboot

    note right of Off
        Владелец — EM.
        Внешний SetState(Off) отклоняется.
    end note
    note right of Run
        Целевое состояние.
        Прикладные группы могут стартовать.
    end note
    note right of Restart
        Быстрый перезапуск.
        Состояние Off пропускается.
    end note
```

Начальный переход `Off → Startup` выполняет EM через общий движок
переходов и публикует результат в
`Nexigen/<run_id>/EM/InitialRootStateTransitionResult`. SM читает результат,
затем командует `Verify` и `Run`. Пока RootFG не в `Run`, прикладные группы
не покидают off-like состояния. EM также публикует
`Running`/`Terminating`/`Terminated` в
`Nexigen/<run_id>/PHM/ExecutionState`, чтобы PHM приостанавливал супервизию
на время штатной остановки.

### 5.6 Запись и конвертация raw-сессии

```mermaid
flowchart LR
    subgraph RT["Процесс приложения / encoder"]
        PROD["producer threads<br/>и encoder'ы"]
        SHARD["RecordShard<br/>SPSC на производителя"]
        W["SessionWriter<br/>единственный writer"]
        PROD --> SHARD
        SHARD --> W
    end

    W --> REC[(".nxrec<br/>записи + декларации")]
    W --> IDX[(".nxidx<br/>разреженный индекс")]
    W --> VID[(".nxvid<br/>кадры 4 KiB")]
    W --> MAN[("session.json<br/>манифест")]

    REC --> READER["SessionReader<br/>инвентарь · фильтры · verify"]
    IDX --> READER
    VID --> READER
    MAN --> READER

    READER --> EXP["nexigen-export<br/>один запуск, без daemon/follow"]
    EXP --> JSONL["JSONL"]
    EXP --> PERF["Perfetto"]
    EXP --> MCAP["MCAP<br/>(опционально)"]
    EXP --> ELEM["elementary video<br/>+ timestamps sidecar"]
```

- **Запись.** Несколько producer-потоков пишут каждый в свой `RecordShard`;
  только `SessionWriter` владеет порядком, индексом, ротацией и retention.
  При переполнении shard'а теряется диапазон, но появляется `GapMarker`
  (`IoBackpressure`), поэтому потеря наблюдаема.
- **Файлы.** Writer добавляет декларации схем/каналов до первых записей,
  считает CRC-32C, пишет разреженный `.nxidx`, выравнивает кадры в
  `.nxvid` и периодически атомарно заменяет `session.json`.
- **Чтение.** `SessionReader` открывает либо каталог сессии, либо один
  `.nxrec`; отсутствующий индекс перестраивается, повреждённый хвост
  читается как префикс, `verify` проверяет записи, footer'ы и CRC кадров.
- **Конвертация.** `nexigen-export` — on-demand процесс: он не является
  демоном, не поддерживает `--follow` и завершается после записи выхода.
  MCAP включается отдельной опцией сборки; MP4/MKV отложены до
  `nexigen_media`.

## 6. Инструменты командной строки

| Инструмент | Сборка | Роль |
|---|---|---|
| `nexigen-exec` | COM | CLI жизненного цикла suite и instance: `start`, `stop`, `status`; при COM — с `ControlHost` |
| `nexigen-export` | всегда (MCAP опционально) | On-demand конвертер raw-сессий: `inspect`, `list`, `info`, `extract`, `verify`; JSONL, Perfetto, MCAP, elementary video |
| `nexigen-em` | COM | фронтенд Execution Manager: запускает тот же detached-супервизор, что и `nexigen-exec` |
| `nexigen-sm` | COM | State Manager: арбитраж, публикация состояний, TriggerIn, UCM, аудит |
| `nexigen-phmd` | COM | супервизия, recovery, faults, watchdog; `--verify-fault-log` |
| `nexigen-logd` | COM | приём `LogFrame`, форматирование и почасовая JSONL-запись |
| `nexigen-recd` | COM | запись сессии: логи, метрики, трейсы, события, CAN и именованные видео-потоки (`--video` discovery или `--video-service`/`--video-raw-service`) |
| `nexigen-metricsd` | COM | квотируемая JSONL-история метрик |
| `nexigen-traced` | COM | RAM-ring спанов и аварийный снимок по событию PHM |
| `nexigen-logview` | COM + `NEXIGEN_BUILD_LOGVIEW` | интерактивный просмотр живого `LogFrame`-потока: ImGui/GLFW, независимые dock-вкладки `All`/source, LIVE/PAUSED clone, ограниченная история, фильтры, find, bookmarks, time/delta modes, экспорт/импорт, ECO |
| `nexigen-canview` | COM + `NEXIGEN_BUILD_CANVIEW` | read-only CAN/CAN-FD монитор: до 8 каналов, ring 126 B/slot, Trace/Overwrite, CANopen EDS/SDO/PDO, heatmap ImPlot, bit activity, JSONL v1, offline replay, ECO |
| `nexigen-videoview` | COM + `NEXIGEN_BUILD_VIDEOVIEW` | realtime просмотр именованных видео-потоков: общий список Live/Replay, один активный поток, raw-декод RGB24/BGR24/NV12/YUV420p/Bayer8, aspect-fit ImGui/OpenGL, latest-frame hand-off, ECO |
| `nexigen-probe` | Linux + `NEXIGEN_BUILD_PROBE` (default OFF) | привилегированный read-only L2 probe: PMU/resctrl/eBPF/NVMe/GPU, `AF_UNIX` `SOCK_SEQPACKET` протокол (`tools/probe-protocol`), offline snapshots, read-only интроспекция `--status`/`--clients`/`--metrics`/`--values`/`--watch` |
| `nexigen-metrics-bridge` | Linux + COM + `NEXIGEN_BUILD_BRIDGE` (default ON) | suite-managed непривилегированный L1/L2 мост метрик: `/proc`/`/sys` и probe-батчи → типизированные `MetricFrame`/`StateGauge` в run-scoped `Metrics`, `bridge.*` self-метрики, spool/replay, EM-фазы и PHM health/checkpoint (см. `docs/metrics-bridge.md`) |
| `nexigen-observe` | Linux + COM + `NEXIGEN_BUILD_OBSERVE` (default ON) | read-only обсерватория: L1 `/proc`/`/sys`, run-scoped EM/PHM/SM/Recorder статусы, read-only `Metrics`/`TimeBaseReader`, bounded live ring, embedded Web UI/HTTP/SSE, own JSONL-лог + 2 MiB console ring, placement/resources, offline и snapshot JSON (см. `docs/observe.md`) |

Инструменты при `NEXIGEN_BUILD_TOOLS=ON` собираются вместе с библиотекой;
COM-зависимые инструменты появляются только при включённом gate. По ADR 0143
`nexigen-phmd` и `nexigen-recd` собираются из тонких `main.cpp` и приватных
static runtime-библиотек (`nexigen_phmd_runtime`: options/state/telemetry/
status/recovery/claims/fault_recovery/runtime; `nexigen_recd_runtime`:
options/recorder/transport), а
`probe-protocol`/`nexigen-probe`/`nexigen-observe` хранят внутренние швы в
приватных units (`probe_codec_*`, `probe_service_*`, `live_model_*`,
`observe_http_*`); публичные заголовки и install surface не меняются. По ADR
0144 бывший 931-строчный `phmd_supervision.cpp` разделён на приватные
`phmd_status.cpp`/`phmd_recovery.cpp`/`phmd_claims.cpp`/`phmd_fault_recovery.cpp`
в том же `nexigen_phmd_runtime` без изменения поведения, раскладок, атомиков и
порядка WaitSet/poll. По ADR 0145 вторая волна разнесла восемь ≥850-строчных
tool-unit'ов на приватные швы: `probe_types_*`, `probe_cli_*`, `sm_*`,
`export_*`, `host_parsers_proc_*`, `bridge_runtime_*`, `log_view_model_*` и
`logd_*` (включая tool-private `nexigen_sm_runtime`), сохранив публичные
заголовки, CLI/wire/JSON/log/host-fact контракты и все тесты.

### Привилегированный L2 probe (opt-in)

`nexigen-probe` не входит в ранговую карту модулей: это отдельный
opt-in Linux-инструмент (`NEXIGEN_BUILD_PROBE=OFF` по умолчанию), не
линкующий COM/Rust и не устанавливающий заголовки. Сбор L2 идёт только
read-only через `ProbePlatform`; unprivileged consumer — единственный
клиент `nexigen-metrics-bridge`, observer читает метрики через `Metrics`.

Привилегированные инструменты — зарегистрированные исключения под `tools/`
(правило 12.1, ADR 0102): строка в `cmake/privileged-tools.tsv` фиксирует
каталог инструмента, opt-in опцию со значением `OFF` по умолчанию, точный
набор capabilities, `read_only=true` и принятый ADR. Детерминированный гейт
`cmake/check_privileged_tools.py` проверяет реестр, отсутствие дрейфа
capabilities (включая `CAP_*` токены в незарегистрированных инструментах),
запрет control/actuation токенов, отсутствие установки заголовков и наличие
тестов; политика и security-review checklist — в
`docs/agents/privileged-tools.md`.

```mermaid
flowchart LR
    subgraph PROBE["nexigen-probe · optional Linux-only privileged process"]
        PMU["PMU perf_event_open"] --> RINGS["per-source bounded SPSC rings"]
        RESCTRL["resctrl read-only monitor"] --> RINGS
        EBPF["opt-in bounded eBPF maps"] --> RINGS
        NVME["NVMe sysfs + read-only SMART"] --> RINGS
        GPU["GPU sysfs/hwmon"] --> RINGS
        RINGS --> DISPATCH["dispatcher batching + latest-values cache"]
        DISPATCH --> ENDPOINT["AF_UNIX SOCK_SEQPACKET + SO_PEERCRED/token"]
    end
    ENDPOINT -->|versioned binary protocol| BRIDGE["nexigen-metrics-bridge (unprivileged)"]
    BRIDGE -->|MetricFrame / StateGauge| METRICS["nexigen::metrics"]
    METRICS --> OBSERVE["nexigen-observe"]
    PREREQ["platform-status-snapshots · run-scoped-platform-channels"] -.->|identity contracts| PROBE
```

### Shared host-facts layer (`tools/host-facts`)

`tools/host-facts/` is the single read-only procfs/sysfs collection layer
shared by `nexigen-metrics-bridge` and `nexigen-observe` (ADR 0106). Its static
target `nexigen_host_facts` is build-tree-only, not installed, has no module
rank row and links only `nexigen_core`/`nexigen_runtime`; it is added from the
top-level CMake before tools/tests when tools and a consumer or tests are enabled. Its
`kHostSources` registry declares 28 read-only sources, parsers use only
`O_RDONLY | O_CLOEXEC`, and the shared snapshot carries bounded CPU, memory,
disk, net, interrupt/IRQ-affinity, sensor and inventory facts plus per-source
statuses, caches and warning evaluation. `quality/host-facts.tsv` is the
canonical 71-row registry (37 bridge L1 mappings and 46 observe mappings)
registered as the `host-facts` platform contract and enforced by
`cmake/check_host_facts.py`.

### External JSON schema contracts

Внешние JSON-документы (HTTP/SSE API `nexigen-observe`, `HostSnapshot`,
`ObserveConfig`, `nexigen.observe.ui.v1`, `suite.json`, сгенерированные
`logging.json`/`metrics.json`/`tracing.json`/`chrono.json`/`supervision.json`/
`application.json`/`recd.json`, конфигурация probe и
`metrics_bridge`-секция) зарегистрированы в `quality/json-schemas.tsv`
(`# schemas_version 1`, 28 схем: 24 `config` и 4 внешних). Файлы JSON Schema 2020-12 лежат в
`schemas/observe/` и `schemas/config/`, golden valid/invalid примеры — в
`schemas/examples/<schema>/`. Гейт
`cmake/check_json_schema_compatibility.py` использует общий stdlib-движок
`cmake/json_schema_engine.py` и проверяет каталог, метаданные схем,
локальные `$ref`, примеры, синхронизацию с платформенным контрактом
`json-schema-catalog` и структурную совместимость с baseline. Генератор
`cmake/generate_json_schema_contracts.py` строит детерминированные
build-tree-only C++ дескрипторы и манифест в `tools/json-contracts/`;
гейт `cmake/check_json_contract_generated.py` проверяет свежесть
сгенерированных файлов и паритет с каталогом. `nexigen_json_contract_support`
(`nexigen::tools::contracts`) линкуется только conformance-тестами, не
устанавливается и не имеет rank-строки; реальные production emitters/parsers
проверяются через сгенерированные дескрипторы. Ломающее изменение требует
повышения версии схемы и нового accepted ADR, аддитивное необязательное
изменение проходит в той же версии; `metrics-bridge-config` платформенный
контракт переведён на schema source версии 2. Правило 8.7,
`docs/agents/json-schemas.md` и `docs/agents/json-schema-conformance.md`
описывают каталог, parity, compatibility rules, conformance probes и
migration workflow (ADR 0107, ADR 0109). ADR 0110 добавляет приватные
owner-генерируемые production-валидаторы для 24 `config`-схем (в
`src/<owner>/generated/` и `tools/<tool>/src/generated/`, только для
владеющего `.cpp`-парсера, без установки/публичных заголовков) и
field-coverage манифест `quality/json-schema-field-coverage.tsv` с реестром
проб `tests/contracts/fixtures/field-coverage-probes.tsv`; гейт
`cmake/check_json_schema_field_coverage.py` проверяет покрытие всех свойств
схем (config — emitter+parser, outbound — emitter), а conformance-тесты
прогоняют production-валидаторы по 86 parity-файлам (87 строк манифеста)
(`docs/agents/json-schema-production-validation.md`, ADR 0110). ADR 0111
добавляет реестр профилей валидации `quality/json-schema-profiles.tsv`
(`partial`, `manifest`, `full`, `allow_empty`, `lowercase`), генерируемые
валидаторы профилей и нормализаторы `normalize_<schema>_<profile>`,
потребление результатов валидации всеми загрузчиками (структурные
диагностики `failure.path`/`failure.keyword` без дублей), покрытие
`parser-partial` и гейт `cmake/check_json_schema_enforcement.py`; профили
удаляют ручные обходы (нормализация `state` в suite-manifest и пустой
`session_root` в recorder manifest), не меняя публичных API, схем, контрактов
или поведения принятых документов
(`docs/agents/json-schema-enforcement.md`, ADR 0111). ADR 0123 выносит
движок валидации один раз в существующий `include/nexigen/core/json_field.hpp`
(`nexigen::core::json_schema`) и `src/core/json_field.cpp`, а ADR 0126
делает каждый owner-генерируемый заголовок declaration-only и парным
приватному скомпилированному `src/<owner>/generated/json_schema_validation.cpp` (таблицы
`constexpr` и out-of-line определения; 390 строк заголовков ≤ 800 и 5 426
строк юнитов ≤ 8 000, всего 5 816, `engine_copies=0`, manifest
`production_descriptors 3` с `source`). `quality/json-schema-profiles.tsv`
зарегистрирован как версионированный платформенный контракт
`json-schema-profiles` (14 контрактов) с baseline-aware проверкой семантических
изменений и ADR. Публичных заголовков остаётся 480 (534 всего, 54 detail),
`source_cpp` 276, `header_ratio` 0.8618 (480/557;
ADR 0124, ADR 0126, ADR 0130, ADR 0133, ADR 0143, ADR 0144).

Инструментарий JSON-контрактов и closeout (ADR 0127): тонкий CLI-фасад `cmake/generate_json_schema_contracts.py` (111 строк) делегирует ограниченным приватным модулям `json_contract_model.py` (190), `json_contract_compiler.py` (428), `json_contract_render.py` (518) и `json_contract_guard.py` (439) с ациклическим DAG (helper <=600, facade <=200); тесты compiled-data разделены на support/surface/ownership модули <=500 строк; дрейф архивных фактов квалифицируется append-only реестром `quality/archive-fact-corrections.tsv` (`# archive_fact_corrections 1`, 16 колонок, последняя строка побеждает) или legacy `amendment.md` и закрывается helper-ом `cmake/record_archive_fact_corrections.py`.

### Read-only observability application (`nexigen-observe`)

`tools/nexigen-observe/` contains tool-local static libraries — not installed,
not ranked, and not included under `include/nexigen/`: `nexigen_observe_model`
(value types/config/JSON), `nexigen_observe_host` (read-only L1 `/proc`/`/sys`),
`nexigen_observe_live` (read-only COM status/Metrics subscriptions, liveness,
bounded ring, history/offline/snapshot), `nexigen_observe_log` (`ObserveLog`
over `logging::FileLogger` + fixed 2 MiB console ring, log-dir validation,
placement/limits/cgroup audit), `nexigen_observe_http` (bounded epoll HTTP/SSE,
auth, optional auto-detected OpenSSL 3 TLS, static serving), and
`nexigen_observe_ui_assets` (Python build-time embedded UI/uPlot assets). The
library targets link only downward public modules and never
`nexigen_probe_protocol`; the only server write exception is the validated own
log directory (plus explicit snapshot output). Внутренние units
`src/live/live_model_proc|offline|views.{hpp,cpp}` и
`src/http/observe_http_router|sse|transport.{hpp,cpp}` разделяют proc/
offline/views и routing/SSE/transport seams без изменения публичного API
(ADR 0143). `nexigen-observe` is the sole observability console after hub
retirement (ADR 0133).

```mermaid
flowchart LR
    HOST["/proc + /sys read-only"] --> HOSTLIB["nexigen_observe_host"]
    STATUS["published EM/PHM/SM/Recorder Fields + companion events"] --> LIVELIB
    METRICS["read-only Metrics/MetricsEvent frames"] --> LIVELIB["nexigen_observe_live"]
    TB["TimeBaseReader (read-only shm)"] --> LIVELIB
    HOSTLIB --> LIVELIB
    MODEL["nexigen_observe_model"] --> LIVELIB
    LIVELIB --> HTTP["nexigen_observe_http (epoll HTTP/JSON/SSE + auth/TLS)"]
    LOG["nexigen_observe_log (FileLogger + observe console ring)"] --> HTTP
    ASSETS["nexigen_observe_ui_assets (python embed, uPlot 1.6.32)"] --> HTTP
    HTTP --> UI["browser: read-only Web UI (GET only)"]
    LOG --> OWNLOG["configured logging.directory (sole write exception)"]
```

## 7. Сквозные контракты

### Ошибки и сериализация

- Публичные fallible-функции возвращают `Result`/`Status`; исключения
  запрещены глобально (`-fno-exceptions`). Режим RTTI задаётся сборкой целиком
  (ADR 0048): COM-free — `-fno-rtti`, COM-on — `-frtti` для всех TU; production-код
  не использует RTTI-конструкции.
- Каждый публичный тип имеет холодный `to_string()` (член и свободную
  функцию), `to_json`/`from_json` и `std::formatter`; перечисления —
  `constexpr to_string`/`from_string`.
- Тела сериализации живут в скомпилированных единицах `src/*/*_format.cpp`,
  чтобы не раздувать TU потребителей.

### Совместимость платформенных контрактов

Внешне видимые контракты платформы — run-scoped имена сервисов, бинарные
снимки статуса, форматы `.nxrec`/spool/offline, версии IPC-протокола и JSON
схемы настроек — зарегистрированы в `quality/platform-contracts.tsv`
(правило 8.7, ADR 0104): строка фиксирует владельца, вид, мажорную версию,
исходный файл, точный маркер версии в нём и ADR. Детерминированный гейт
`cmake/check_contract_compatibility.py` проверяет маркеры, ADR и baseline:
изменение существующей строки требует повышения версии и нового ADR с
упоминанием `platform-contracts` и id контракта, понижение версии и удаление
контракта запрещены. Политика и checklist — в
`docs/agents/platform-contracts.md`.

Каталог хостовых метрик — `quality/host-metrics.tsv` (ADR 0105) — фиксирует
имена, виды, единицы, источники, схемы меток, статус и владельцев всех
L1/L2/self/probe-метрик; гейт `cmake/check_host_metrics_catalog.py` сверяет
эмитируемые дескрипторы `nexigen-metrics-bridge`/`nexigen-probe`, требует
повышения `catalog_version` для ломающих изменений и синхронизирует версию и
маркер с платформенным контрактом `host-metric-catalog`. Политика и checklist —
в `docs/agents/host-metrics-catalog.md`.

### Горячий и холодный путь

| | Горячий путь | Холодный путь |
|---|---|---|
| Память | без выделений | `std::string`, `nlohmann::json`, файлы |
| Синхронизация | wait-free atomics, SPSC | мьютексы control plane |
| Ошибки | предпроверенные `Status` | `Result` с диагностикой |
| Бюджет | наносекунды, latency-гейты | не ограничен |

### Потоки и affinity

`CpuSet` адресует до 1024 CPU; `ThreadSpec` задаёт имя, политику и
приоритет, а также режим применения — required (ошибка откатывает
инициализацию) или best-effort (ошибка видна в `ThreadApplyReport`). Каждый
фоновый worker применяет копию спецификации к себе до старта sink'а.

### Идентичность запуска и телеметрия

`app::load_run_identity` читает `NEXIGEN_RUN_ID`, `NEXIGEN_EXEC_DIR`,
`NEXIGEN_INSTANCE_ID`, `NEXIGEN_INSTANCE_DIR`; `resolve_telemetry_paths`
отображает их в пути metrics/traces/chrono. Контракт не зависит от языка и
используется реализациями на C#, Python и C++.

### Формат JSONL v2 (монотонное время)

Все три файловых потока (логи, метрики, трейсы) несут канонический
монотонный инстант и boot-токен; UTC остаётся производным полем.
Каноническая шкала — `CLOCK_MONOTONIC_RAW`; UTC берётся из опубликованной
базы времени (`TimeBaseClock`), а не из локальных часов писателя.

Порядок и состав полей:

- лог: `timestamp, mono_ns, boot, level, app, thread_id, message`;
- метрики: `timestamp, mono_ns, boot, app, records`;
- трейс: `app, trace_id, span_id, parent_span_id, kind, status, thread_id,
  start, end, start_mono_ns, end_mono_ns, boot, duration_ns, name, file,
  function, line, column, attributes`.

`mono_ns`/`start_mono_ns`/`end_mono_ns` — числа наносекунд канонической
шкалы, `boot` — 16 шестнадцатеричных символов (первые 8 байт
`/proc/sys/kernel/random/boot_id`). `timestamp`/`start`/`end` — строки
`YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ`. Если опубликованная калибровка не покрывает
инстант, соответствующее поле равно `null`: `mono_ns` и `boot` остаются
достоверными, выдуманный UTC не появляется.

Строка без `mono_ns` (для трейса — без `start_mono_ns`/`end_mono_ns`)
считается legacy-форматом: читатель опирается только на ISO-время.
Неизвестные поля читатели игнорируют, поэтому добавление ключей не ломает
старые парсеры.

`nexigen-logd` пишет тот же набор полей для входящих `LogFrame`, а
`nexigen-metricsd` добавляет `mono_ns`/`boot` к каждому окну истории.
`nexigen-traced` фиксирует boot-токен в заголовке бинарного снимка
(`TraceDumpHeader.boot_token`).


### Безопасность и целостность

- Дайджесты SHA-256 для манифестов, исполняемых файлов и файлов настроек;
  проверка до `fork`/запуска, ошибка — `SecurityError`.
- `trusted_platform` требует абсолютных команд; `require_non_root` и
  `uid`/`gid` выполняют сброс привилегий до `exec`; `CAP_SYS_NICE`
  сбрасывается, если не разрешён явно.
- Identity claims (`{name, pid, uid}`) проверяются через `/proc`; чужой
  claim порождает `SecurityEvent`.
- Access control для `SetState` по парам `(requester, Function Group)`;
  `request_id` отменяет устаревшие переходы.
- E2E-профили защищают обмен от искажения, повторов, потерь, переупорядочения
  и ошибочной доставки.
- `TimeSyncMonitor` обнаруживает шаг, обратный ход и превышение скорости
  системных часов.
- `nexigen-chronod` публикует статус базы времени и историю карт доменов;
  потеря обязательного домена или устаревший heartbeat переводят приложение
  в holdover ≤ 2 с и затем в `time_base_lost`, без самостоятельных ретраев.
- Fault-журнал PHM содержит монотонный номер и CRC-32C; режим
  `--verify-fault-log` различает целые, повреждённые, усечённые и legacy
  записи.

## 8. Спецификации и трассируемость

Спецификации лежат в `openspec/specs/<module>/<capability>/spec.md`; путь
повторяет структуру `include/nexigen/`. Каждая capability содержит
требования (`Requirement`) и проверяемые сценарии (`Scenario`).

- Основной корпус: актуальные числа capability, требований и сценариев — в
  таблице фактов в начале документа.
- `synchro` вошёл в основной корпус из архивированного change
  `add-synchro-event-sync` (2026-11-18): `synchro/{protocol,generator,consumer}`,
  3 capability, 23 требования, 92 сценария.
- Межмодульные возможности: `packaging`, `examples`, `quality/*`.
- Проверка корпуса: `openspec validate --specs`.
- Покрытие требований AUTOSAR `RS_Safety` отслеживается в
  [`safety/traceability.md`](safety/traceability.md) и проверяется
  `cmake/check_safety_traceability.py`.

Если код и спецификация расходятся, побеждает спецификация: код
исправляется либо открывается change, который меняет спецификацию. Тихая
рассинхронизация не допускается.

## 9. Сборка, тесты, установка

```bash
cmake -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j 64
ctest --test-dir build/debug --output-on-failure
```

Основные опции:

- `NEXIGEN_BUILD_TESTS`, `NEXIGEN_BUILD_EXAMPLES`, `NEXIGEN_BUILD_TOOLS` —
  по умолчанию `ON`;
- `NEXIGEN_ENABLE_COM` — по умолчанию `OFF`, требует Rust-тулчейн и
  собирает `com`, `phm`, `sm` и COM-инструменты;
- `NEXIGEN_BUILD_LOGVIEW` — по умолчанию `OFF`, требует
  `NEXIGEN_ENABLE_COM=ON`; собирает Linux-only GUI `nexigen-logview`
  (ImGui/GLFW/OpenGL3) и headless-модель с тестами;
- `NEXIGEN_LOGVIEW_GUI` — по умолчанию `ON`; `OFF` оставляет headless
  CLI и тесты без X11/OpenGL-зависимостей;
- `NEXIGEN_BUILD_CANVIEW` — по умолчанию `OFF`, требует
  `NEXIGEN_ENABLE_COM=ON`; собирает Linux-only GUI `nexigen-canview`
  (ImGui/ImPlot/GLFW/OpenGL3) и headless-модель с тестами;
- `NEXIGEN_CANVIEW_GUI` — по умолчанию `ON`; `OFF` оставляет headless CLI,
  модель и тесты без X11/OpenGL-зависимостей;
- `NEXIGEN_BUILD_VIDEOVIEW` — по умолчанию `OFF`, требует
  `NEXIGEN_ENABLE_COM=ON`; собирает Linux-only GUI `nexigen-videoview`
  (ImGui/GLFW/OpenGL3) и headless-модель с тестами;
- `NEXIGEN_VIDEOVIEW_GUI` — по умолчанию `ON`; `OFF` оставляет headless CLI,
  модель, transport-тесты и golden-тест панелей без X11/OpenGL;
- `NEXIGEN_ENABLE_MCAP` — по умолчанию `OFF`; добавляет MCAP-выход только
  в `nexigen-export` и не попадает в `nexigen_recorder`;
- `NEXIGEN_BUILD_STORAGE_BENCHMARKS` — по умолчанию `OFF`; собирает
  opt-in бенчмарки форматов хранения (MCAP против `.nxrec`);
- `NEXIGEN_ENABLE_ASAN`, `NEXIGEN_ENABLE_TSAN` — взаимоисключающие
  санитайзеры; coverage с ними несовместим;
- `NEXIGEN_ENABLE_COVERAGE` — цель `coverage` и порог покрытия;
- `NEXIGEN_NATIVE_ARCH` — `-march=native`/`-mtune=native`;
- `NEXIGEN_STRICT_LATENCY_TESTS` — наносекундные latency-гейты в
  Release/RelWithDebInfo;
- `NEXIGEN_ENABLE_FAULT_INJECTION`, `NEXIGEN_BUILD_FUZZERS` — расширенная
  проверка холодных путей и HTTP-парсера.

Установка и потребление как CMake-пакета:

```bash
cmake --install build/release --prefix /opt/nexigen
find_package(nexigen CONFIG REQUIRED)
target_link_libraries(app PRIVATE nexigen::app nexigen::exec)
```

Пакет экспортирует `nexigen::core`, `chrono`, `logging`, `metrics`,
`tracing`, `diagnostics`, `app`, `exec`, `recorder`, а при включённом gate —
`com`, `phm`, `sm`, и сам разрешает `Threads` и `nlohmann_json` через
`find_dependency`.

## 10. Recorder: формат и конвертация

`nexigen::recorder` — self-contained raw session storage (`.nxrec/.nxidx/.nxvid`
+ `session.json`), COM-free and media-free. `nexigen-export` is the on-demand
converter; MCAP/FFmpeg are converter-only dependencies. Модульный обзор — в
разделе 4.13.

```mermaid
flowchart LR
    EP[event producers] --> SA[com::SchemaAnnouncer]
    SA --> SC["Nexigen/&lt;run_id&gt;/Schema"]
    SC --> W[nexigen_recorder single writer]
    P[producers / encoders] --> W
    W --> R[.nxrec records + schemas + CRC-32C]
    W --> I[.nxidx sparse index]
    W --> V[.nxvid aligned frames]
    W --> M[session.json]
    R --> C[nexigen-export on demand]
    I --> C
    V --> C
    M --> C
    C --> J[JSONL]
    C --> PF[Perfetto]
    C --> MC[MCAP optional]
    C --> E[elementary video]
```

Подробности: [recorder.md](recorder.md).

## 11. Quality gates

Релизная планка — двенадцать именованных гейтов из `cmake/release_bar.py::gates()`,
которые локально и в CI читают один `quality/ratchet.tsv` и запускаются одной
командой:

```bash
python3 cmake/release_bar.py            # полный прогон, включая coverage
python3 cmake/release_bar.py --skip-heavy  # без повторного coverage
```

| Гейт | Что проверяет |
|---|---|
| coverage | строки и ветви по модулям, честный знаменатель, зрители |
| measurement | `check_ratchet.py` и self-test отчёта покрытия |
| flake | запрет `until-pass`, сроки карантина, flake-rate |
| static-depth | `scripts/run-quality-gates.sh` (bounded-parallel `cmake/quality_gate_runner.py`): 40 записей манифеста и 46 файлов `cmake/check_*.py` (naming, CCN, result, JSON-free, vocabulary, traceability, budget, layering, test scheduling, architecture docs, quality-gates docs summary, docs drift, detail/link/closure/header-size, test-size, RTTI policy и др.) плюс `json_free_cycles`, `scenario_map`, `check_json_field_vocabulary` |
| fuzzing | пять целей и 48-часовой/30-дневный статус `quality/fuzz-status.tsv` |
| mutation | Mull по `core`/`chrono`/`com`, score против ratchet |
| latency | `quality/latency.tsv` против `quality/latency-budget.tsv` и `quality/latency-history.tsv` (бюджет/регрессия, ADR 0039; ночной артефакт) |
| traceability | capability → тест и risk-tiered scenario-map ratchet: актуальные глобальные, модульные и tier floor'ы, измеренные доли, residual и счётчики реестров — в каноническом сгенерированном [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и `quality/ratchet.tsv`; `tier:critical` закрыт на 100.00 % (2 699 / 2 699), все 103 critical floor'а зафиксированы на `100.0`, новые critical capability обязаны стартовать полностью привязанными, `--check` немедленно отклоняет critical floor < 100 или несвязанный critical scenario; stale-floor `--check` failure и `--update-floors`; standard/low risk baseline comparison с optional ADR override (critical floor не снижается даже с ADR); ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128 |
| safety | матрица `docs/safety/traceability.md` с owner/date |
| maintainability | fan-in ≤150, installed-header count, header/cpp ratio, shim budget, foundational cap |
| header-cost | `cmake/measure_header_cost.py` по `build-release-com/compile_commands.json`: протокол warmup+interleaved (9 колонок `runs`/`spread_pct`), выборка 48 заголовков, максимум выборки ≤ 5000 мс, в отчёте медиана/p95 и худший spread (SKIP без configured build); графовые метрики решают, тайминг подтверждает (ADR 0060, ADR 0065) |
| supply-chain | CycloneDX SBOM, OSV, ABI (release artifacts) |

Бюджеты времени тестового цикла (`quality/test-cycle-budget.tsv`, восемь ячеек
`scripts/run-test-matrix.sh` и два coverage-тира) проверяет только
отчётный помощник `cmake/report_test_cycle.py` (`--self-test` в CTest как
`nexigen_test_cycle_report_selftest`): превышение печатается как
предупреждение и не меняет код выхода; это планировочные ориентиры, не
тайминговый гейт, не строка release-bar и не условие отказа ячейки/тира
(ADR 0068; потолки обновлены ADR 0138: 66/270/64/262/90/309/68/312 и 185/456,
10/10 `within`, matrix wall sum 1 249 s).

Порог не понижается без ADR; `cmake/check_ratchet.py` валит такую попытку.
Coverage-знаменатель — скомпилированный набор (`compile_commands.json`), а
не только исполненные файлы; устаревшие `.gcno` прежней конфигурации не
учитываются. Test-only источники инструментов (сегмент `tests/` или суффикс
`_test`/`_tests` под `tools/`) выводятся отдельной строкой `test-only` и не
входят в оцениваемые line/branch-доли, тогда как product-заголовки,
покрываемые test-объектами, остаются в скоре. Viewer-вьюеры собираются headless в CI: быстрый тир `viewers`
проверяет контракт, а канонический `coverage-com` конфигурирует все три
headless-вьювера, оценивает их модульные floor и применяет отдельный агрегатный
scope `com-viewers`; для COM без вьюверов сохраняется `com`, для non-COM — `-`.
Канонические измеренные значения, floor'ы, exclusions и история волн покрытия —
в [docs/agents/quality-gates.md](agents/quality-gates.md#coverage),
`quality/ratchet.tsv`, ADR 0058/0062/0063/0065/0078/0079/0094/0108 и
[`docs/adr/README.md`](adr/README.md). Тяжёлые тиры (`--tier sanitize`,
`--tier tidy`, `--tier viewers`, ночные fuzz/mutation/analyzer) и их
prerequisites описаны в [docs/agents/quality-gates.md](agents/quality-gates.md).

## 12. Источники

- Публичные заголовки: `include/nexigen/`.
- Контракты: `openspec/specs/`.
- [ADR и карта текущих решений](adr/README.md)
- Цели и зависимости сборки: `CMakeLists.txt`, `tools/CMakeLists.txt`.
- [Руководство по метрикам](metrics-guide.md)
- [Управление потоками и CPU](thread-management.md)
- [Trace Daemon](trace-daemon.md)
- [nexigen-observe](observe.md)
- [Трассировка требований безопасности](safety/traceability.md)

### Platform daemon observability (change `platform-daemon-observability`)

- **Identity and profile.** `SuiteManifest.exec_manager` (default
  `exec_manager`) and the required `recorder` section drive a single
  environment-isolated suite telemetry profile at
  `<artifacts_path>/<suite_id>/telemetry/{logging,metrics,tracing}.json`,
  generated after settings-digest verification and before the detached
  supervisor. RootFG apps get `--app-id`; non-recorder RootFG daemons get
  `--telemetry-settings`, `time_base.process` gets `--segment`, and the recorder
  gets `--config <instance_dir>/settings/recd.json`.
- **Fail-open spool.** `com::TelemetrySpool` is a bounded ring file (default
  16 MiB, 64-byte header/record headers, CRC-32C, four per-producer SPSC shards)
  with `Live`/`Buffering`/`Replaying` modes driven by the recorder's
  `RecorderStatus` heartbeat (500 ms, 2 s TTL). `ComLogger` and
  `ComMetricSink` accept an optional borrowed tap and replay stored frames
  with their original `TransportHeader` (original `publisher_id`/`sequence`),
  notifying once per chunk. `FileLogger`/`ComLogger`/`CompositeLogger`
  expose non-terminal `suspend()`/`resume()` for fork-safe supervisor launches.
- **Recorder.** `nexigen-recd` writes `<session_dir>/recorder.jsonl`, publishes
  `RecorderStatus`, loads `--config` with CLI precedence (`--no-events` opts out,
  events default true), attaches late to the time base via `TimeBaseReader` +
  `TimeBaseSessionBridge` + `bind_time_base_epoch`, and deduplicates frames by
  `(stream_kind, publisher_id)` and events by `(service, app_id, producer_epoch)`.
- **Daemons.** `nexigen-exec`, `nexigen-chronod`, `nexigen-sm`, and
  `nexigen-phmd` wire the suite logging/metrics profiles and spool through
  low-level adapters, register full per-daemon metric catalogues, publish no
  spans, and keep their durable artifacts (`execution_manager.jsonl`,
  `chrono.jsonl`, `sm-audit.log`, `phmd-faults.log`). `phmd` publishes typed
  `SecurityEvent` on run-scoped `Events`/`Schema` with S1 warning-log fallback.
  All five infrastructure executables are COM-only targets.
