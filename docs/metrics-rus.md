# `nexigen::metrics`: телеметрия, которая не заходит на горячий путь

`nexigen::metrics` превращает числа, которые программа и так производит —
события, глубину очередей, задержки, состояния — в снимки, которые фоновый
харвестер передаёт стокам. На стороне записи это несколько обращений к памяти;
форматирование, JSON и файловый ввод-вывод живут на холодной стороне.

Статья для того, кто использует библиотеку, а не расширяет её. Предполагаются
C++23 и знакомство с `core::Result` и атомиками. Если нужны только готовые
рецепты, держите рядом [`metrics-guide.md`](metrics-guide.md); здесь цель —
мысленная модель и подводные камни.

## 1. Что входит в модуль

| Часть | Заголовки | Роль |
|---|---|---|
| Словарь политик | `policy_enums.hpp` | compile-time свойства инструментов |
| Фабрика и реестр | `meter.hpp`, `metric_provider.hpp` | единственный способ создать инструмент |
| Инструменты | `counter.hpp`, `gauge.hpp`, `state_gauge.hpp`, `observable_counter.hpp`, `descriptive_statistics.hpp`, `explicit_histogram.hpp`, `exponential_histogram.hpp` | поверхность записи |
| Метки и разрывы | `contracts/metric_labels.hpp`, `metric_validity.hpp`, `metric_gap_reason.hpp` | bounded labels, validity и gap-метаданные |
| Снимки | `metric_snapshot.hpp` и соседние | фиксированные, trivially copyable значения |
| Стоки | `null_`, `console_`, `json_file_`, `composite_metric_sink.hpp` | потребители холодного пути |
| Межпроцессное | `metric_frame.hpp`, `iceoryx2_metric_sink.hpp` | один POD-кадр на запись |
| Конфигурация | `metric_provider_config.hpp`, `metrics_settings.hpp` | старт и загрузчик настроек |
| Демон | `tools/nexigen-metricsd` | ограниченная квотой JSON-lines история |

`nexigen::metrics` зависит от `nexigen_core`, `nexigen_contracts` и
`nexigen_chrono`. Iceoryx2-сток
живёт в опциональной цели `nexigen_metrics_com`, поэтому основной модуль
никогда не линкует COM. `nexigen-metricsd` не имеет HTTP-фронта и
Prometheus/OpenMetrics-эндпоинта.

## 2. Главное правило: запись — горячая, всё остальное — холодное

Каждое проектное решение выводится из одной границы.

| Горячий путь | Холодный путь |
|---|---|
| `inc()`, `add()`, `sub()`, `set()`, `record()`, `observe()` | `get_meter()`, `create_*()` |
| одно обращение к памяти на sample | `read()`, `snapshot()`, `collect_now()` |
| без аллокаций, блокировок, syscall и форматирования | `to_string()`, JSON, файловый ввод-вывод, `fsync` |
| счётчики и gauge wait-free на MT-шардах; статистика и гистограммы — bounded и без аллокаций | могут взять мьютекс реестра или блокировку стока |

Стоимость следует из этого разделения. Медианные Release-пороги benchmark-сьюта
— около 2 нс на однопоточный инкремент, 6 нс на многопоточный инкремент или
gauge `add`, 8 нс на многопоточный gauge `set`, 25 нс на запись статистики и
15 нс на запись гистограммы. Это медианы на закреплённой референсной машине, а
не худшие случаи — но они показывают порядок величины, на который рассчитан
дизайн.

Запись не строит метрику. Она лишь двигает счётчик в заранее выделенной
ячейке. Идентичность (meter, версия, имя метрики, единица, канонические bounded
labels), классификация политик и раскладка бакетов фиксируются при создании и
копируются при harvest.

Поэтому на real-time потоке законно вот это:

```cpp
// Запись: один relaxed fetch_add в собственной cache line вызывающего.
(*events)->inc();
(*latency)->record(static_cast<double>(duration_ns));
```

а вот это — нет:

```cpp
// Только холодный путь: аллоцирует и форматирует.
std::printf("%s\n", (*events)->to_string().c_str());
```

Правило распространяется и на стоки. Сток работает на потоке харвестера (или на
вызывающем `collect_now()`), а не на вашем producer-потоке, но всё равно не
должен аллоцировать или блокироваться: `on_event()` вызывается с заимствованным
батчем, пока следующее окно ждёт.

## 3. От процесса к инструменту

### 3.1 Один провайдер на процесс

`MetricProvider` владеет реестром, буфером harvest и потоком харвестера. Он
некопируемый и неперемещаемый. Создайте его один раз, после того как известны
настройки, и держите живым, пока используется любой указатель на инструмент.

```cpp
#include <chrono>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/metrics/metric_provider.hpp>

namespace metrics = nexigen::metrics;

metrics::ConsoleMetricSink sink;                  // холодный путь
metrics::ValidatedMetricProviderConfig::Builder config_builder;
config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000}); // 50 мс
const auto config = config_builder.build();
if (!config) { return 1; }
metrics::MetricProvider provider{*config, sink};

if (!provider.startup_status()) {                 // конструктор не бросает
    return 1;
}
```

