# Использование nexigen::app::TelemetryCore

Приложению, прежде чем оно начнёт делать реальную работу, нужны четыре вещи, и приходят они в одном фиксированном порядке: источник времени, логгер, провайдер метрик, трейсер — плюс watcher сигналов, который превращает `SIGINT` в чистое завершение. `nexigen::app::TelemetryCore` — это то самое место, которое поднимает их все, сносит в обратном порядке и гарантирует порядок. Весь его смысл — сделать границу между «холодным стартом, один раз» и «горячим путём, ноль аллокаций» такой, чтобы её невозможно было нарушить, и сделать второй `TelemetryCore` в одном процессе невозможным в принципе.

## Необходимая подготовка

Статья написана для двух читателей. Обычному C++-системщику достаточно знать: что такое stateless-политика (тип, который называет типы и статические хуки), что такое `Result`/`Status` в духе `std::expected` (здесь ошибки — это значения, а не исключения), и идею того, что аргументы логгера пакуются на продюсере, а форматируются на потоке-потребителе. Контрибьютор nexigen уже знает термины глоссария — **телеметрия** (четыре потока: logs, metrics, traces, recorded transport events) — это не **наблюдаемость** (зонтик, который также охватывает диагностику, приёмники и запись); **`TelemetryCore`** — это ядро; **`Application`** — фасад, который им владеет. Каждый термин ниже — из глоссария, а не выдумка этой статьи.

## Ядро и фасад

`TelemetryCore` — это ядро, а не приложение. Оно владеет ровно пятью вещами и ничем больше:

- привязкой к базе времени (`chrono::TimeBaseClient` + `chrono::TimeBaseClock`),
- логгером,
- провайдером метрик,
- провайдером трейсера,
- watcher'ом сигналов.

`Application` — это отдельный, более высокий тип, который владеет `TelemetryCore` и добавляет командную строку, настройки, `com::Node`, каналы событий и опциональный надзор PHM/SM/EM. Нужно полноценное приложение — берёшь `Application`; нужно только «поднять телеметрию + время + сигналы» — инструмент, тест, обвязку на стороне демона — используешь ядро напрямую. Это намеренно разные типы, потому что ядро переиспользуемо там, где решения о жизненном цикле фасада — нет.

## Политика — единственное, что ты выбираешь

`TelemetryCore` — шаблон, и параметр шаблона — это единственное решение, которое принимает вызывающий: какие *компоненты телеметрии* использовать. Политика — это stateless-тип с тремя вложенными алиасами и тремя статическими хуками:

```cpp
// include/nexigen/app/telemetry_core.hpp — контракт
template <class Policy>
concept TelemetryCorePolicy =
    requires(std::optional<typename Policy::Logger>& logger,
             std::optional<typename Policy::MetricsSink>& metrics_sink,
             std::optional<typename Policy::TraceSink>& trace_sink,
             const logging::Settings& logging_settings,
             const metrics::Settings& metrics_settings,
             const tracing::Settings& tracing_settings,
             const TelemetryIdentity& identity) {
        typename Policy::Logger;
        typename Policy::MetricsSink;
        typename Policy::TraceSink;
        { Policy::emplace_logger(logger, logging_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { Policy::emplace_metrics_sink(metrics_sink, metrics_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { Policy::emplace_trace_sink(trace_sink, tracing_settings, identity) } noexcept
            -> std::same_as<core::Status>;
        { logger->bind_meter(static_cast<metrics::Meter*>(nullptr)) } noexcept
            -> std::same_as<core::Status>;
    };
```

Обрати внимание, чего *нет* среди компонентов политики: базы времени. Время — это обязательная стартовая зависимость, а не выбор — каждое приложение привязывается к опубликованной базе, и отсутствующая или непригодная база проваливает инициализацию ещё до создания логгера или провайдера. Готовые политики (`ConsolePolicy`, `FilePolicy`, `NullPolicy`, `Iceoryx2Policy`) лежат в `nexigen::app::policies`, так что большинство приложений свою и не пишут.

