# Использование nexigen::chrono из приложения

Приложение спрашивает время тремя разными способами, и стоят они по-разному. Логгер, штампующий запись, имеет около 20 наносекунд — слишком мало для `clock_gettime`. Управляющий цикл, измеряющий интервал, имеет микросекунды и может позволить себе настоящее чтение часов. Отчёт или экспорт нуждается в UTC, который на горячем пути не читают вовсе. Весь смысл `nexigen::chrono` — три инструмента по цене этих трёх задач, и заставить вас тянуться к дешёвому там, где дешёвого достаточно.

## Дешёвый инструмент и холодный инструмент

Правило, следующее из этих трёх цен, — одно предложение: на пути записи единственный разрешённый источник времени — калиброванный штамп; везде остальных — читай часы. Дешёвый инструмент — `StampSource`: объект на одного продюсера, который превращает счётчик циклов CPU в монотонные наносекунды одним умножением и сдвигом, без syscall. Холодный инструмент — `Timestamp`: 8-байтное значение из `Timestamp::now()`, глубиной в один vDSO `clock_gettime`. Задача библиотеки — сделать эту границу настолько очевидной, чтобы вы никогда не тянулись к дорогому на горячем пути.

`Timestamp` — ответ на вопрос «который час, ровно один раз, когда я могу позволить себе чтение часов». Это 8-байтное тривиально-копируемое значение монотонных-raw наносекунд. `Timestamp::now()` — один vDSO `clock_gettime`: дёшево, но не бесплатно, поэтому это вызов холодного пути. Его арифметика защитная: вычитание более позднего мгновения из более раннего сатурируется в ноль, а не заворачивается, так что перепутанное сравнение — громкий баг, а не тихий.

```cpp
// include/nexigen/chrono/timestamp.hpp — холодное чтение
core::Result<Timestamp> Timestamp::now() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return Timestamp{static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                     static_cast<std::uint64_t>(ts.tv_nsec)};
}
```

Инструмент горячего пути — другая вещь. `StampSource::sample()` не спрашивает ядро, который час; он это предсказывает — `ns = mono_anchor_ns + ((ticks - tsc_anchor) * scale >> 20)` — по счётчику циклов CPU и закэшированной паре якорей. Поэтому сэмпл и свежее чтение часов, снятые в один момент, могут различаться на микросекунды, и поэтому штамп неубывающий только в пределах одного продюсера, но не между ними.

```cpp
// include/nexigen/chrono/stamp_source.hpp — горячий путь
const std::uint64_t ticks = __rdtsc();
std::uint64_t delta = ticks - tsc_anchor_;
if (delta > reanchor_ticks_) { reanchor(ticks); delta = ticks - tsc_anchor_; }
std::uint64_t ns = mono_anchor_ns_ + ((delta * scale_) >> 20);
if (ns < last_ns_) { ns = last_ns_; }   // не убывать для одного продюсера
last_ns_ = ns;
return Timestamp{ns};
```

Разница между ними — и есть весь смысл. `sample()` — это *предсказание*: `__rdtsc()` плюс закэшированная пара якорей, без syscall, единицы наносекунд; а `now()` — это *чтение*: один vDSO `clock_gettime`, примерно 20–25 нс. Предсказание может разойтись с реальными часами на микросекунды; чтение — нет. И монотонность — per-source: `sample()` и `now()`, снятые в один момент, могут не совпасть, поэтому строгое кросс-поточное упорядочивание требует sequence numbers, а не только времени.

| | `sample()` | `now()` |
|---|---|---|
| Источник | `__rdtsc()` + пара якорей (модель) | `clock_gettime(CLOCK_MONOTONIC_RAW)` (чтение) |
| Syscall | нет | один vDSO, ~20–25 нс |
| Цена | единицы наносекунд | ~20–25 нс |
| Возврат | `Timestamp` (не падает) | `Result<Timestamp>` (может упасть) |
| Потоки | single-producer | любой поток |

## Штамперы приходят от провайдера

`StampSource` вы не строите сами. Штамперы приходят от `Provider` — безниточного авторитета, который владеет фиксированным банком: `prepare()` калибрует весь банк, затем `acquire()` выдаёт следующий заранее откалиброванный штампер каждому потоку-продюсеру. Банк имеет compile-time размер; когда он исчерпан, вы получаете `ResourceExhausted`, а не реаллокацию — стеди-стейт никогда не растёт.

```cpp
// include/nexigen/chrono/provider.hpp — выдать следующий штампер
core::Result<Stamper*> acquire() noexcept {
    if (!prepared_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    const std::size_t slot = next_free_.fetch_add(1, std::memory_order_relaxed);
    if (slot >= MaxSources) {
        return std::unexpected(core::ErrorCode::ResourceExhausted);
    }
    return &bank_[slot];
}
```