Некорректный набор ёмкостей или непредставимый размер реестра не приводят к
исключению: конструктор записывает ошибку, ничего не выделяет и оставляет
провайдер неработоспособным; узнать об этом можно через `startup_status()`.
Сорвавшийся старт воркера (например, обязательный шаг affinity) всё же выделяет
реестр, поэтому инструменты и `collect_now()` работают, но фоновый поток не
запускается. В приложении на `Application`/`TelemetryCore` ошибка запуска
провайдера превращается в ошибку старта.

Всё, что провайдер когда-либо выдаст, нарезано из **одного** выровненного по
64 байтам блока, выделенного в конструкторе. При ёмкостях по умолчанию
(16 meters, 64 counter, 64 gauge, 16 state, 32 statistics, 16 explicit и
8 exponential histograms) блок занимает примерно 3,3 МиБ, основную часть
дают арены гистограмм. Реестр никогда не растёт, поэтому ёмкость — жёсткий
предел, а не подсказка.

### 3.2 Meter — это идентичность, а не пространство имён

`get_meter(name, version)` идемпотентен для одной и той же пары и возвращает
тот же хэндл. То же имя с другой версией — конфликт (`InvalidArgument`). Обе
строки должны быть непустыми и не длиннее 63 символов.

Каждая запись, собранная с meter, несёт это имя и версию плюс имя и единицу
самого инструмента. Полученная идентичность — ключ, который видят потребители:

```text
hil-rig / 3.1.0 / hil_latency_ns / ns
```

Имена инструментов уникальны **внутри одного meter для всех видов**.
Создание counter `"x"`, а затем gauge `"x"` в том же meter завершится ошибкой;
`"x"` в другом meter — нормально.

### 3.3 Создание возвращает результат, а не бросает

Цепочка фабрик намеренная: инструменты может создавать только `Meter`, а
`Meter` — только `MetricProvider`. Защита — приватный тег `MeterPasskey`, а
конструкторы всех инструментов приватны. Публичного конструктора, которым
можно злоупотребить, и обходной фабричной функции нет.

```cpp
const auto meter = provider.get_meter("engine", "1.2.0");
if (!meter) {
    return 1;
}

const auto events = (*meter)->create_counter<
    metrics::ConcurrencyPolicy::MultiThreaded,
    metrics::AccessPolicy::Readable,
    metrics::ResetPolicy::Cumulative>("events", "1");
if (!events) {
    // BufferFull     -> увеличьте max_counters
    // InvalidArgument -> пустое/длинное/дублирующееся имя
    return 1;
}

(*events)->inc();
```

`get_meter` возвращает `core::Result<Meter*>`; `create_*` возвращает
`core::Result<Instrument*>`. Ветвитесь через `has_value()` / `*result` /
`.error()`, никогда через `.value()`.

### 3.4 Хэндлы заимствованные

Возвращённый указатель указывает в блок провайдера. Он валиден до разрушения
провайдера — не до следующего harvest и не до `shutdown()`. После
`TelemetryCore::shutdown()` провайдер запечатан: запись всё ещё пишет в
выделенные ячейки (и просто больше никогда не собирается), а `get_meter`,
`collect_now` и `flush` возвращают `NotInitialized`. Указатель, использованный
после деструктора провайдера, — нарушение времени жизни.

`MetricProvider::quiesce()` делает эту границу явной: остановить харвестер,
доставить один финальный батч, сбросить сток, запечатать. После этого
деструктор не делает второго дренажа. `TelemetryCore` вызывает его при
остановке — после того как tracing доставил свои финальные счётчики и пока
logger ещё способен сообщить об ошибке.

## 4. Политики выбирают хранилище на этапе компиляции

Каждый инструмент — это `create_*<Concurrency, Access, Reset>(...)`. Три
политики являются шаблонными параметрами, потому что меняют раскладку объекта,
а не только поведение.

| Политика | Значения | Эффект |
|---|---|---|
| `ConcurrencyPolicy` | `SingleThreaded` | одна обычная ячейка; ровно один пишущий поток |
| | `MultiThreaded` | 32 эксклюзивных шарда на потоки + одна общая резервная ячейка |
| `AccessPolicy` | `Readable` | открывает `read()` и `snapshot()` |
| | `WriteOnly` | оба члена удаляются на этапе компиляции |
| `ResetPolicy` | `Cumulative` | итоги с момента создания |
| | `ResetOnRead` | каждое наблюдение отдаёт и очищает одно окно |

### 4.1 `MultiThreaded` — это 33 ячейки, а не мьютекс

Многопоточный counter или gauge владеет 33 выровненными по cache line
ячейками: 32 эксклюзивными шардами на потоки плюс одна общая резервная. Слот
потока назначается один раз на **вид** инструмента из relaxed атомарного
счётчика и хранится в `thread_local`; он никогда не переиспользуется.

