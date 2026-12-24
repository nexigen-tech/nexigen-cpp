# Использование nexigen::app::Application

Настоящее nexigen-приложение — это больше, чем логгер и метрика. Ему нужны командная строка, настройки, источник времени, транспортный узел, хендлы метрик, входы и выходы событий, а когда оно работает под сьютом — канал здоровья и связь с машиной состояний. `nexigen::app::Application<Policy>` — это единственный тип, который владеет всем этим в фиксированном порядке, чтобы `main` оставался достаточно маленьким для чтения. Его контракт — четыре глагола: **create → declare → run → shutdown**. Всё, что приложение *делает*, объявляется между `create` и `run`; всё, что оно *сообщает*, вытекает через `shutdown`.

## Необходимая подготовка

Написано для двух читателей. Обычному C++-системщику нужно знать: что такое stateless-политика (тип, называющий типы плюс статические хуки), что ошибки — это значения `Result`/`Status`, а не исключения, и что телеметрия — это четыре потока (logs, metrics, traces, recorded transport events), тогда как **наблюдаемость** — более широкий зонтик. Контрибьютор nexigen уже знает `TelemetryCore` (ядро, которым владеет этот фасад — см. `docs/telemetry-core.md`), политики и термины глоссария. Каждый термин ниже — из глоссария.

## Фасад и ядро

`Application` — это фасад; `TelemetryCore` — ядро, которым он владеет. Ядро поднимает телеметрию + время + сигналы и ничего больше. Фасад добавляет вокруг то, что нужно `main`:

```
create  ── CLI ── настройки ── режим базы времени ── SIGPIPE ── com::Node
       ── TelemetryCore::initialize ── consumer set ── supervision
declare ── counter / gauge / histogram / subscribe / publish
run     ── цикл (событийный или циклический)
shutdown── дренаж телеметрии, восстановление SIGPIPE
```

Разделение важно, потому что два типа переиспользуются по-разному: `TelemetryCore` — переиспользуемое ядро, которым инструмент или тест может владеть напрямую; `Application` — полный рантайм, который использует приложение.

## `create` делает всё холодным, за один вызов, fail-fast

```cpp
// include/nexigen/app/application.hpp — фабрика
template <class Policy> class Application {
public:
    static constexpr std::size_t max_subscriptions = 16U;

    [[nodiscard]] static core::Result<std::unique_ptr<Application>, ApplicationCreateError>
    create(int argc, const char* const argv[], std::string_view app_name,
           TimeBaseMode mode = TimeBaseMode::External) noexcept;
```

`create` выполняет каждый холодный шаг по порядку и возвращает `ApplicationCreateError` на первом сбое, так что ничего не остаётся наполовину построенным:

1. разобрать командную строку (или собрать дефолты),
2. потребовать непустой канонический `app_id`,
3. выбрать режим базы времени,
4. установить guard `SIGPIPE`,
5. создать `com::Node`,
6. инициализировать `TelemetryCore`,
7. подготовить consumer set событий,
8. построить опциональный supervision.

Второй живой `Application` возвращает `Conflict` — `TelemetryCore` захватывает процесс-глобальное владение сигналами, а у процесса ровно один владелец. Объект heap-owned, некопируемый и неперемещаемый, потому что его адрес подпирает вложения WaitSet и заимствованные хендлы продюсера, которые возвращает `publish`.

### Настройки и их порядок разрешения