Дешевизна `StampSource` идёт с контрактом: он single-producer. Один поток владеет им и пишет каждое поле — именно это позволяет `sample()` вообще обходиться без атомиков; объект выровнен по кэш-линии, чтобы не делить строку с соседом. На non-x86, или до калибровки, каждый сэмпл просто падает в `Timestamp::now()` — сначала корректность, быстрый путь взводится только там, где он действительно быстрый.

Указатель, который вы получаете из `acquire()`, принадлежит провайдеру и валиден только в течение жизни провайдера — а провайдер ни копируем, ни перемещаем, именно чтобы выданные адреса оставались стабильными. Выдающий и его банк — одна фиксированная вещь; продюсеры только одалживают, но не владеют.

## Доставка: воркер и снимок

Сам `Provider` не запускает поток. Если нужны периодические снимки — фоновый такт, который снимает часы и доставляет одно значение за период, — оберните провайдера в `ChronoWorker`. Нулевой `collect_interval` не запускает ничего и оставляет ваши собственные вызовы `snapshot_now()` единственным триггером. Цикл — фиксированного темпа и пропускает просроченный дедлайн, а не догоняет его, так что застрявший потребитель не копит отставание.

```cpp
// include/nexigen/chrono/worker.hpp — фикс-рейт, без догонялок
next += config_.collect_interval;
if (next < std::chrono::steady_clock::now()) {
    next = std::chrono::steady_clock::now() + config_.collect_interval; // пропустить, не догонять
}
```

Что провайдер доставляет — на вашем `snapshot_now()` или на такте воркера — это 16-байтный `Snapshot`: монотонный штамп плюс знаковый `realtime_offset_ns`. Штамп упорядочивает серию; смещение пере-привязывает любой штамп события к настенным часам как `stamp + offset`. Потребитель сам настенные часы не читает — он прибавляет смещение, которое ему дали.

```cpp
// include/nexigen/chrono/snapshot.hpp — 16-байтный результат
struct Snapshot {
    chrono::Timestamp stamp{};          // монотонные-raw наносекунды (ключ серии)
    std::int64_t realtime_offset_ns{0}; // realtime − monotonic_raw (знаковое)
};
static_assert(sizeof(Snapshot) == 16, "snapshot must stay two register-sized fields");
```

## UTC, два пути

Теперь третья задача из вступления: UTC. Продюсер никогда не читает `CLOCK_REALTIME`; вместо этого смещение снимается холодно и применяется на стороне потребителя. Standalone это `sample_utc_offset()` — два чтения часов в один момент — плюс `utc_from_mono_ns(mono, offset)`, чистое сложение, которое может выполнять любой поток. Настенные часы появляются ровно один раз, на границе, и никогда на пути записи.

```cpp
// include/nexigen/chrono/utc_offset.hpp — конверсия на стороне потребителя
std::int64_t utc_from_mono_ns(std::uint64_t mono_ns, std::int64_t offset_ns) noexcept {
    return static_cast<std::int64_t>(mono_ns) + offset_ns;
}
```

Standalone-путь — только половина истории. Вторая половина — опубликованная база времени платформы: один демон публикует каждый клок — включая UTC — в разделяемую память, которую приложение отображает и читает. Тогда сэмплинг смещения выше становится запасным путём (fallback), а UTC берётся из общей таблицы вместо чтения настенных часов.

В привязанном режиме `TimeBaseClock` — процесс-общий источник UTC. `attach()` отображает опубликованный блок один раз; после этого `utc_from_canonical()` безопасен на горячем пути — один acquire-load, один relaxed-load поколения и копия только при смене поколения. Когда база не привязана, не откалибрована или момент за её горизонтом, он возвращает ничего: UTC опускается, но никогда не выдумывается.

```cpp
// src/chrono/time_base_clock.cpp — ответ про UTC на горячем пути (поиск привязки опущен)
std::optional<std::int64_t> TimeBaseClock::utc_from_canonical(std::int64_t canonical_ns) noexcept {
    const TimeBaseBlock* block = /* кэшированный на поток блок */;
    const DomainCoefficient* realtime = block->find(k_realtime_domain_id);
    if (realtime == nullptr || !realtime->has_reverse() ||
        realtime->lock == LockState::Unsupported ||
        !contains_canonical(*realtime, static_cast<std::uint64_t>(canonical_ns)))
        return std::nullopt;
    return static_cast<std::int64_t>(native_from_canonical(*realtime, canonical_ns));
}
```

## Клиент — это гейт здоровья