```cpp
// include/nexigen/metrics/thread_slot.hpp:80
[[nodiscard]] inline std::uint8_t thread_slot(MetricKind kind) noexcept {
    static std::array<std::atomic<std::uint32_t>, slot_kind_count> counters{};
    static thread_local std::array<std::uint8_t, slot_kind_count> slots{};
    static thread_local std::array<bool, slot_kind_count> assigned{};
    const std::size_t index = slot_kind_index(kind);
    if (!assigned[index]) {
        const std::uint32_t raw = counters[index].fetch_add(1U, std::memory_order_relaxed);
        slots[index] = raw < max_thread_slots ? static_cast<std::uint8_t>(raw) : fallback_slot;
        assigned[index] = true;
    }
    return slots[index];
}
```

Индекс привязан к виду, поэтому поток N владеет слотом N **каждого** counter
и отдельным слотом N каждой статистики. Запись — это relaxed `fetch_add` в
собственной линии вызывающего, поэтому нет ни межъядерной борьбы, ни
блокировки.

Первые 32 потока вида точны и не конфликтуют. Поток 33 и последующие делят
резервную ячейку, где используются атомарные RMW; counter и gauge остаются там
**точными**. А descriptive statistics — нет: обновление Уэлфорда является
протоколом с одним писателем, поэтому сверх 32 пишущих потоков его samples
отбрасываются и считаются в `dropped_samples`. Потеря видима, а не молчалива.

### 4.2 `SingleThreaded` означает одного писателя, включая харвестер

`SingleThreaded` использует обычное, неатомарное хранилище. Это самый быстрый
путь, но «однопоточный» — контракт про **весь** доступ, а не только про ваши
producer-потоки.

Если работает фоновый харвестер (`collect_interval > 0`), он читает каждый
зарегистрированный инструмент на своём потоке. `SingleThreaded`-инструмент,
в который в это время пишут, — гонка данных; ThreadSanitizer сообщает о ней в
`detail::CounterStorage` / `detail::GaugeStorage::take()`. Выберите одно:

* сделайте инструмент `MultiThreaded` (безопасный вариант по умолчанию, когда
  работает харвестер);
* держите `collect_interval = 0` и вызывайте `collect_now()` на потоке записи;
* остановите producers перед harvest.

`Readable` этого не меняет. Он лишь говорит, что код приложения может вызывать
`read()`; о безопасности одновременного harvest он ничего не утверждает.

### 4.3 `ResetOnRead` — это окно, а не накопленный итог

При `ResetOnRead` вызов `read()`, `snapshot()` или harvest отдаёт дельту с
момента предыдущего наблюдения и сбрасывает окно. Реализация обеспечивает
«ровно одно окно» даже при конкурентности:

* шардированные counter и gauge делают `exchange` каждой ячейки в ноль,
  поэтому конкурирующий инкремент попадает в окно, которое наблюдало ячейку;
* статистика и гистограммы держат два банка на слот. Харвестер сначала
  переключает активный банк, затем вычитывает забранный банк под sequence
  handshake, так что producer продолжает писать в другой банк;
* слот, который остаётся занятым на протяжении ограниченного handshake,
  откладывается до следующего окна с нетронутым содержимым — ни один sample не
  теряется и не считается дважды.

На практике важны два следствия:

1. Запись, конкурирующая с точной границей, может попасть в следующее окно. Если
   нужна финальная сумма при остановке, вычитывайте окна, пока два подряд не
   окажутся пустыми, а не доверяйте одному последнему опросу.
2. В резервной ячейке гистограммы при >32 потоках окно вычитывается по полям
   (`count`, `sum`, каждый бакет). Один sample на границе может поэтому
   попасть в два поля; итоги остаются точными, но граница не атомарна на
   уровне sample.

### 4.4 Как выбирать

| Ситуация | Concurrency | Access | Reset |
|---|---|---|---|
| Один producer-поток, фонового harvest нет | `SingleThreaded` | `Readable` | `Cumulative` |
| Любые сомнения или есть фоновый харвестер | `MultiThreaded` | `Readable` | `Cumulative` |
| Интерактивный опрос / скорости за период | `MultiThreaded` | `Readable` | `ResetOnRead` |
| Горячие счётчики «в никуда», без чтения в процессе | `MultiThreaded` | `WriteOnly` | `Cumulative` |

`MultiThreaded + Readable + ResetOnRead` — безопасный интерактивный вариант по
умолчанию; его же использует фасад `Application` для помощников `counter()`, `gauge()`
и `histogram()`.

## 5. Инструменты

### 5.1 Counter

Counter монотонен: `inc()` или `add(delta)`. Это самый дешёвый инструмент на
горячем пути (обычный инкремент при `SingleThreaded`, один relaxed `fetch_add`
при `MultiThreaded`).

```cpp
const auto requests = (*meter)->create_counter<MT, Readable, Cumulative>(
    "requests", "1");
(*requests)->add(3);          // или inc()
const std::uint64_t total = (*requests)->read();
```

При `ResetOnRead` вызов `read()` возвращает дельту и очищает её. `to_string()`
и `to_json()` используют не потребляющий `observe()`, поэтому диагностика
никогда не крадёт окно.

