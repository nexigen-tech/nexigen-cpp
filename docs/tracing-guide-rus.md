# `nexigen::tracing` — полное руководство по использованию

`nexigen::tracing` — это половина телеметрического стека nexigen, отвечающая за
распределённую трассировку. Он превращает выполнение вашего кода в дерево
**спанов** (spans) — именованных, замеренных по времени, атрибутированных
интервалов — и стримит их, wait-free, в стоки, которые рендерят их в консоль,
в JSON-lines файл, в Perfetto/Chrome-трейс или в zero-copy shared memory для
центрального демона.

Это руководство — исчерпывающий справочник: объектная модель, каждый публичный
тип, контракт конкурентности, все шесть стоков и запускаемые примеры для каждого
распространённого паттерна. Предполагаются C++23 (concepts, `std::source_location`,
`std::jthread`) и сборка проекта с `-fno-exceptions` всегда и RTTI по режиму
сборки (COM-free `-fno-rtti`; COM-on `-frtti` для каждого TU через
`nexigen_options`, ADR 0048); production-код не использует RTTI-конструкции и
проверяется `cmake/check_rtti_policy.py` (тесты могут включать RTTI только для
ABI pins). Поэтому каждый способный ошибиться вызов возвращает `core::Result<T>`
или `core::Status` (проверяйте через `has_value()` / явное `bool`, забирайте
значение через `*result`, читайте ошибку через `.error()`; никогда не вызывайте
`.value()`).

Спутники: [`trace-daemon.md`](trace-daemon.md) — про центральный демон;
`openspec/specs/tracing/*` — нормативный контракт поведения.

## 1. Модель

**Trace** — причинно связанная группа спанов, идентифицируемая `TraceId`.
**Span** — одна единица работы с именем, видом, статусом и до четырёх
атрибутов; у каждого спана есть родитель (или он корневой). Спаны, начатые в
одном потоке, вкладываются автоматически; спаны, переданные другому потоку,
связываются через явный **контекст**. Весь трейс разделяет один id, поэтому
бэкенд может пересобрать дерево между потоками и процессами.

| Тип | Роль | Размер |
|---|---|---|
| `TraceId` / `SpanId` | строгие 64-битные id; `0` = unset; рендер — 16-символьный hex | 8 Б |
| `SpanContext` | `{trace_id, span_id, sampled}` — передача между потоками | ≤ 24 Б |
| `SpanRecord` | значение, пересекающее границу со стоком | 320 Б |
| `SpanAttribute` | одна типизированная пара ключ/значение | 48 Б |
| `ScopedSpan` | RAII-гвард, в который вы пишете | 320 Б inline-записи |

Запись разделена чисто: **горячий путь** (старт и конец спана, сохранение
атрибутов), который никогда не аллоцирует, не блокируется и не делает syscall;
и **холодный путь** (настройка провайдера, фоновый consumer, стоки), на котором
происходит вся сериализация.

## 2. Быстрый старт

Самый короткий полный конвейер: один провайдер, один консольный сток, один
tracer, один спан.

```cpp
#include <nexigen/tracing/console_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>

namespace tracing = nexigen::tracing;

int main() {
    static tracing::ConsoleTraceSink sink{1};                 // stdout
    const auto config = tracing::ValidatedTracerProviderConfig::Builder{}.build();
    if (!config) { return 1; }
    static tracing::TracerProvider<1024, 32> provider{        // ~10 МиБ, static!
        *config, sink};

    if (!provider.initialize().has_value()) { return 1; }

    const auto tracer = provider.get_tracer("app");
    if (!tracer) { return 1; }

    {
        auto span = (*tracer)->start_span("do-work", tracing::SpanKind::Internal);
        span.set_attribute("iteration", 42);
        span.set_status(tracing::SpanStatus::Ok);
    }                                                          // конец здесь (RAII)

    if (!provider.flush().has_value()) { return 1; }           // дренаж + fsync
}
```

Консоль печатает по одной строке на спан:

```text
[trace 00000000001a2b3c] span=00000000004d5e6f parent=0000000000000000 (root) kind=Internal status=Ok name="do-work" dur=1234ns tid=42 at=main.cpp:12 attrs={iteration=42}
```

Три вещи в этом сниппете несущие:

* **`static`-хранилище.** `TracerProvider<1024, 32>` — примерно 10 МиБ (32 шарда
  × 1024 записи × 320 Б). Документировано размещать его в static-хранилище или в
  куче — никогда на стеке.
* **`initialize()` до записи.** Он калибрует stamp source каждого шарда и
  запускает фоновый consumer. Именно consumer реально доставляет спаны в сток.
* **Спан заканчивается на выходе из scope.** Гвард — RAII; деструкция помещает
  запись ровно один раз. `flush()` — это барьер дренажа, который делает всё
  долговечным до того, как вы это прочитаете.

## 3. Жизненный цикл

`TracerProvider` владеет всем отпечатком памяти inline и не является ни
копируемым, ни перемещаемым. Его жизненный цикл имеет строгую форму:

| Фаза | Вызов | Замечания |
|---|---|---|
| создание | `TracerProvider(config, sink[, meter][, diagnostics])` | без кучи, без потока; сток стёрт в указатели на функции |
| arm | `get_tracer(scope)` | placement-конструирует пул-хэндл |
| старт | `initialize()` | калибрует штампы, запускает CPU-pinned consumer (идемпотентно) |
| работа | `start_span(...)` / `set_*` | горячий путь |
| барьер | `flush()` | ждёт, пока каждый принятый спан станет sink-durable |
| стоп | `quiesce()` | дренаж, остановка воркера, запечатывание (идемпотентно) |
| разрушение | `~TracerProvider()` | дренаж на join, если не quiesce, затем стоп стока |

Гарантия разрушения — самая важная: принятый спан никогда не теряется.
Деструктор останавливает воркер (чей shutdown-путь вычитывает каждый шард) или —
если провайдер никогда не инициализировался — дренирует inline на разрушающем
потоке. После `quiesce()` провайдер **запечатан**: `get_tracer`/`flush` возвращают
`NotInitialized`, уже выданные хэндлы остаются memory-safe, а деструктор
пропускает второй дренаж. Хэндл, использованный после *разрушения* провайдера,
сообщает `NotInitialized` через `error()` гварда, а не падает по памяти.

Правила времени жизни по порядку:

1. сток должен пережить провайдер;
2. провайдер должен пережить каждый tracer и каждый спан-гвард;
3. разрушайте провайдер только после остановки потоков-производителей.

## 4. Tracer и иерархия фабрик

`Tracer` — это именованный scope: то же имя возвращает тот же хэндл, а имя
копируется в пул-слот. Инструменты может создавать только `Tracer`, а `Tracer` —
только `TracerProvider::get_tracer`; это обеспечено приватным `SpanPasskey`,
так что пользовательский код не может сконструировать спан напрямую.

```cpp
const auto tracer = provider.get_tracer("simulation");
if (!tracer) { /* InvalidArgument: имя > 47; BufferFull: пул исчерпан;
                  NotInitialized: провайдер разрушен */ }
(*tracer)->scope_name();       // "simulation"
```

Имя scope — не более 47 символов (встроенная граница имени записи); более
длинное имя отклоняется. Эффективный предел tracer'ов —
`min(config.max_tracers, 64)`.

## 5. Спаны

### 5.1 Старт спана

```cpp
[[nodiscard]] ScopedSpan<SC, MT>
start_span(std::string_view name, SpanKind kind, const SpanContext* parent = nullptr,
           std::source_location location = std::source_location::current()) noexcept;
```

`name` хранится inline (обрезается на 47); `location` по умолчанию — место
вызова, так что файл/функция/строка/колонка захватываются автоматически.
`parent` переопределяет активный спан потока — используется для связи между
потоками (§7).

Гвард конструируется в вашем хранилище через C++17 guaranteed elision: ни
копии, ни перемещения. Он **принадлежит одному потоку-владельцу**: изменяйте и
разрушайте его в том потоке, который его начал.

### 5.2 Атрибуты

`set_attribute(key, value)` имеет шесть перегрузок — `int`, `std::int64_t`,
`std::uint64_t`, `double`, `bool`, `std::string_view` — каждая возвращает `bool`
(`true` = сохранено). Отклонённое сохранение ничего не меняет.

