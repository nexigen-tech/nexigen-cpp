# `app`: точка сборки приложения

`nexigen::app` — прикладной слой L3. Он не двигает данные и не управляет процессами; он собирает приложение из подсистем, задаёт порядок инициализации и остановки, владеет обработкой сигналов и телеметрической раскладкой. Если `core` — фундамент, то `Application<Policy>` — фасад, который владеет `TelemetryCore<Policy>` и добавляет к нему командную строку, настройки, транспортный узел, события и опциональную супервизию.

Ядро модуля (`TelemetryCore<Policy>`, настройки, CLI, раскладка) не зависит от `com`. Фасад `Application<Policy>` и `Iceoryx2Policy` собираются только при `NEXIGEN_ENABLE_COM=ON` и используют `com`/`phm`/`sm`; готовые COM-free политики (`ConsolePolicy`, `FilePolicy`, `NullPolicy`) работают без COM.

## Ответственность

- Разбор командной строки: `parse_command_line`, `CommandLineOptions`, `CommandLineError`, `CommandLineDiagnostic`. `-h/--help` короткозамыкает разбор. `-s/--settings` задаёт каталог настроек, `-lgl/--log-level` — уровень лога, `-an/--app-name` — длинное имя, `-ai/--app-id` — 16-байтовый код для кадров; EM передаёт `--app-id` ребёнку.
- Слияние настроек: `app::Settings` и `AppSettingsPaths` собирают `logging`, `metrics`, `tracing`, `chrono`, `supervision` и `application` (пул фоновых CPU) из шести файлов настроек (`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`, `application.json`) и env-переопределений.
- Идентичность запуска: `RunIdentity` читает `NEXIGEN_RUN_ID`, `NEXIGEN_EXEC_DIR`, `NEXIGEN_INSTANCE_ID`, `NEXIGEN_INSTANCE_DIR`; `telemetry_layout`/`TelemetryPaths` отображают её в пути metrics/traces/chrono. `TelemetryIdentity` передаёт политике пару `app_name` + `app_id`.
- `TelemetryCore<Policy>` — heap-only сервис, создаваемый только через `make_telemetry_core<Policy, 256, 8>()`. Владеет time base (`TimeBaseClient`/`TimeBaseClock`), логгером, провайдером метрик, провайдером трейсинга и сигнальным watcher'ом; монопольно владеет `SIGINT`/`SIGTERM`/`SIGHUP` через `signalfd`, выполняет `run(tick)`, фиксирует причину остановки и освобождает ресурсы в обратном порядке.
- `Application<Policy>` — фасад для минимальных приложений: `create`/`run`/`run(tick)`/`shutdown`, инструменты (`counter`/`gauge`/`histogram`) и один лениво созданный app-meter, `logger()`, `meter()`, `tracer_for()`, до 16 подписок одного payload-типа, опциональные выходы, накопление диагностики и обязательный `app_id`.
- `StopReason` — причина остановки: запрос, `SIGINT`/`SIGTERM`/`SIGHUP`, потеря time base.
- `app::exit_code(reason)` — единая таблица кодов выхода: штатные причины дают 0, потеря time base — 75, `None` — 1.

### Причины остановки и коды выхода

| `StopReason` | Источник | `app::exit_code` |
|---|---|---|
| `Requested` | `TelemetryCore::request_stop()` / `Application` с false-tick | 0 |
| `Sigint` | `SIGINT` через `signalfd` | 0 |
| `Sigterm` | `SIGTERM` через `signalfd` | 0 |
| `Sighup` | `SIGHUP` через `signalfd` | 0 |
| `TimeBaseLost` | внешняя база времени пропала | 75 |
| `None` | `run()` ещё не завершился | 1 |

- Диагностика переходов: `DiagnosticBinding` + `DiagnosticForwarder<Logger>`; до появления логгера — `BootstrapDiagnostics` в stderr.

## Ключевые типы