### 5.2 Gauge

Gauge хранит текущее числовое значение: `set(v)`, `add(delta)`, `sub(delta)`.
Тип значения — `std::int64_t` (по умолчанию) или `double`.

Две детали стоит знать:

* целочисленная арифметика выполняется над беззнаковым битовым
  представлением. Результат вне диапазона заворачивается в дополнительный код,
  а `sub(INT64_MIN)` определён, вместо неопределённого поведения знакового
  переполнения;
* на `MultiThreaded`-gauge `set(v)` — это **переприсваивание на уровне control
  plane**, а не дельта. Он записывает `v` в шард 0 и обнуляет все остальные
  шарды, поэтому агрегат равен `v` на момент вызова. Конкурентный `add` в
  другом шарде либо попадает до обнуления этого шарда (и «схлопывается»
  перезаписью), либо после (и оказывается поверх `v`). Это и есть
  документированная семантика «observed at call time»:

```cpp
// include/nexigen/metrics/sharded_scalar.hpp:137
void assign(ValueType value) noexcept {
    shards_[0].value.store(value, std::memory_order_relaxed);
    for (std::size_t i = 1; i < shard_count; ++i) {
        shards_[i].value.store(ValueType{}, std::memory_order_relaxed);
    }
    // ...
}
```

Для трафика на каждый sample используйте `add`/`sub`; `set` вызывайте для
уровня, который пересчитывается, а не накапливается.

### 5.3 StateGauge

State gauge записывает ограниченную строку — режим, фазу или написание enum —
как значение с последним победившим писателем. Арифметики нет.

```cpp
const auto mode = (*meter)->create_state<MT, Readable, Cumulative>("mode");
(*mode)->set("CALIBRATING");
const std::string_view current = (*mode)->read();
```

`set()` возвращает `false`, ничего не меняя, для пустого или слишком длинного
(>63 байт) значения. При `MultiThreaded` писатели сериализуются spinlock'ом и
публикуются через seqlock: читатели повторяют попытку при разорванном окне и
никогда не видят смесь двух значений. Читатели lock-free, но не wait-free,
пока писатель занят.

`read()` возвращает view в thread-local scratch, который следующий `read()` в
том же потоке переиспользует. Копируйте, если значение должно пережить
вклинившееся чтение.

### 5.4 DescriptiveStatistics

`DescriptiveStatistics` поддерживает `count`, `min`, `max`, `mean` и `stddev`
за O(1) на sample с обновлением Уэлфорда. Он хранит моменты, а не samples.

```cpp
const auto latency = (*meter)->create_statistics<MT, Readable, ResetOnRead>(
    "latency_us");
(*latency)->record(12.5);
const metrics::StatisticsSnapshot s = (*latency)->read();
// s.count, s.min, s.max, s.mean, s.stddev
```

`stddev` — **популяционное** стандартное отклонение, `sqrt(M2 / count)`. Оно
равно `0.0` для одного sample и для пустого окна. NaN и бесконечности
игнорируются и считаются в `ignored_samples`. Samples с потоков сверх пула из
32 слотов считаются в `dropped_samples`.

При `MultiThreaded` каждый слот держит два банка, а харвестер сливает их по
параллельной формуле Чана. Итоговые моменты совпадают с тем, что показал бы
однопоточный инструмент, без хранения samples.

### 5.5 ExplicitBucketHistogram

Явные гистограммы используют заданные вызывающим верхние границы. Не более 64
конечных, строго возрастающих границ; бакет 0 покрывает `(-inf, bound[0]]`,
бакет `i` — `(bound[i-1], bound[i]]`, а финальный overflow-бакет ловит всё
выше последней границы.

```cpp
constexpr double bounds[] = {10.0, 25.0, 50.0, 100.0, 250.0};
const auto latency = (*meter)->create_explicit_histogram<MT, Readable, Cumulative>(
    "latency_ns", std::span<const double>{bounds});
(*latency)->record(42.0);
const metrics::HistogramSnapshot h = (*latency)->read();
```

`record()` игнорирует неконечные samples и считает их. Конечный sample делает
бинарный поиск по встроенным границам, затем обновляет счётчик одного бакета,
итог, сумму и экстремумы. Снимок несёт `count`, `sum`, `min`, `max`,
интерполированные `p50`/`p90`/`p99`/`p99.9` и таблицу бакетов.

Перцентили — оценки: код находит содержащий бакет и линейно интерполирует между
его краями, используя наблюдённый минимум для первого бакета и наблюдённый
максимум для overflow-бакета.

### 5.6 ExponentialHistogram

Экспоненциальные гистограммы выбирают бакеты сами и не требуют границ. Sample
отображается в бакет по экспоненте и мантиссе IEEE-754, без `log` и `pow` на
каждую запись:

```text
index(v) = (exponent << scale) + floor(2^scale * log2(1 + fraction))
```