```cpp
auto span = (*tracer)->start_span("query", tracing::SpanKind::Server);
span.set_attribute("retries", 3);                    // int   → рука Int64
span.set_attribute("bytes", std::uint64_t{1} << 40); // Uint64
span.set_attribute("ratio", 0.5);                    // double
span.set_attribute("ok", true);                      // bool
span.set_attribute("tag", "hil");                    // string, inline-копия
```

Пределы и что происходит на каждой границе:

| Граница | Значение | Поведение |
|---|---|---|
| число атрибутов | `MaxAttributes = 4` | 5-й `set_attribute` возвращает `false`, ничего не меняется |
| длина ключа | 15 символов | более длинный ключ отклоняется целиком (не обрезается) |
| строковое значение | ≤ 23 символов | копируется во встроенную руку |
| строковое значение | > 23 символов | хранится как **zero-copy view** |

Правило zero-copy строки — единственная ловушка, которую нужно усвоить: строковое
значение длиннее 23 байт *просматривается*, а не копируется. Хранилище должно
пережить дренаж спана — строковые литералы и program-static таблицы подходят;
временный буфер повиснет к моменту, когда consumer его отрендерит.

```cpp
span.set_attribute("config", std::string_view{computed_name.data(),
                                              computed_name.size()}); // НЕВЕРНО: временно
span.set_attribute("config", "literal-or-static");                   // ВЕРНО
```

### 5.3 Статус и конец

```cpp
span.set_status(tracing::SpanStatus::Ok);   // или Error; Unset — стартовое значение
span.end();                                 // явный, идемпотентный
```

`set_status` возвращает `false`, если спан неактивен или уже завершён. `end()`
помещает запись один раз и возвращает `true` на этом вызове; деструкция после —
no-op (он также ставит бит `flag_ended_explicit`, так что запись фиксирует, *как*
спан завершился). `active()` сообщает, жив ли спан, а `context()` отдаёт
`{trace_id, span_id, sampled}` для связи между потоками (§7).

### 5.4 Неактивный гвард

Не каждый `start_span` даёт записывающий спан. Когда провайдер отключён,
sampling = `Drop`, пул шардов исчерпан, бюджет скорости превышен или хэндл мёртв,
`start_span` возвращает **неактивный** гвард (`owner_ == nullptr`): каждый мутатор
возвращает `false` и ничего не делает, деструкция ничего не помещает, а
thread-local стек не тронут. Проверяйте `span.error()`, чтобы отличить одну
значимую ошибку: `Ok` — для decision-короткого замыкания, `NotInitialized` — для
мёртвого хэндла провайдера.

## 6. Модель данных в деталях

### 6.1 Идентификаторы

`TraceId` и `SpanId` — 8-байтовые обёртки над `std::uint64_t`. Полностью нулевое
значение — sentinel «unset» (ноль также является маркером «нет родителя» в
записи). Генерация thread-local, wait-free, без аллокаций и никогда не даёт ноль.

```cpp
const tracing::TraceId t = tracing::TraceId::generate();
t.value();        // сырой uint64
t.is_unset();     // == 0
t.to_string();    // "00000000001a2b3c" (16-символьный lowercase hex)
```

### 6.2 Запись

`SpanRecord` — фиксированное 320-байтовое (пять cache line), `alignas(64)`,
trivially copyable значение. Его раскладка закреплена `static_assert`'ами, так
что рефакторинг, сдвинувший поле, ломает сборку, а не молча меняет wire-формат.
Вы редко конструируете её напрямую — гвард заполняет её фиксированными смещениями —
но *читаете* её в стоках:

```cpp
record.trace_id; record.span_id; record.parent_span_id;
record.kind; record.status; record.thread_id;          // кэшированный SYS_gettid
record.start; record.end;                              // монотонные наносекунды
record.file_name; record.function_name; record.line; record.column; // source_location
record.name_view();                                    // имя спана
record.duration_ns();                                  // end - start (0, если инвертировано)
record.attributes[0 .. record.attribute_count - 1];
```

### 6.3 Атрибуты

`SpanAttribute` — 48-байтовый tagged union: 16-байтовый встроенный ключ,
1-байтовый тег типа (`SpanAttributeType::{Int64, Uint64, Double, Bool, String}`) и
24-байтовый union значений. Строки дополнительно разделены на встроенную руку
(≤ 23 байта) и руку zero-copy view, различаемые внутренним флагом `text_inline`.