Более богатый привязанный клиент — `TimeBaseClient`. Он привязывается со списком требуемых доменов и двумя окнами — `stale_after` (когда пульс перестаёт быть свежим) и `holdover` (когда он становится потерянным) — и `on_tick(now)` возвращает `Attached`, `Holdover` или `Lost`. `Lost` означает «остановись»: клиент не повторяет попытки и не лечит себя, потому что источник времени, который не может поручиться за себя, — тот, который приложение отказывается использовать.

```cpp
// include/nexigen/chrono/time_base_client.hpp — три состояния
enum class ClientState : std::uint8_t {
    Attached,   // пульс свежий, требуемые домены на месте
    Holdover,   // устарел, внутри окна благодати
    Lost,       // не использовать; остановиться
};
```

Конверсии клиента — горячая арифметика по строкам, закэшированным при attach: `canonical_from_native()`, `utc_from_canonical()` и `convert()` — чистая целочисленная математика, а `refresh()` — одна загрузка поколения в типичном случае. Дорогая часть — отображение разделяемой памяти и проверка требуемых доменов — происходит один раз, при старте.

## Приложение это не собирает вручную

Приложение nexigen не собирает ничего из этого вручную. `Infrastructure` привязывает `TimeBaseClient` (требуемые домены из настроек) и `TimeBaseClock` при bootstrap, тикает клиента в своём темпе и при `Lost` останавливает процесс с кодом выхода `time_base_lost`. Рестарт, сохраняющий все требуемые эпохи, прозрачен; потерянный домен или смена эпохи — жёсткая остановка.

## Полный пример (приложение)

Вот поток приложения в одной программе: откалиброванный штампер для горячего пути, холодное чтение часов, когда можно себе позволить, и UTC, разрешённый из опубликованной базы времени. Никакого sink и никакого воркера, потому что приложение *потребляет* время — оно его не производит.

```cpp
// Приложение читает время: горячий штамп, холодное чтение и UTC из базы.
#include <cstdio>

#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/time_base_clock.hpp>

int main() {
    using namespace nexigen;

    // 1. Горячий путь: откалиброванный штампер на поток, одно умножение и сдвиг.
    chrono::StampSource stamper{};
    if (!stamper.calibrate()) {
        return 1;
    }
    const chrono::Timestamp hot = stamper.sample();

    // 2. Холодный путь: настоящий vDSO clock_gettime(CLOCK_MONOTONIC_RAW).
    const auto cold = chrono::Timestamp::now();
    if (!cold) {
        return 1;
    }

    // 3. UTC берётся из опубликованной базы, а не из локального чтения настенных часов.
    if (!chrono::TimeBaseClock::attach("/nexigen-timebase")) {
        std::printf("no time base; UTC will be unresolved\n");
    }
    const auto utc = chrono::TimeBaseClock::utc_from_canonical(
        static_cast<std::int64_t>(hot.nanoseconds()));

    std::printf("hot  = %llu ns (monotonic raw)\n",
                static_cast<unsigned long long>(hot.nanoseconds()));
    std::printf("cold = %llu ns (monotonic raw)\n",
                static_cast<unsigned long long>(cold->nanoseconds()));
    if (utc) {
        std::printf("utc  = %lld ns since epoch\n", static_cast<long long>(*utc));
    } else {
        std::printf("utc  = unresolved (no calibration covers the instant)\n");
    }

    return 0;
}
```

`hot` и `cold` — монотонные-raw наносекунды; `utc` — настенные часы, разрешённые из базы, или ничего, когда ни одна калибровка не покрывает момент. Приложение владеет только штампером на горячем пути — UTC читается, но никогда не производится.

Механизм `Provider`/`Sink`/`ChronoWorker` из разделов выше — это сторона *производителя*: форма, которую принимает демон `nexigen-chronod` (или standalone-инструмент, сам являющийся авторитетом часов), когда снимает часы и публикует их. Обычное приложение никогда ими не владеет — оно привязывается к тому, что публикует производитель. На практике даже это в основном собрано за вас: `Infrastructure` привязывает базу и гейтит по `TimeBaseClient` при bootstrap, так что большинство приложений не пишут ничего из вышеперечисленного.

Итак, три задачи из вступления отображаются в три ответа. Логгер штампует запись через `StampSource::sample()` — одно умножение и сдвиг, без syscall. Управляющий цикл читает часы через `Timestamp::now()`. Экспорт разрешает UTC — либо прибавляя данное ему смещение, либо проходя по опубликованной таблице через `TimeBaseClock`. Библиотека никогда не просит платить syscall за то, что может предсказать закэшированный якорь, и никогда не выдумывает настенное время, за которое не может поручиться.