Здесь `exponent` — несмещённая степень двойки, а `fraction` — 52-битная дробная
часть в `[0, 1)`. Октава `e` делится на `2^scale` интервалов, поэтому бакет `i`
покрывает `[2^(i/2^scale), 2^((i+1)/2^scale))`. Оба края точно представимы как
double, так что отображение точное, а не приближённое.

```cpp
const auto wide = (*meter)->create_exponential_histogram<MT, Readable, Cumulative>(
    "latency_wide", /*scale=*/10);
(*wide)->record(1.0);
(*wide)->record(4096.0);
```

Настроенный `scale` — это **самое тонкое** разрешение, в диапазоне `[0, 20]`.
Каждый слот записи владеет 256 встроенными бакетами. Когда наблюдённый
диапазон перестаёт помещаться в это окно, инструмент огрубляется: эффективный
scale уменьшается, бакеты попарно схлопываются, счётчики вне окна сворачиваются
в краевые бакеты, а число samples остаётся точным. Реальный прогон
`ex_histograms` показывает это наглядно:

```text
HistogramSnapshot(count=200000, ..., scale=3, configured_scale=10,
                  p50=9.944187, p90=225.011259, p99=412.672468, ...)
  exponential: p50=9.9 p90=225.0 p99=412.7 p99.9=825.3
```

Инструмент был настроен на scale 10, но закончил на эффективном scale 3,
потому что измеренные длительности заняли несколько октав. Count и перцентили
остаются полезными; разрешение просто грубее, и `effective_scale` говорит,
насколько.

Ноль особый: он учитывается отдельно в `zero_count`, ранжируется ниже любого
положительного бакета и входит в `count`. Отрицательные и неконечные samples
игнорируются и считаются в `ignored_samples`. Сверх 32 потоков общая резервная
ячейка использует фиксированное окно scale 0, покрывающее октавы
`2^-128 .. 2^128`; более экстремальные значения сворачиваются в её краевые
бакеты. Итоги остаются точными, точность — нет.

### 5.7 ObservableCounter

`ObservableCounter<ValueType, Concurrency, Access>` сообщает абсолютные
наблюдения внешних sampler/probe для `uint64_t` или `double`: `observe(value)`
заменяет текущее значение (одна ячейка, без фиктивных дельт), `read()`/
`snapshot()` отдают его с `MetricKind::ObservableCounter` и cumulative
семантикой, ёмкость ограничена `max_observable_counters` (по умолчанию 64).
Сбросы счётчика и невалидные samples передаются через gap-метаданные
(`MetricValidity`/`MetricGapReason`).

### 5.8 Какой инструмент выбрать?

| Нужно | Инструмент |
|---|---|
| Сколько событий произошло | `Counter` |
| Текущий уровень (глубина очереди, температура, давление) | `Gauge` |
| Текущий именованный режим/фаза | `StateGauge` |
| Среднее, разброс, min/max/last без хранения samples | `DescriptiveStatistics` |
| Последнее абсолютное значение sampler/probe | `ObservableCounter` |
| Перцентили по диапазону, известному заранее | `ExplicitBucketHistogram` |
| Перцентили по широкому или неизвестному диапазону | `ExponentialHistogram` |

## 6. Harvest

### 6.1 Фоновый или явный

Периодом управляет `collect_interval`:

* `> 0` запускает `std::jthread`, который доставляет один батч за интервал.
  Воркер применяет свою `ThreadSpec` (имя, affinity, планирование) до первого
  батча, поэтому сбор и ввод-вывод стока не вытесняют real-time потоки;
* `= 0` полностью отключает поток; `collect_now()` становится единственным
  триггером.

```cpp
metrics::ValidatedMetricProviderConfig::Builder config_builder;
config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000});

// Уведите харвестер с real-time ядер, когда платформа это позволяет.
config_builder.set_background_cpus(runtime::CpuSet::from_core_mask(core_mask));

const auto config = config_builder.build();
if (!config) { return 1; }
metrics::MetricProvider provider{*config, sink};
if (!provider.startup_status()) {
    // некорректная конфигурация или сбой старта воркера
}
```

Привязка фонового пула best-effort; `startup_status()` сообщает о некорректной
конфигурации или сбое старта воркера, и тогда `TelemetryCore` отказывается
стартовать. `worker_thread_report()` отдаёт применённую affinity для
диагностики.

### 6.2 Что делает один сбор

`collect_now()` детерминирован и синхронен:

1. берёт мьютекс доставки (сериализует батчи и вызовы стоков);
2. берёт мьютекс реестра, проходит по компактному списку занятых слотов,
   заполняет переиспользуемый буфер записей, отпускает мьютекс реестра;
3. вызывает `sink.on_event(batch)` на вызывающем потоке.

Порядок блокировок — delivery → registry, поэтому блокирующийся сток задерживает
сбор, но никогда не блокирует создание meter или инструмента. Запись в
инструмент не трогает ни один из мьютексов.

Деструктор останавливает и join'ит харвестер, выполняет один финальный сбор,
сбрасывает сток, разрушает инструменты и освобождает блок. `quiesce()` делает
тот же дренаж раньше и запечатывает провайдер, чтобы деструктор не повторял
ввод-вывод.