```cpp
const tracing::SpanAttribute& attr = record.attributes[i];
attr.key_view();       // ключ
attr.type;             // какая рука значения жива
attr.text_view();      // строковое значение (пусто для не-String)
```

### 6.4 Виды и статус

`SpanKind` совместим с OTel: `Internal` (по умолчанию), `Server`, `Client`,
`Producer`, `Consumer`. `SpanStatus` — это `Unset` (стартовое), `Ok`, `Error`. Оба
являются `std::uint8_t`-перечислениями с `to_string`/`from_string`, небросающим
JSON и `std::formatter`.

## 7. Иерархии и распространение

### 7.1 Вложение в одном потоке

Без явного родителя спан наследует от вершины **активного стека спанов**
вызывающего потока. Откройте спан — и следующий спан в том же потоке станет его
ребёнком автоматически.

```cpp
auto root = (*tracer)->start_span("step", tracing::SpanKind::Internal);
{
    auto child = (*tracer)->start_span("sub", tracing::SpanKind::Server);
    // child.parent_span_id == root.span_id, тот же trace_id
}
```

Стек ограничен глубиной 16. Спан, начатый за этой глубиной, записывается как
**bounded root** — свежий trace id и нулевой родитель — так что runaway-рекурсия
даёт ограниченное число связанных спанов вместо бесконечно растущего фрейма.

### 7.2 Связь между потоками

Чтобы связать ребёнка в другом потоке, захватите контекст живого спана и
передайте его как явного родителя:

```cpp
const tracing::SpanContext ctx = root.context();   // {trace_id, span_id, sampled}
std::jthread worker([tracer = *tracer, &ctx] {
    auto child = tracer->start_span("worker", tracing::SpanKind::Client, &ctx);
    // child разделяет ctx.trace_id; child.parent_span_id == ctx.span_id
});
```

`SpanContext` trivially copyable и ≤ 24 байт, поэтому помещается в ограниченную
очередь между потоками. Явный родитель всегда побеждает активный стек, а новый
спан пушит собственный фрейм — так что *следующий* same-thread спан воркера
связывается со спаном воркера, а не обратно с источником.

### 7.3 Межпроцессное распространение

Трейс, полученный из другого процесса, связывает первый локальный спан через
thread-local `TraceContext`:

```cpp
// Подписчик извлекает ids из принятого TraceHeader в TraceContext потока;
// следующий локальный спан их наследует.
auto span = (*tracer)->start_span("handle-message", tracing::SpanKind::Consumer);
```

Публикаторы прикрепляют заголовок через `make_trace_header(sequence)`, а свежий
трейс начинается через `NEXIGEN_TRACE_NEW_ROOT(name)`. См. §10.3 и
[`trace-daemon.md`](trace-daemon.md) для полной межпроцессной истории.

## 8. Runtime-управление, rate limiting и дропы

### 8.1 Enable и sampling

Провайдер держит один relaxed control-байт: бит 0 — «включено», биты 1–2 — это
`SamplingDecision` (`Drop` или `RecordAndSample`). Один relaxed load на старт
спана — изменение ничего не стоит на стороне producer.

```cpp
provider.set_enabled(false);                       // спаны коротко замыкаются (~1 нс)
provider.set_enabled(true);
provider.set_sampling(tracing::SamplingDecision::Drop);   // без записи
provider.set_sampling(tracing::SamplingDecision::RecordAndSample);
const bool on = provider.is_enabled();
const tracing::SamplingDecision s = provider.sampling();
```

Движка sampling-политики нет — `Drop`/`RecordAndSample` это весь словарь,
применяемый единообразно.

### 8.2 Бюджет скорости спанов

`ValidatedTracerProviderConfig::max_spans_per_window()` и `window_ns()` (оба
ненулевые) включают per-thread токен-бюджет: не более N спанов за окно, enforced до любого
взаимодействия с очередью. Отклонённый спан возвращает неактивный гвард и
считается в `rate_limited`.

### 8.3 Видимость дропов

Спаны никогда не теряются молча. `DroppedStats` сообщает три причины дропа:

```cpp
const tracing::DroppedStats d = provider.dropped();
d.rate_limited;    // бюджет скорости спанов отклонил его
d.buffer_full;     // кольцо шарда потока было полным
d.slot_exhausted;  // нет свободного слота шарда (продюсеров больше MaxThreads)
d.total();
```