## Порядок сборки — это контракт времени жизни

`initialize(const Settings&)` строит всё в одном фиксированном порядке, и каждый шаг существует ради того, чтобы следующий мог безопасно упасть:

```
захватить владение сигналами  →  заблокировать SIGINT/SIGTERM/SIGHUP
  → привязать базу времени    (фундамент; падает первым, если демона нет)
  → создать логгер            (чтобы каждую последующую диагностику можно было логировать)
  → создать провайдер метрик
  → привязать метр logging/1  (self-metrics, до трассировки)
  → создать провайдер трейсера
  → запустить watcher сигналов (последним: ни одного воркера до блокировки сигналов)
```

```cpp
// include/nexigen/app/telemetry_core.hpp — initialize
if (!detail::signal_owner.compare_exchange_strong(no_owner,
        static_cast<const void*>(this), std::memory_order_acq_rel,
        std::memory_order_relaxed)) {
    return std::unexpected(core::ErrorCode::Conflict);   // уже кто-то владеет
}
sigset_t mask; /* SIGINT | SIGTERM | SIGHUP */
if (::pthread_sigmask(SIG_BLOCK, &mask, &previous_mask_) != 0) { /* освободить, SystemError */ }

if (const core::Status step = build_time_and_logging(settings); !step) return step;
if (const core::Status step = build_metrics(settings); !step) return step;
if (const core::Status step = bind_logging_meter(); !step) return step;
if (const core::Status step = build_tracing(settings); !step) return step;
if (const core::Status status = signals_.start(this, mask, settings.signal_thread); !status)
    return fail(status);
initialized_ = true;
```

Порядок — не рекомендация, а то, что делает гарантии завершения выполнимыми. Логгер создаётся вторым, чтобы сбой метрик или трассировки можно было *залогировать*, а не печатать. Watcher сигналов стартует последним, чтобы ни один поток-воркер не существовал до блокировки сигналов (воркеры наследуют заблокированную маску и не могут сами потребить `SIGINT`).

## Сбой — это откат, а не частичное состояние

Если падает любой шаг, ядро освобождает владение сигналами, восстанавливает прежнюю маску и сносит всё построенное в обратном порядке зависимостей, после чего возвращает статус. Состояния «наполовину инициализирован, но работает» не существует:

```cpp
// include/nexigen/app/telemetry_core.hpp — путь сбоя
[[nodiscard]] core::Status fail(core::Status status) noexcept {
    rollback();          // signals → tracer → sink → diagnostics → logger → metrics → time base
    return status;
}
```

Тонкое различие: воркер, у которого thread spec — `Required`, обязан применить свои атрибуты, иначе инициализация падает (без не-RT фолбэка); отказ при `BestEffort` принимается и всплывает в стартовом отчёте воркера.

## Один процесс — один владелец сигналов

Ядро — heap-only, некопируемое и неперемещаемое по структурной причине: у процесса может быть ровно один владелец сигналов, отслеживаемый единственным выровненным по кэш-линии атомиком.

```cpp
// include/nexigen/app/telemetry_core.hpp — процесс-глобальный guard
alignas(64) inline std::atomic<const void*> signal_owner{nullptr};
```

Второй `initialize` — любой политики — возвращает `Conflict`. Именно поэтому конструктор приватный, а `make_telemetry_core` — единственный путь создания; `TelemetryCore` на стеке или как static существовать не может.

```cpp
// include/nexigen/app/telemetry_core.hpp — фабрика
template <class Policy, std::size_t TracerCapacity = 256, std::size_t TracerThreads = 8>
[[nodiscard]] core::Result<std::unique_ptr<TelemetryCore<Policy, TracerCapacity, TracerThreads>>>
make_telemetry_core() noexcept {
    Type* const raw = new (std::nothrow) Type{};
    if (raw == nullptr) return std::unexpected(core::ErrorCode::SystemError);
    return std::unique_ptr<Type>{raw};
}
```