`find_metric(name)` — холодный поиск первого совпавшего инструмента;
`find_metric(name, labels)` ищет точную series с метками. Оба потребляют окно
`ResetOnRead` так же, как `read()`.

### 6.3 Пропуск неизменившихся инструментов

По умолчанию каждый зарегистрированный инструмент попадает в каждый батч.
Установите `publish_unchanged = false`, чтобы включить обнаружение изменений:
каждый инструмент держит монотонный счётчик поколений, и harvest пропускает
слоты, чьё поколение не сдвинулось с предыдущего батча.

```cpp
config.publish_unchanged = false;
// ...
provider.collect_now();
// В стоке: batch.omitted_count сообщает, сколько живых слотов пропущено.
```

Три свойства стоит запомнить:

* флаг **процессно-глобальный и липкий** после того, как любой провайдер его
  включил, потому что в конфигурации по умолчанию поддержка поколений вообще
  не выполняется;
* первый harvest всегда публикует инструмент, даже если тот ничего не записал:
  его sentinel последнего поколения недостижим;
* изменение диагностического счётчика (проигнорированный NaN, отброшенный
  sample) тоже считается изменением, поэтому отклонённый sample остаётся
  видимым.

### 6.4 Метки времени

Батч несёт каноническую (монотонную) метку и UTC-момент, разрешённый через
опубликованную базу времени. `utc_resolved == false` означает, что окно лежит
вне опубликованной калибровки: потребители должны считать `utc_ns`
отсутствующим, а не эпохой ноль. Провайдер никогда не откатывается к прямому
чтению `CLOCK_REALTIME`. `JsonFileMetricSink` в этом случае пишет
`timestamp: null`.

## 7. Стоки

### 7.1 Контракт

Сток — это любой тип с:

```cpp
[[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept;
[[nodiscard]] core::Status flush() noexcept;
```

Он удовлетворяет `metrics::concepts::MetricSink`. Виртуальных функций и RTTI
нет: `MetricProvider` стирает тип стока в две указателя на функции при
создании. Сток должен пережить провайдер.

Внутри `on_event` не аллоцируйте, не блокируйтесь и не форматируйте через
`std::string`. Батч указывает на переиспользуемый буфер записей провайдера; он
валиден только на время вызова.

### 7.2 Встроенные стоки

| Сток | Что делает | Замечания |
|---|---|---|
| `NullMetricSink` | отбрасывает всё | benchmark'и, конфигурации только с фоновым harvest |
| `ConsoleMetricSink{fd=1}` | одна человекочитаемая строка на запись | `::write` без аллокаций; обрезает на 512 байтах |
| `JsonFileMetricSink{{path, app, append}}` | один JSON-объект на батч в строке | UTC ISO-8601, `flush()` = `fsync` |
| `CompositeMetricSink<S...>` | веер по tuple | без short-circuit; побеждает первая ошибка |
| `Iceoryx2MetricSink` | один `MetricFrame` на запись | отдельная цель `nexigen_metrics_com` |

`CompositeMetricSink` конструируется настроенными членами и доступен по индексу
или типу:

```cpp
metrics::CompositeMetricSink<metrics::ConsoleMetricSink,
                             metrics::JsonFileMetricSink,
                             metrics::NullMetricSink> sink{
    metrics::ConsoleMetricSink{},
    metrics::JsonFileMetricSink{{"/tmp/telemetry.jsonl", "engine", /*append=*/true}},
    metrics::NullMetricSink{}};

auto& file = sink.get<metrics::JsonFileMetricSink>();
```

Веер никогда не прерывается: сбой одного члена не морит остальные, а композит
возвращает первую ошибку.

### 7.3 Запись JSON-lines

`JsonFileMetricSink` пишет один объект на батч. Реальная строка, перенесённая
здесь для читаемости, выглядит так:

```json
{"timestamp":"2026-12-04T17:23:12.344541826Z",
 "mono_ns":425536757451785,
 "boot":"2c4211682d44419d",
 "app":"",
 "omitted_count":0,
 "records":[
   {"meter":"hil-rig","version":"3.1.0","metric":"hil_events",
    "kind":"Counter","concurrency":"MultiThreaded","access":"Readable",
    "reset":"Cumulative","value":400000},
   {"meter":"hil-rig","version":"3.1.0","metric":"hil_pressure",
    "kind":"Gauge","concurrency":"MultiThreaded","access":"Readable",
    "reset":"Cumulative","value":200000.0}
 ]}
```

Верхний уровень — окно: `timestamp`, `mono_ns`, `boot`, `app`,
`omitted_count`, `records`. Каждая запись повторяет плоскую идентичность и
классификацию политик, затем добавляет payload своего вида: `value` для
counter, gauge и state; `count/min/max/mean/std/ignored_samples/dropped_samples`
для статистики; `count/sum/min/max/p50/p90/p99/p999/.../buckets_lower/buckets_count`
для гистограмм.