Sampling `Drop` и отключённый провайдер — это *решения*, а не дропы, поэтому они
здесь не появляются. Если вы передадите meter (`core::concepts::MeterLike`) в
конструктор провайдера, он также привяжет три счётчика — `started`,
`dropped.buffer_full`, `dropped.slot_exhausted` — так что дропы появятся в вашем
конвейере метрик. `ring_size()` и `ring_empty()` дают relaxed-снимок отложенного
числа записей для диагностики.

## 9. Модель конкурентности

`TracerProvider<ShardCapacity, MaxThreads>` владеет `MaxThreads` SPSC-кольцами по
`ShardCapacity` записей, одним single-writer `StampSource` на слот и per-shard
счётными ячейками. Поток `N` пишет только в свой шард; единственный фоновый
consumer вычитывает все шарды round-robin.

На принятом горячем пути нет **ни блокировок, ни CAS, ни аллокаций**: старт спана
трогает один relaxed control-load, thread-local карту слотов, свой stamp source и
свою счётную ячейку; конец спана трогает `try_push` своего шарда и обрезает
thread-local стек. Полный шард — это посчитанный `buffer_full`-дроп, а не блок.
Потоки за пределами `MaxThreads` (32 по умолчанию) не получают шард и считаются
как `slot_exhausted` — снова без блокировки.

Consumer сам себя пинит на настроенный CPU, дренирует ограниченными батчами с
idle-backoff, отвечает на flush-запросы, а на shutdown вычитывает всё, что ещё
стоит в очереди, прежде чем остановить сток.

## 10. Стоки

Контракт стока — `concepts::TraceSink`: структурный концепт, без базового класса,
без виртуальной диспетчеризации:

```cpp
[[nodiscard]] core::Status start() noexcept;                   // холодный, один раз
[[nodiscard]] core::Status on_event(const SpanRecord&) noexcept; // горячий (consumer)
[[nodiscard]] core::Status flush() noexcept;                   // барьер
void stop() noexcept;                                           // холодный
std::string to_string() const;                                  // диагностика
```

Провайдер стирает тип стока в пять указателей на функции при создании, так что
consumer никогда не платит за виртуальный вызов. `on_event` работает на фоновом
потоке consumer; не аллоцируйте и не блокируйтесь там — батч дренажа шарда ждёт
его.

### 10.1 `NullTraceSink`

Самый дешёвый соответствующий сток: принимает и отбрасывает всё, без syscall и
без аллокаций. Полезен для benchmark'ов и для отключения вывода при сохранении
живого конвейера.

### 10.2 `ConsoleTraceSink`

Одна человекочитаемая строка на спан в дескриптор (stdout по умолчанию),
отрендеренная через фиксированные 1024-байтовые стековые буферы и `std::to_chars`
— без iostreams, без per-record аллокаций. Управляющие байты в именах/атрибутах
экранируются, так что спан не может вставить перевод строки или terminal-escape.
Строки обрезаются на 1024 байтах.

### 10.3 `JsonFileTraceSink`

Ротация и rate-limited JSON-lines: один полный JSON-объект на спан, UTC ISO-8601
метки, hex-идентификаторы, канонический kind/status, типизированные атрибуты.

```cpp
tracing::JsonFileTraceSinkConfig config{};
config.path = "/var/log/nexigen/traces/spans";
config.app_name = "sim";
config.rotation = tracing::RotationPolicy::Hourly; // None | Hourly | Daily
config.max_spans_per_window = 100'000;             // 0 = без ограничения
config.window_ns = 1'000'000'000;                  // окно 1 с
tracing::JsonFileTraceSink file_sink{config};
```

Ротация управляется собственным UTC-временем входящих спанов (без таймера, без
polling): `Hourly` именует следующий файл `<prefix>.<YYYYMMDDTHH>`, `Daily` —
`<prefix>.<YYYYMMDD>`, а `None` держит один файл. Rate limiting отбрасывает
избыточные спаны *не записывая их* и эмитит точную строку drop-summary на границе
окна. `flush()` — это `fsync`. Строка, не влезшая в фиксированный scratch,
отбрасывается целиком и считается (видно в `to_string()`), а неоткрываемый путь
всплывает как `SystemError` — записи никогда не теряются молча.