| Тип | Роль |
|---|---|
| `parse_command_line` / `CommandLineOptions` | холодный разбор аргументов |
| `Settings` / `AppSettingsPaths` | агрегат подсистем и шесть путей источников |
| `RunIdentity` / `TelemetryPaths` | идентичность запуска из `NEXIGEN_*` и пути metrics/traces |
| `TelemetryIdentity` | пара `app_name` + `app_id` для хуков политики |
| `TelemetryCore<Policy>` | владелец телеметрии, time base, сигналов и runtime-цикла |
| `make_telemetry_core<Policy>()` | единственный способ создать `TelemetryCore` |
| `Application<Policy>` | фасад приложения поверх `TelemetryCore<Policy>` |
| `ApplicationCreateError` | код ошибки, диагностический текст и исходный `com::Error` |
| `StopReason` | причина остановки |
| `TimeBaseMode` | `External` (по умолчанию) или явный `Embedded` |
| `DiagnosticBinding` / `DiagnosticForwarder` | переходы подсистем в логгер |
| `BootstrapDiagnostics` | диагностика до старта логгера |

## Политика

Политика — stateless-тип с тремя вложенными типами и тремя статическими хуками:

```cpp
struct FilePolicy {
    using Logger = nexigen::logging::FileLogger<>;
    using MetricsSink = nexigen::metrics::JsonFileMetricSink;
    using TraceSink = nexigen::tracing::JsonFileTraceSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const logging::Settings& settings,
                                       const TelemetryIdentity& identity) noexcept;
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings& settings,
                                             const TelemetryIdentity& identity) noexcept;
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out,
                                           const tracing::Settings& settings,
                                           const TelemetryIdentity& identity) noexcept;
};
```

Политика не хранит состояние: она вызывается один раз на инициализации и конструирует компоненты в `std::optional`. Именно здесь приложение выбирает, куда писать: файл, консоль, iceoryx2-кадры или null. Готовые политики дополнительно принимают необязательный `const runtime::CpuSet& background_cpus = {}` — пул фоновых CPU применяется к writer'у логгера. Time base не является компонентом политики: это обязательная зависимость, к которой прикрепляется каждое приложение.

`TelemetryIdentity` несёт два поля: длинное `app_name` для файловых стоков и короткий `core::AppId` для кадров. `Settings::app_id` заполняется из `-ai/--app-id`; EM передаёт его ребёнку из манифеста. `Application::create` требует непустой `app_id` и не подставляет имя приложения; прямой `TelemetryCore` с пустым `app_id` оставляет политике её собственный fallback (например, compile-time tag `A..D` у `Iceoryx2Policy`). Валидный id — 1–16 символов `A-Z`, `a-z`, `0-9`, `_`, `-`.

```cpp
auto created = nexigen::app::make_telemetry_core<FilePolicy, 256, 8>();
if (!created) {
    return 1;
}
auto core = std::move(*created);

auto settings = nexigen::app::Settings::create("demo");
settings.logging.options.log_root_directory = "/var/log/nexigen/demo";
settings.metrics.sink.path = "/var/log/nexigen/demo/metrics.jsonl";
settings.tracing.sink.path = "/var/log/nexigen/demo/traces.jsonl";
settings.chrono.segment_name = "/nexigen-timebase";

if (!core->initialize(settings)) {
    return 1;
}

auto logger = core->logger();
if (!logger) {
    return 1;
}
(*logger)->info("ready");
auto reason = core->run([&] { /* один такт */ });
if (!core->shutdown()) {
    return 1;
}
```

### Готовые политики

В `include/nexigen/app/policies/` лежат готовые stateless-политики:

| Политика | Куда пишет | Зависимости |
|---|---|---|
| `app::policies::ConsolePolicy` | консоль: лог в fd 1/2, метрики и спаны в console-sink | `nexigen::app` |
| `app::policies::FilePolicy` | JSONL: лог в `log_root_directory`, метрики/трейсы в `settings.sink.path` | `nexigen::app` |
| `app::policies::NullPolicy` | никуда (бенчмарки, тесты) | `nexigen::app` |
| `app::policies::Iceoryx2Policy<A,B,C,D>` | всё в iceoryx2: `LogFrame`, `MetricFrame`, `SpanFrame` | `nexigen::app` + `nexigen::logging_com`, `nexigen::metrics_com`, `nexigen::tracing_com`, `nexigen::com` |

Базовые политики подключаются через конкретные заголовки `<nexigen/app/policies/console_policy.hpp>`, `<nexigen/app/policies/file_policy.hpp>` и `<nexigen/app/policies/null_policy.hpp>` (umbrella `policies.hpp` удалён в ADR 0122). Iceoryx2-политика — отдельный заголовок `<nexigen/app/policies/iceoryx2_policy.hpp>`, потому что требует `NEXIGEN_ENABLE_COM=ON`; она держит один общий `com::Node` для metric/trace-sink'ов, а логгер создаёт свой node сам. Эффективный `app_id` берётся из runtime-настроек; четыре template-символа — только fallback для standalone-приложений и тестов.

`FilePolicy` требует, чтобы в `app::Settings` были заданы `logging.options.log_root_directory`, `metrics.sink.path` и `tracing.sink.path`; пустой путь — ошибка инициализации соответствующего sink'а. `ConsolePolicy` и `NullPolicy` работают с настройками по умолчанию.

Примеры: `examples/app/ex_app_wait_loop.cpp` — `TelemetryCore` с console, `examples/app/ex_app_wait_loop_iceoryx2.cpp` — все три потока в iceoryx2 (собирается при `NEXIGEN_ENABLE_COM=ON`). Контракт политик — `openspec/specs/app/policies/spec.md`. Тесты: `tests/app/policies_test.cpp` (Console/File/Null) и `tests/app/policies_com_test.cpp` (Iceoryx2, log/metric/trace frames). У `Iceoryx2Policy` есть необязательный `NodeProvider` (по умолчанию `SharedNodeProvider` с process-wide node); тест подставляет провайдер, возвращающий `nullptr`, и проверяет `SystemError`.

### Ожидание данных вместо busy-loop

`examples/app/ex_app_wait_loop.cpp` показывает минимальное приложение на `TelemetryCore`, которое не крутит `run` вхолостую: producer-поток складывает события в очередь, а tick ждёт их на `std::condition_variable` с таймаутом 100 мс. Таймаут нужен, чтобы `run` успевал заметить `SIGINT`/`SIGTERM` и потерю time base. На каждое событие приходят лог, счётчик и спан; `chrono::Timestamp` события берётся из `Timestamp::now()`.

Это переносимый вариант без COM. В COM-сборке `Application<Policy>` предоставляет готовый `run()` поверх `EventConsumerSet`/`WaitSet` с тем же таймаутом, а `TelemetryCore` (logger, meter, tracer, shutdown) остаётся тем же.

## `Application<Policy>`: минимальное приложение

`Application<Policy>` создаётся холодным `create(argc, argv, app_name, mode)`: разбирает опции, загружает настройки из каталога или собирает значения по умолчанию, выбирает time base (`External` по умолчанию или явный `Embedded`), ставит `SIGPIPE` в `SIG_IGN`, создаёт `com::Node`, инициализирует `TelemetryCore<Policy>`, готовит набор consumer'ов и опциональную супервизию. Затем между `create` и `run` объявляются инструменты, подписки и выходы; `run()` не стартует, если хотя бы одна декларация записала диагностику: ошибки копятся в `diagnostics()` и возвращаются как `InvalidArgument`.