Ёмкости трейсера — это дефолты шаблона, а не ручка, за которую тянется приложение. `256` спанов × `8` трассируемых дорожек — значение, которое реально используют все потребители; тяжёлый трейсер поднимает его явно.

## Сигналы превращаются в причину остановки

Сигналы никогда не обрабатываются кодом приложения. Выделенный `SignalWatcher` владеет `signalfd` и одним потоком-воркером, опрашивает каждые 100 мс и переводит каждый сигнал в `StopReason`. `SIGPIPE` обрабатывает слой `Application`, а не ядро.

```cpp
// include/nexigen/app/telemetry_core.hpp — detail::SignalWatcher::run
template <class Target> void run(Target* target, std::stop_token token) noexcept {
    while (!token.stop_requested()) {
        pollfd descriptor{fd_, POLLIN, 0};
        const int ready = ::poll(&descriptor, 1, 100);
        if (ready <= 0) continue;                 // таймаут: перепроверить stop token
        signalfd_siginfo info{};
        if (::read(fd_, &info, sizeof info) != sizeof info) continue;
        if (info.ssi_signo == SIGINT)  target->request_stop(StopReason::Sigint);
        else if (info.ssi_signo == SIGTERM) target->request_stop(StopReason::Sigterm);
        else if (info.ssi_signo == SIGHUP)  target->request_stop(StopReason::Sighup);
    }
}
```

У `StopReason` одно правило: **первая причина побеждает.** `None` — это сентинел, а `request_stop` записывает первую причину через один CAS, так что поздний запрос уже не может её перезаписать:

```cpp
// include/nexigen/app/telemetry_core.hpp — request_stop
void request_stop(StopReason reason) noexcept {
    if (reason == StopReason::None) return;
    StopReason expected = StopReason::None;
    static_cast<void>(stop_reason_.compare_exchange_strong(
        expected, reason, std::memory_order_acq_rel, std::memory_order_relaxed));
}
```

`TimeBaseLost` — единственная причина с отдельным кодом выхода — `75`, — чтобы супервизор мог отличить «умер источник времени» от обычного самозавершения и придержать ретраи до возвращения демона.

## Цикл run — это твой tick плюс health-гейт

`run(Tick&&)` — цикл ядра, и на каждой итерации он делает две вещи: читает время и проверяет, что база времени ещё жива, затем вызывает твой tick.

```cpp
// include/nexigen/app/telemetry_core.hpp — run
template <class Tick> [[nodiscard]] StopReason run(Tick&& tick) noexcept {
    while (!stop_requested()) {
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (!now || !time_base_ ||
            time_base_->on_tick(now->nanoseconds()) == chrono::ClientState::Lost) {
            request_stop(StopReason::TimeBaseLost);
            break;
        }
        if constexpr (std::is_invocable_r_v<bool, Tick&>) {
            if (!tick()) { request_stop(StopReason::Requested); break; }
        } else {
            tick();
        }
    }
    return stop_reason();
}
```

Цикл не выполняет ни аллокаций, ни блокировок. Tick, возвращающий `bool`, запрашивает остановку хоста, когда даёт false; void-tick крутится до сигнала или явного `request_stop`.

## Shutdown дренит дважды

`shutdown()` — зеркало `initialize`, и он идемпотентен — деструктор вызывает его как страховку, а повторные вызовы после первого ничего не делают.