### 10.4 `ChromeTraceSink`

Пишет один Perfetto-загружаемый JSON-объект на весь прогон:

```cpp
tracing::ChromeTraceSinkConfig config{};
config.path = "/tmp/trace.json";
tracing::ChromeTraceSink chrome_sink{config};
```

`start()` пишет `{"traceEvents":[`, каждый спан становится одним полным событием
`"ph":"X"` (целые микросекунды относительно первого дренированного спана),
`stop()` пишет закрывающий `]}` так, что файл парсится как одно значение. `args`
несут trace/span/parent ids в hex плюс каждый атрибут. Откройте результат на
ui.perfetto.dev. Усечение до микросекунд — только для отображения; JSONL-сток
сохраняет полные наносекундные метки.

### 10.5 `CompositeTraceSink`

Веер по разнородным стокам, без виртуальной таблицы, без short-circuit:

```cpp
using Sink = tracing::CompositeTraceSink<tracing::ConsoleTraceSink,
                                         tracing::JsonFileTraceSink,
                                         tracing::NullTraceSink>;
static Sink sink{
    tracing::ConsoleTraceSink{1},
    tracing::JsonFileTraceSink{{"/tmp/spans.jsonl", "sim",
                                tracing::RotationPolicy::Daily, 0, 0}},
    tracing::NullTraceSink{}};
```

Каждый член получает каждый спан; сбой одного члена не морит остальных, а
композит возвращает первую ошибку. `start`/`flush`/`stop` посещают каждого члена;
`get<Index>()` / `get<Type>()` достают члена по позиции или типу.

### 10.6 `Iceoryx2TraceSink` (отдельная цель `nexigen_tracing_com`)

Публикует один pointer-free `SpanFrame` на спан через iceoryx2 zero-copy shared
memory. Ему нужен `com::Node` и явный `start()`:

```cpp
tracing::ValidatedIceoryx2TraceSinkConfig::Builder config_builder;
config_builder.set_service_name("nexigen/trace/stream")
    .set_app_id(core::AppId::from_literal("TRCE"));
const auto config = config_builder.build(); // service_name, app_id, глубина буфера
if (!config) { return 1; }
tracing::Iceoryx2TraceSink sink{*config, &node};
if (!sink.start().has_value()) { /* ... */ }
```

Кадр, который не удалось опубликовать (нет слота или очередь приёмника полна),
отбрасывается и считается, никогда не блокируя consumer; per-publisher sequence
делает пропуск наблюдаемым. Source-локации пересекают границу как memoized
FNV-1a хэши. `published()`, `dropped()`, `hash_hits()`, `hash_misses()` показывают
собственный учёт стока.

### 10.7 Свой сток

Любой тип с пятью членами выше удовлетворяет `concepts::TraceSink`. Пример
nested-and-cross-thread поставляется именно с таким стоком как fixture
проверки:

```cpp
// examples/tracing/ex_nested_and_cross_thread_spans.cpp (сокращено)
class TimelineSink {
public:
    core::Status start() noexcept { return {}; }
    core::Status on_event(const tracing::SpanRecord& record) noexcept {
        records_.push_back(record);
        return {};
    }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
    std::string to_string() const {
        return "TimelineSink(records=" + std::to_string(records_.size()) + ")";
    }
    const std::vector<tracing::SpanRecord>& records() const noexcept { return records_; }
private:
    std::vector<tracing::SpanRecord> records_{};
};
```

Это полный контракт — остальное делает провайдер.

## 11. Конфигурация

`ValidatedTracerProviderConfig` — неизменяемое значение с приватным хранилищем,
создаваемое через вложенный `Builder`, валидированный `from_json` или
`make_validated_tracer_provider_config()`; бывший сырой DTO `TracerProviderConfig`
удалён (ADR 0120). Его accessors:

| Accessor | По умолчанию | Смысл |
|---|---|---|
| `background_cpus()` | пусто | пул CPU consumer (задаётся через builder) |
| `max_tracers()` | 16 | эффективный предел пула tracer'ов (≤ 64) |
| `max_spans_per_window()` | 0 | бюджет скорости спанов (0 = без ограничения) |
| `window_ns()` | 0 | длина rate-окна (0 = без ограничения) |
| `worker_poll_interval_us()` | дефолт tuning | потолок idle-сна consumer (кламп 50–100 000 мкс) |