```cpp
#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/policies/iceoryx2_policy.hpp>
#include <nexigen/app/detail/iceoryx2_policy_impl.hpp>
#include <nexigen/metrics/counter.hpp>

using Policy = nexigen::app::policies::Iceoryx2Policy<'Q', 'S', 'T', 'R'>;
using Signal = /* trivially copyable payload */;

auto created = nexigen::app::Application<Policy>::create(
    argc, argv, "quickstart", nexigen::app::TimeBaseMode::Embedded);
if (!created) return 1;
if (!*created) return 0; // --help
auto app = std::move(*created);
auto processed = app->counter("signals_processed");
auto output = app->publish<Signal>("Nexigen/Example/Quickstart/Out");
app->subscribe<Signal>("Nexigen/Example/Quickstart/In", [&](const Signal& in) {
    static_cast<void>(output->publish_now(Signal{in.sequence, in.value * 2.0}, 0x2001U));
    processed->inc();
});
const auto reason = app->run();
const auto status = app->shutdown();
if (!reason || !status) return 1;
return nexigen::app::exit_code(*reason);
```

`--app-id` обязателен и приходит из `--app-id` или suite-манифеста; fallback на имя приложения убран. `Embedded` нужен только для standalone examples/tests; production использует `External` и опубликованную базу `nexigen-chronod`. Пользовательская политика подключает `nexigen/app/detail/application_impl_definitions.hpp` и определения политики в TU, который инстанцирует `Application<Policy>`; встроенные политики инстанцируются библиотекой.

Готовый пример: `examples/app/ex_app_quickstart.cpp` — тело `main` не длиннее 30 строк. Запуск:

```bash
./ex_app_quickstart --app-id QSTRT
```

Запись через `nexigen-recd`:

```bash
nexigen-recd --session-root ./recordings \
  --service-metrics nexigen/metrics/stream \
  --service-traces nexigen/trace/stream \
  --event-service Nexigen/Example/Quickstart/In \
  --event-service Nexigen/Example/Quickstart/Out
```

## Порядок инициализации и остановки

Инициализация (`TelemetryCore::initialize`): **захват сигналов и блокировка `SIGINT`/`SIGTERM`/`SIGHUP` → time base → логгер → провайдер метрик → привязка logging/1 метра → провайдер трейсинга → watcher**. Time base обязателен: без него файловый sink не получит UTC, а `run` не сможет проверить потерю базы. Логгер создаётся первым, чтобы последующие шаги могли сообщать о проблемах. Watcher стартует последним, чтобы ни один воркер не родился до блокировки сигналов.

Остановка (`TelemetryCore::shutdown`): **watcher → финальная запись в лог → `tracer.quiesce()` → `metrics.quiesce()` → `logger.flush()` → `logger.quiesce()` → `TimeBaseClock::detach()`**. Затем восстанавливаются прежняя маска сигналов и `SIGPIPE`, а `Application` освобождает process-global владение сигналами.

`shutdown()` не уничтожает провайдеры и sink'и: он останавливает их (quiesce), а память освобождает только деструктор `TelemetryCore`/`Application`. Поэтому выданные ранее хэндлы остаются memory-safe до конца `main`. После shutdown запись метрик принимается, но не собирается; спаны отвечают `NotInitialized`; записи лога дропаются; `telemetry core`-аксессоры (`logger()`, `meter()`, `tracer_for()`) больше не выдают компоненты.

## Сигналы

`TelemetryCore` блокирует `SIGINT`, `SIGTERM` и `SIGHUP` до старта воркеров и создаёт `signalfd`-watcher. Все три сигнала завершают приложение штатно: `run()` возвращает соответствующую причину, `shutdown()` дренирует телеметрию, а `app::exit_code` даёт 0. Потеря time base остаётся отдельным кодом 75. Только один экземпляр `TelemetryCore` может быть инициализирован в процессе; второй `initialize` возвращает `ErrorCode::Conflict`. Это защищает от двух владельцев сигналов и двух наборов подсистем. `Application` дополнительно ставит `SIGPIPE` в `SIG_IGN` до создания узла/логгера/портов и восстанавливает прежнюю диспозицию после quiesce (в том числе при ошибке `create`), чтобы запись в закрытый терминал/pipe возвращала `EPIPE`, а не убивала процесс.