Настройки разрешаются в фиксированном порядке:
`встроенные значения по умолчанию → файлы снимка/каталога настроек → узкие
документированные переопределения окружения → CLI-переопределения`. Каталог
`-s/--settings <dir>` опционален: при его наличии `AppSettingsPaths` отображает
его в шесть фиксированных файлов — `logging.json`, `metrics.json`,
`tracing.json`, `chrono.json`, `supervision.json` и `application.json`; при
отсутствии каталога все шесть путей остаются пустыми. Без `--settings`
приложение всё равно применяет встроенные значения по умолчанию и узкие
переопределения окружения из документации соответствующей подсистемы (например,
`NEXIGEN_LOG_LEVEL` или `NEXIGEN_METRICS_COLLECT_INTERVAL_NS`); прочие переменные
игнорируются, а интервал сбора метрик в standalone-режиме по умолчанию остаётся
одной секундой, если переопределение не задало другой. Явный `NEXIGEN_LOG_LEVEL`
в окружении ребёнка перекрывает значение из снимка, а CLI `--log-level` перекрывает
и снимок, и окружение. Файловый загрузчик `load_app_settings(paths, out,
apply_environment)` поддерживает `apply_environment = false`, чтобы execution
manager собирал снимок из одних файлов без влияния собственного окружения.

### Идентичность обязательна

```cpp
// include/nexigen/app/application.hpp — гейт идентичности
if (settings.app_id.empty()) {
    std::fprintf(stderr, "app: --app-id is required (or launch through the suite manifest)\n");
    return std::unexpected(ApplicationCreateError{core::ErrorCode::InvalidArgument});
}
```

`app_id` — это 16-байтовый код, штампуемый в каждый кадр телеметрии и каждый заголовок события. Он приходит из `--app-id` или suite-манифеста, и фолбэка на имя приложения или скомпилированный тег нет.

### База времени по умолчанию — `External`

`External` привязывается к опубликованной базе и падает, когда пригодной нет; `Embedded` публикует локальную базу для примеров и тестов и должен выбираться явно. `SIGPIPE` ставится в `SIG_IGN` до создания node, логгера или портов и восстанавливается после shutdown, так что запись в консоль в закрытый пайп сообщает `EPIPE`, а не убивает процесс.

## Два режима run

`run()` — событийный цикл; `run(tick)` — циклический.

```cpp
// include/nexigen/app/application.hpp — run() и run(tick)
[[nodiscard]] core::Result<StopReason> run() noexcept {
    if (!infra_ || shutdown_done_) return std::unexpected(core::ErrorCode::NotInitialized);
    if (!diagnostics_.empty()) return std::unexpected(core::ErrorCode::InvalidArgument);
    // ... гоняет TelemetryCore::run, дренит подписки и ждёт 100 мс
}

template <class Tick> [[nodiscard]] core::Result<StopReason> run(Tick&& tick) noexcept {
    // ... дренит подписки, затем вызывает tick(); без ожидания, темп задаёт tick
}
```

Оба входят в цикл только когда ни одно объявление не записало диагностику. `run()` ждёт на consumer set с таймаутом 100 мс, так что простаивающее приложение всё равно замечает запрос остановки; `run(tick)` вызывает `tick()` на каждой итерации без ожидания, так что циклическое приложение (генератор, контур управления) задаёт темп само, продолжая получать события.

## Объявление инструментов и портов

Между `create` и `run` приложение объявляет, что оно меряет и чем обменивается. Каждое неудачное объявление удерживается как диагностика, и `run` отказывается стартовать на любой ошибке — частично объявленное приложение никогда не запускается.

```cpp
// include/nexigen/app/application.hpp — поверхность объявления
[[nodiscard]] Counter*   counter(std::string_view name, std::string_view unit = {}) noexcept;
[[nodiscard]] Gauge*     gauge(std::string_view name, std::string_view unit = {}) noexcept;
[[nodiscard]] Histogram* histogram(std::string_view name, std::span<const double> bounds,
                                   std::string_view unit = {}) noexcept;
template <class T, class Callback> requires com::concepts::EventPayload<T>
bool subscribe(std::string_view service, Callback&& callback) noexcept;
template <class T> requires com::concepts::EventPayload<T>
[[nodiscard]] com::EventProducer<T>* publish(std::string_view service) noexcept;
```