`load_tracing_settings(path, out)` читает явный JSON-файл и применяет
переопределения окружения, поле за полем, всегда заполняя `out` best-effort.

```cpp
tracing::Settings settings{};
const core::Status status = tracing::load_tracing_settings(path, settings);
// settings.options     — best-effort опции провайдера
// settings.sinks.file  — JsonFileTraceSinkConfig
// settings.loaded   — файл существовал и распарсился
// settings.diagnostics — каждая некритичная проблема, с источником и полем
```

```json
{
  "max_tracers": 32,
  "max_spans_per_window": 100000,
  "window_ns": 1000000000,
  "worker_thread": { "name": "trace-consumer", "cpus": [3] },
  "sinks": {
    "file": { "path": "/var/log/nexigen/traces/spans", "rotation": "Daily",
              "max_spans_per_window": 0, "window_ns": 0 }
  }
}
```

Устаревший верхнеуровневый объект `sink` диагностируется и игнорируется;
принимается только вложенная схема `sinks.file`. Переопределения окружения:
`NEXIGEN_TRACING_CORE_MASK`,
`NEXIGEN_TRACING_MAX_TRACERS` (кламп 1–64),
`NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, `NEXIGEN_TRACING_WINDOW_NS`. Приоритет:
дефолты → файл → окружение; отсутствующий файл — не ошибка, а некорректное
значение сохраняет предыдущее.

## 12. Модель ошибок и диагностика

| Симптом | Причина / решение |
|---|---|
| `initialize()` падает | некорректная worker-спека, или обязательный шаг affinity, или сбой калибровки штампов |
| `get_tracer` → `InvalidArgument` | имя scope > 47 символов |
| `get_tracer` → `BufferFull` | увеличьте `max_tracers` (≤ 64) |
| `get_tracer`/`flush` → `NotInitialized` | провайдер запечатан/разрушен |
| `span.error()` → `NotInitialized` | провайдер tracer'а разрушен |
| спаны не доставляются | `initialize()` не запускался, или `set_enabled(false)` / sampling `Drop` |
| спаны пропадают под нагрузкой | `dropped()` показывает `buffer_full` (увеличьте `ShardCapacity`) или `slot_exhausted` (увеличьте `MaxThreads`) |
| спаны пропадают с постоянной скоростью | бюджет скорости отклонил их (`rate_limited`) |
| `set_attribute` возвращает `false` | 5-й атрибут, ключ > 15 символов, или спан неактивен/завершён |
| длинный строковый атрибут — мусор | это zero-copy view над вышедшим из scope хранилищем — используйте литералы/static |
| глубокая рекурсия даёт много корней | активный стек ограничен 16; более глубокие спаны записываются как bounded roots |
| строка JSONL отсутствует | не влезла в scratch (отброшена целиком, посчитана) или бюджет скорости её отбросил |
| в JSONL нет UTC | опубликованная база времени не покрывает моменты спана (метка `null`, никогда не выдумывается) |

## 13. Правила большого пальца

1. Размещайте провайдер в **static-хранилище или в куче** — он ~10 МиБ.
2. **Инициализируйте до записи, flush до чтения, разрушайте после join.**
3. Один `Tracer` на логический scope; кэшируйте хэндл и `SpanContext` — горячий
   путь никогда не резолвит имена.
4. Предпочитайте RAII-спаны; вызывайте `end()` явно только когда конец должен
   предшествовать выходу из scope.
5. Держите атрибуты в пределах нужных четырёх; для длинных строковых значений
   используйте литералы.
6. Никогда не аллоцируйте, не форматируйте и не блокируйтесь в `on_event`, и
   никогда не вызывайте `to_string()` на пути записи.
7. Читайте `dropped()` / счётчики провайдера в отчёте об остановке — дропы это
   телеметрический сигнал, а не краш.
8. Ветвитесь по каждому `Result` через `has_value()` / `*result` / `.error()`.

## Куда дальше

* [`trace-daemon.md`](trace-daemon.md) — центральный демон flight-recorder.
* `examples/tracing/*.cpp` — два запускаемых самопроверяющихся примера.
* `openspec/specs/tracing/*` — нормативный контракт поведения по возможностям.