Внутри заложены три подводных камня:

* gauge типа `double` с целым значением отрендерился бы как `5` и прочитался
  бы обратно как целое, поэтому сток добавляет `.0`, когда нужно (выше видно
  `200000.0`);
* строка рендерится в фиксированный scratch-буфер. Если она не помещается,
  **весь батч отбрасывается**, а вызов возвращает `BufferFull`; частично
  ничего не пишется. Счётчик виден в `to_string()` стока, а провайдер сообщает
  об ошибке через `harvest_status()` и diagnostics binding;
* `flush()` вызывает `fsync`. На занятом диске это не бесплатно, поэтому не
  сбрасывайте на каждый батч, если долговечность этого не требует.

Сток открывает файл при конструировании. `is_open()` говорит, удалось ли это;
неоткрываемый путь оставляет сток закрытым, и `on_event` возвращает
`SystemError`.

### 7.4 Между процессами

`Iceoryx2MetricSink` разворачивает батч в один `MetricFrame` на запись и
публикует каждый кадр через iceoryx2. Кадр — это POD: 16-байтовый `app_id`,
PID, метка времени и полный `MetricRecord`. Транспорт открывается явно через
`start()`. Если в транспорте кончились samples, этот кадр отбрасывается без
блокировки харвестера; notifier срабатывает один раз на непустой батч.

`nexigen-metricsd` подписывается на тот же сервис и дописывает полученные окна
в ограниченную квотой JSON-lines историю в каталоге хранения. Он не открывает
сетевой listener и не предоставляет Prometheus/OpenMetrics-эндпоинт.

```bash
nexigen-metricsd --config /etc/nexigen/metrics-daemon.json
```

```json
{
  "service_name": "nexigen/metrics/stream",
  "storage_directory": "/var/log/nexigen/metrics",
  "max_storage_mb": 50,
  "batch_flush_interval_ms": 500,
  "max_metrics": 256
}
```

Демон валидирует конфигурацию до создания каких-либо потоков или подписчика.
Унаследованные HTTP-ключи в существующем JSON-конфиге игнорируются.
Простаивающий демон спит в ядре (без polling), а при остановке сбрасывает и
`fsync`-ит историю.

## 8. Конфигурация

### 8.1 Структура провайдера

`ValidatedMetricProviderConfig` — неизменяемое значение с приватным хранилищем, создаваемое через вложенный `Builder`, валидированный `from_json` или фабрику `make_validated_metric_provider_config()`; бывший сырой DTO `MetricProviderConfig` удалён (ADR 0120). Восемь ёмкостей сгруппированы в `MetricCapacityConfig capacity()`, плоские JSON-ключи `max_*` остаются совместимыми:

| Accessor | По умолчанию | Смысл |
|---|---|---|
| `collect_interval()` | `0 ns` | период harvest; ноль отключает поток |
| `background_cpus()` | пусто | фоновый пул ядер харвестера; пусто наследует размещение приложения |
| `capacity().max_meters` | 16 | ёмкость meters |
| `capacity().max_counters` | 64 | ёмкость counters |
| `capacity().max_gauges` | 64 | ёмкость gauges |
| `capacity().max_states` | 16 | ёмкость state gauges |
| `capacity().max_statistics` | 32 | ёмкость statistics |
| `capacity().max_explicit_histograms` | 16 | ёмкость explicit histograms |
| `capacity().max_exponential_histograms` | 8 | ёмкость exponential histograms |
| `capacity().max_observable_counters` | 64 | ёмкость observable counters |
| `publish_unchanged()` | `true` | публиковать каждый инструмент в каждом батче |

Builder, валидированный JSON и фабрика настроек отвергают ёмкость вида выше
65 536, суммарное число записей, не помещающееся в 32 бита, или блок выше 1 ГиБ,
поэтому плохая конфигурация аккуратно проваливается, а не запрашивает гигабайты.
JSON-диалекты провайдера, демона и стока зарегистрированы как
`metric-provider-config`, `metric-daemon-config` и
`iceoryx2-metric-sink-config` с профилями `partial`, сгенерированными
валидаторами в `src/metrics/generated/json_schema_validation.hpp` и покрытием
полей; `metrics.json` (`metrics-config`) не меняется.

### 8.2 Файл настроек

`load_metrics_settings(path, out)` читает явно переданный JSON-файл, затем
применяет переопределения из окружения поле за полем. Он всегда заполняет `out`
best-effort, даже когда возвращает статус ошибки.

```cpp
metrics::Settings settings{};
const core::Status status = metrics::load_metrics_settings(path, settings);

// settings.loaded      — файл существовал и распарсился
// settings.options     — best-effort опции провайдера
// settings.sinks.file  — JsonFileMetricSinkConfig
// settings.diagnostics — все некритичные проблемы, с источником и полем
```

```json
{
  "collect_interval_ns": 50000000,
  "max_counters": 128,
  "sinks": {
    "file": { "path": "/var/log/nexigen/metrics.jsonl", "append": true }
  }
}
```