```cpp
// include/nexigen/app/telemetry_core.hpp — shutdown
if (!initialized_) return {};
bool expected = false;
if (!shutdown_started_.compare_exchange_strong(expected, true)) return {};
signals_.stop();
core::Status first{};
if (logger_) {
    capture_first(first, logger_->flush());
    log_shutdown_reason();                 // ровно одна финальная запись
    capture_first(first, logger_->flush());
}
quiesce_telemetry(first);                  // tracing → metrics → logger (последним)
chrono::TimeBaseClock::detach();           // база времени после последней доставки sink'а
time_base_.reset();
::pthread_sigmask(SIG_SETMASK, &previous_mask_, nullptr);
detail::signal_owner.store(nullptr, std::memory_order_release);
```

Логгер дренится и до, и после финальной записи — этот двойной drain и делает гарантию «каждая принятая запись сброшена» выполнимой даже для полностью заполненного ring. Трассировка гасится раньше метрик, чтобы её финальные обновления счётчиков попали в финальный harvest метрик, а логгер гасится последним, чтобы любой сбой ещё можно было залогировать.

## Хранилище переживает shutdown

Тонкое, но несущее свойство: `shutdown()` не уничтожает хранилище. Каждый sink, ring и провайдер остаются живы до уничтожения самого объекта `TelemetryCore`, поэтому хендл, выданный до shutdown, остаётся memory-safe. Меняется только *гейт аксессора*:

```cpp
// include/nexigen/app/telemetry_core.hpp — гейт аксессора
[[nodiscard]] core::Result<Logger*> logger() noexcept {
    if (!initialized_) return std::unexpected(core::ErrorCode::NotInitialized);
    return &*logger_;
}
```

`logger()`, `metrics()`, `meter()`, `tracer_for()` возвращают `NotInitialized` до инициализации и после начала shutdown. Аксессор `chrono()` — задокументированное исключение: у него нет канала ошибки, а возвращаемый хендл базы времени валиден только после успешного `initialize` и перестаёт работать на shutdown.

## Порядок объявления — это порядок сноса

Объявления членов — это контракт времени жизни, так что читателю не нужно угадывать, кто кого переживает:

```cpp
// include/nexigen/app/telemetry_core.hpp — порядок объявления
std::optional<chrono::TimeBaseClient> time_base_{};      // без зависимостей
std::optional<Logger> logger_{};                         // создаётся первым
std::optional<detail::DiagnosticForwarder<Logger>> diagnostics_{};
std::optional<MetricsSink> metrics_sink_{};
std::optional<metrics::MetricProvider> metrics_{};       // поверх sink'а
std::optional<TraceSink> trace_sink_{};
std::optional<TracerProvider> tracer_{};                 // поверх sink'а
detail::SignalWatcher signals_{};                        // останавливается первым
```

Снос в обратном порядке объявления освобождает каждый провайдер до его sink'а, а логгер — до провайдера, чьи счётчики он заимствует: погашенный логгер никогда не держит указатель в уничтоженный реестр.

## Полный пример

Минимальное использование ядра — без класса приложения и без файлов настроек: один `main`, который создаёт ядро, инициализирует его дефолтами, логирует, пишет метрику, гоняет несколько тиков и завершается:

```cpp
// examples/app/ex_app_lifecycle.cpp — прямой поток ядра
auto created = app::make_telemetry_core<SimplePolicy, 256, 8>();
if (!created) return fail("make_telemetry_core failed");
auto core = std::move(*created);

app::Settings settings{};
settings.chrono.segment_name = time_base.name();     // локальная база в примере
if (!core->initialize(settings)) return fail("initialize failed");

(*core->logger())->info("telemetry core ready");

auto meter = core->meter("demo", "1.0");
auto ticks = (*meter)->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                      metrics::AccessPolicy::Readable>("ticks");

const app::StopReason reason = core->run([&] { (*ticks)->inc(); if (++count == 3)
    core->request_stop(app::StopReason::Requested); });

if (!core->shutdown()) return fail("shutdown reported a flush failure");
```

Форма, которую стоит унести с собой: **create → initialize → run → shutdown**, где ядро владеет порядком с обеих сторон, а `StopReason` сообщает, почему оно завершилось.