Инструменты принадлежат провайдеру; возвращённые указатели заимствованы и валидны до уничтожения `Application`. Метр создаётся лениво на первом запросе инструмента. Подписка принимает любой trivially-copyable payload, запускает колбэк на потоке `run()` (последовательно, поэтому колбэки должны быть короткими) и сообщает о транспортных потерях через логгер по умолчанию или через явный колбэк `on_loss`. `publish` возвращает продюсера, чьи заголовки несут `app_id`; есть перегрузки для явного `com::ChannelConfig` и колбэка потерь.

## Supervision опционален и включается снимком или окружением

Execution Manager записывает `supervision.json` в снимок запуска приложения с
Function Group приложения в поле `function_group`. `create` включает supervision,
когда непусто `supervision.function_group` загруженного снимка **или** непуста
устаревшая переменная `NEXIGEN_FUNCTION_GROUP`; при обоих значениях приоритет у
группы из снимка. Когда оба пусты, хендлы PHM/SM/EM не создаются и приложение
работает как обычный рантайм без надзора. При активном suite run scope
(`NEXIGEN_RUN_ID`) имена каналов выводятся через `com::RunScope` —
`Nexigen/<run_id>/PHM/<app_id>`,
`Nexigen/<run_id>/PHM/<app_id>/health`,
`Nexigen/<run_id>/EM/State/<app_name>`,
`Nexigen/<run_id>/SM/Status` и
`Nexigen/<run_id>/SM/TriggerIn`; пустой/некорректный run id или override вне
`Nexigen/<run_id>/...` отклоняется в `Application::create` с
`InvalidArgument`. Standalone-режим без run id сохраняет явные/unscoped имена.
Поверхность репортинга — несколько passthrough:

```cpp
// include/nexigen/app/application.hpp — supervision reporting
[[nodiscard]] bool supervised() const noexcept;
[[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept;
[[nodiscard]] com::Status report_health(phm::HealthState state) noexcept;
[[nodiscard]] com::Status report_ready() noexcept;
[[nodiscard]] com::Result<sm::GroupStatePayload> group_state() const noexcept;
[[nodiscard]] com::Result<sm::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept;
```

Первые три — неблокирующие транспортные записи, безопасные в tick; `group_state()` читает опубликованное состояние Function Group у State Manager без поллинга; `trigger()` блокирует до своего таймаута, поэтому ему не место в real-time tick. Каждый возвращает `com::Error::InvalidState`, когда supervision выключен.

## Типовые примеры

### 1. Минимальное standalone-приложение

Самый маленький осмысленный `main`: встроенная база времени (демон не нужен), идентичность из командной строки, одна метрика, одна подписка, один выход.

```cpp
// приёмник на подписках
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/iceoryx2_policy.hpp>

using Policy = nexigen::app::policies::Iceoryx2Policy<'Q', 'S', 'T', 'R'>;
using Signal = /* trivially-copyable payload */;

int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(
        argc, argv, "quickstart", nexigen::app::TimeBaseMode::Embedded);
    if (!created) return 1;      // ошибка: плохие опции / нет --app-id
    if (!*created) return 0;     // напечатан --help, успешный null
    auto app = std::move(*created);

    auto processed = app->counter("signals_processed");
    auto output    = app->publish<Signal>("Nexigen/Example/Quickstart/Out");
    auto logger    = app->logger();

    app->subscribe<Signal>("Nexigen/Example/Quickstart/In", [&](const Signal& in) {
        static_cast<void>(output->publish_now(Signal{in.sequence, in.value * 2.0}, 0x2001U));
        processed->inc();
        (*logger)->info("seq={} in={} out={}", in.sequence, in.value, in.value * 2.0);
    });

    const auto reason = app->run();
    if (!reason) { static_cast<void>(app->shutdown()); return 1; }
    const auto status = app->shutdown();
    return status ? nexigen::app::exit_code(*reason) : 1;
}
```

Это каноническая форма — `examples/app/ex_app_quickstart.cpp` — и она упражняет всю поверхность: идентичность, счётчик, выход, логгер, подписку, `run`, `shutdown` и маппинг `exit_code`.

### 2. Циклическое приложение

Генератор, который выдаёт работу в своём темпе, использует `run(tick)` вместо `run()`:

```cpp
int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "generator");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    auto* out = app->publish<Sample>("Nexigen/Example/Samples");
    auto* produced = app->counter("samples_produced");

    const auto reason = app->run([&] {           // темп задаёт tick
        out->publish_now(next_sample());         // доменная работа
        produced->inc();
        // tick, возвращающий bool, запрашивает остановку, когда даёт false
    });

    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

Циклический вход дренит подписки на каждой итерации, а затем вызывает tick без ожидания, так что приложение и получает события, и задаёт темп собственной работе.

### 3. Приложение под надзором

Под сьютом тот же `create` строит и supervision, потому что снимок `supervision.json` несёт `function_group` (устаревшая `NEXIGEN_FUNCTION_GROUP` служит только fallback) — без ручной обвязки node или канала здоровья:

```cpp
int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "sim_receiver");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    (void)app->report_ready();                  // после собственной инициализации и pinning

    app->subscribe<Vector>("Nexigen/Simulation/Vectors", [&](const Vector& v) {
        (void)app->report_checkpoint(2);        // alive/logical/deadline progress
    });

    const auto reason = app->run([&] {
        if (auto state = app->group_state(); state && std::string_view(state->state) == "SafeState")
            (void)app->report_health(nexigen::phm::HealthState::Warning);
    });

    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

Каналы checkpoint/health/readiness выводятся из `app_id` и активного run scope (`Nexigen/<run_id>/...` в suite, явные/unscoped имена только в standalone); `report_checkpoint` и `report_health` неблокирующие и безопасны в tick, `report_ready` публикует readiness EM один раз, а `group_state()` читает опубликованное состояние `Nexigen/<run_id>/SM/Status` у State Manager.

### 4. Приложение только с консолью

Для инструмента или офлайн-проверки COM-free политика держит линковку лёгкой:

```cpp
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/console_policy.hpp>

using Policy = nexigen::app::policies::ConsolePolicy;

int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(argc, argv, "check");
    if (!created || !*created) return 1;
    auto app = std::move(*created);

    auto logger = app->logger();
    (*logger)->info("check starting");
    const auto reason = app->run();
    (void)app->shutdown();
    return reason ? nexigen::app::exit_code(*reason) : 1;
}
```

`ConsolePolicy`, `FilePolicy` и `NullPolicy` — готовые COM-free политики; `Iceoryx2Policy` живёт в своём заголовке и требует `NEXIGEN_ENABLE_COM`.

## Форма, которую стоит унести с собой

`Application` — это явная последовательность: **create → declare → run → shutdown**. `create` — единственный холодный вызов, который поднимает всё; `declare` — где приложение говорит, что меряет и чем обменивается; `run` — цикл, событийный или циклический; `shutdown` дренит и возвращает причину. Гейт диагностики между `declare` и `run` и делает частично объявленное приложение невозможным — оно либо объявляет всё, что нужно, либо не стартует вовсе.


## Фазы жизненного цикла и ранний репортер

`ApplicationPhase` задаёт словарь `Created`/`Initializing`/`Initialized`/`Running`/`Terminating`/`Terminated`/`Failed`, а `ApplicationLifecycleEvent` — фиксированный 192-байтный `Message` с именем приложения, `AppId`, pid, фазой, последовательностью, `CLOCK_MONOTONIC_RAW`-меткой и ограниченным описанием. `ApplicationLifecycleReporter` создаётся после `com::Node` и до `TelemetryCore::initialize`, публикует `Created` и `Initializing` в `Nexigen/<run_id>/EM/State/<app>` и не блокирует запуск при ошибке. `report_initialized()` публикует `Initialized`, `report_ready()` — `Running` вместе с readiness, `report_failed()` — `Failed` с причиной; `shutdown()` публикует `Terminating`, затем best-effort `Terminated`. Периодического heartbeat фазы нет; EM остаётся владельцем жизненного цикла, публикует строку в `EM/Status` и пишет `event=app_phase`.