Устаревший верхнеуровневый объект `sink` диагностируется и игнорируется;
принимается только вложенная схема `sinks.file`. Приоритет: встроенные
значения → файл → окружение. Документированные переопределения —
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`; всё остальное только из файла, и секция
`sinks.file` тоже только из файла. Отсутствующий файл — не ошибка, а
некорректное значение
оставляет предыдущее, чтобы провайдер всё равно можно было инициализировать.

Двух полей намеренно нет в таблице настроек: `max_states` и
`publish_unchanged`. Задавайте их через `ValidatedMetricProviderConfig::Builder`,
если они нужны. Валидированный JSON-парсер провайдера понимает оба.

### 8.3 Интеграция с `Application` / `TelemetryCore`

`TelemetryCore` владеет провайдером и стоком, загружает `metrics.json` и
отдаёт провайдер через `metrics()` и `meter(name, version)`. `Application`
оборачивает его одним лениво создаваемым app-meter и помощниками
`counter(name, unit)`, `gauge(name, unit)` и `histogram(name, bounds, unit)` —
все `MultiThreaded + Readable + ResetOnRead`. Неудачное объявление
записывается как settings-диагностика и не даёт `run()` молча стартовать с
неполной конфигурацией.

Порядок остановки — tracing → metrics → logger, поэтому финальный harvest
метрик успевает захватить счётчики, обновлённые финальным дренажом трейсера, а
любая ошибка ещё может быть залогирована.

## 9. Диагностика проблем

| Симптом | Причина / решение |
|---|---|
| `create_*` вернул `BufferFull` | увеличьте соответствующую ёмкость `max_*` |
| `create_*` вернул `InvalidArgument` | пустое/длиннее 63 имя, дубликат identity `(meter, metric, labels)`, невалидные/зарезервированные метки, несортированные/неконечные границы, scale вне 0–20 |
| `get_meter` вернул `InvalidArgument` | пустые имя/версия или имя уже привязано к другой версии |
| `get_meter`/`collect_now`/`flush` вернули `NotInitialized` | провайдер не был валиден или был запечатан через quiesce |
| `startup_status()` вернул ошибку | некорректная конфигурация или воркер провайдера не запустился |
| Нет фоновых батчей | `collect_interval == 0`; вызывайте `collect_now()` |
| TSan-гонка в `detail::CounterStorage` / `detail::GaugeStorage::take()` | `SingleThreaded`-инструмент собирается, пока его пишущий поток жив |
| Samples статистики пропадают под нагрузкой | тот вид пишут более 32 потоков; проверьте `dropped_samples` |
| Перцентили слишком грубые | exponential histogram огрубился (`effective_scale < configured_scale`) или широкий explicit-диапазон; counts остаются точными |
| Батч JSONL отсутствует | отрендеренная строка не влезла в scratch; `to_string()` стока показывает `discarded_batches`, `harvest_status()` возвращает `BufferFull` |
| Строка в консоли обрезана | консольный сток обрезает на 512 байтах; для полных данных используйте JSONL |
| `utc_ns` отсутствует / `timestamp: null` | опубликованная база времени не покрывает это окно (`utc_resolved == false`) |
| Значение `ResetOnRead` читается как ноль | предыдущий `read()`, `snapshot()`, harvest или `find_metric()` уже забрал окно |
| Значение gauge скачет на `set()` | `set()` переназначает весь агрегат; конкурентные `add()` попадают до или после |

## 10. Чек-лист для production

1. Создайте провайдер один раз, после настроек; проверьте `startup_status()`.
2. Создайте все инструменты при старте, до горячего цикла; реестр только
   дополняется.
3. Дайте каждому meter стабильные имя/версию, а каждому инструменту — единицу.
4. Используйте `MultiThreaded`, когда работает фоновый харвестер.
5. Держите `std::string`, `std::format`, JSON и логирование вне путей записи.
6. `ResetOnRead` — только там, где окно является естественной единицей; иначе
   `Cumulative`.
7. Считайте возвращённые указатели заимствованными; не позволяйте им пережить
   провайдер.
8. При остановке вычитывайте `ResetOnRead`, пока два окна подряд не окажутся
   пустыми, если нужна финальная сумма.
9. Следите за `dropped_samples`, `ignored_samples`, счётчиком отбрасываний
   стока и `effective_scale`: это каналы модуля «потеря видима».
10. Сбрасывайте сток при остановке — деструктор сделает это сам, но `quiesce()`
    делает границу явной и тестируемой.

## Куда дальше

* [`metrics-guide.md`](metrics-guide.md) — готовые рецепты и краткая таблица
  диагностики.
* `openspec/specs/metrics/*` — нормативный контракт поведения по возможностям.
* [`architecture.md`](architecture.md) — место metrics в рантайме.
* `docs/adr/0002-telemetry-handle-lifetime.md` — почему хэндлы заимствованные и
  что гарантирует остановка.
* `examples/metrics/*.cpp` — пять запускаемых самопроверяющихся программ:
  counters, gauges, states, statistics, histograms и полный конвейер
  provider-to-file.