## Диагностика переходов

Подсистемы не знают о логгере. Они сообщают о переходах через `core::DiagnosticBinding` (16 байт, borrowed, null = no-op): `DiagnosticSource`, `DiagnosticKind`, `ErrorCode`. Приложение подставляет `app::detail::DiagnosticForwarder<Logger>`. Эмиссия — только холодный путь и только на переход (`Started`, `Degraded`, `Recovered`, `Quiesced`). До появления логгера провал attach time base пишется `BootstrapDiagnostics` в stderr.

Runtime-пути не читают `CLOCK_REALTIME`: метрики резолвят UTC через `TimeBaseClock` и несут `utc_resolved`; trace-демон использует attached time base, а startup-offset — только как fallback, отчитываясь один раз.

## Связи

```text
main
  |
  +-- parse_command_line -> Settings
  +-- Application<Policy>::create
        |
        +-- TelemetryCore<Policy> (make_telemetry_core)
        |     +-- chrono::TimeBaseClient/Clock
        |     +-- Policy::emplace_logger
        |     +-- Policy::emplace_metrics_sink -> metrics::MetricProvider
        |     +-- Policy::emplace_trace_sink -> tracing::TracerProvider
        |     +-- signalfd watcher
        |     +-- run(tick) / shutdown()
        +-- com::Node, subscriptions / outputs
        +-- optional PHM/SM/EM supervision
        +-- SIGPIPE guard
```

`app` — единственный владелец подсистем телеметрии. `TelemetryCore` можно использовать напрямую для инструментов и тестов; `Application` добавляет то, что нужно `main`. `exec` использует `app` для запуска приложений, но не тянет `com` в незагеймленное ядро. `hub` читает артефакты, которые создаёт приложение/EM.

## Контракты и границы

- `TelemetryCore` создаётся только фабрикой `make_telemetry_core`; конструктор приватный, автоматические/статические объекты невозможны.
- `Application` heap-only, non-copyable и non-movable: его адрес держат WaitSet-вложения и заимствованные producer-хэндлы.
- Один инициализированный экземпляр `TelemetryCore` на процесс; второй — `Conflict`.
- Time base обязателен; без него инициализация падает до создания логгера. `External` — режим по умолчанию, `Embedded` выбирается явно.
- `shutdown()` идемпотентен; повторный вызов ничего не делает; деструктор вызывает его как страховку.
- Политика stateless; хуки `noexcept` и возвращают `core::Status`; пустой `app_id` политика может трактовать как свой fallback, но `Application::create` требует явный id.
- Ядро `app` не зависит от `com`; `Application` и COM-sink'и подключаются отдельными целями/политиками.
- `AppSettingsPaths` задаёт шесть локаций settings-JSON; пустая локация отключает файловый источник.
- `RunIdentity` не угадывает значения из cwd/hostname/pid; только явные `NEXIGEN_*`.

## Capabilities

`application`, `command-line`, `settings`, `telemetry-layout`, `runtime`, `policies`, `supervision`.

## Читать дальше

- [`docs/application.md`](../application.md) — `Application<Policy>`: четыре глагола и примеры.
- [`docs/telemetry-core.md`](../telemetry-core.md) — `TelemetryCore<Policy>`: политика, порядок сборки и shutdown.
- [`docs/architecture.md`](../architecture.md), раздел 4.8 — полный порядок и диаграмма.
- [`platform.md`](platform.md) — место `app` в трёх плоскостях.
- [`core.md`](core.md), [`chrono.md`](chrono.md), [`logging.md`](logging.md), [`metrics.md`](metrics.md), [`tracing.md`](tracing.md).
- Спецификации: `openspec/specs/app/*`.
