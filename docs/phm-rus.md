# nexigen::phm — Platform Health Management

`nexigen::phm` — это слой **Platform Health Management (PHM)**: демон здоровья
(`nexigen-phmd`), клиент на стороне приложения и общий словарь. Он наблюдает
набор supervised-приложений через три дополняющие проверки — **Alive**
(живость), **Logical** (логика) и **Deadline** (дедлайн) — сворачивает каждый
процесс в четырёхстатусную машину состояний и реагирует на отказ через
лестницу восстановления, которая заканчивается аппаратным сторожевым таймером.
Всё работает поверх событийного паттерна iceoryx2: без сокетов и без
сериализации на hot path.

Статья описывает структуру (демон, клиент, типы) и функции (движок супервизии,
каналы, поверхности восстановления и сторожевого таймера).

---

## Три участника

Здоровое развёртывание nexigen включает три вида процессов, и `nexigen::phm` —
средний из них:

- **Supervised-приложения** публикуют *контрольные точки* (id на шаг потока
  управления) и *состояние здоровья* через клиент.
- **Демон PHM** (`nexigen-phmd`) слушает, крутит машины состояний супервизии и
  решает, когда восстанавливать.
- **Execution Manager** и **State Manager** выполняют восстановление: EM
  перезапускает процесс, а SM переводит Function Group в `SafeState`.

Демон — единственный писатель своего состояния: он крутит цикл на WaitSet,
который блокируется на активациях iceoryx2 плюс интервальный тик, так что
ожидание потребляет 0% CPU, а движку не нужны блокировки.

---

## Модель супервизии

Движок `Supervisor` держит по одной headless-машине состояний на процесс
манифеста, питаемой активациями контрольных точек и интервальными тиками. Все
hot path — O(1) от размера манифеста: маленькие линейные проходы по
предвыделенным векторам, без аллокаций и блокировок.

```cpp
// include/nexigen/phm/supervisor.hpp
class Supervisor {
public:
    explicit Supervisor(PhmManifest manifest);
    void on_checkpoint(std::size_t index, std::uint32_t checkpoint_id,
                       Clock::time_point now) noexcept;      // принять контрольную точку
    void on_alive_tick(std::size_t index, Clock::time_point now) noexcept; // интервальный тик
    void on_execution_state(std::size_t index, EmLifecycleState state,
                            std::string_view function_group = {}) noexcept;
    [[nodiscard]] SupervisionStatus status(std::size_t index) const noexcept;
    [[nodiscard]] FaultKind last_fault(std::size_t index) const noexcept;
    [[nodiscard]] bool exhausted(std::size_t index) const noexcept;
};
```

### Супервизия по живости (Alive)

Демон ожидает хотя бы одну контрольную точку за *окно живости*. С объявленным
ожидаемым числом окно падает, когда счётчик выходит за инклюзивный диапазон
`[expected - min_margin, expected + max_margin]`; без него действует устаревшее
правило «хотя бы одна с прошлого тика». Контрольная точка, пришедшая быстрее
`alive_min_margin_ms` после предыдущей, игнорируется целиком — это **защита от
babbling idiot**: флудящий процесс не может искусственно держать окно живым.

### Супервизия по логике (Logical)

Каждая контрольная точка проверяется против направленного графа переходов
манифеста: контрольная точка принимается только если из предыдущей существует
ребро `from -> to`. Движок также отслеживает **fork/join-области**: fork кладёт
кадр, каждый вход ветки ставит бит, а join снимает кадр только после того, как
все ветки были пройдены. Внеочередной join, join с непройденными ветками или
fork сверх фиксированной глубины стека — логический отказ.

### Супервизия по дедлайну (Deadline)

Каждая пара `source -> target` объявляет инклюзивное окно `[min_ms, max_ms]`.
Движок заводит часы при приходе `source` и, когда приходит `target`, фиксирует
отказ, если прошедшее время вышло за окно.

---

## Машина состояний

Три проверки питают одну per-process машину:

```cpp
// include/nexigen/phm/supervision_status.hpp
enum class SupervisionStatus : std::uint8_t {
    Ok,        // все проверки прошли
    Failed,    // одиночный отказ в пределах допуска
    Expired,   // отказы превысили допуск; запускается восстановление
    Exhausted, // бюджет рестарта исчерпан; эскалация вместо нового рестарта
};
```

Отказ в пределах `failed_supervision_cycles_tolerance` даёт `Failed`; серия сверх
него — `Expired` (запускает восстановление); а `Exhausted` означает, что бюджет
рестарта исчерпан, и процесс эскалирует вместо повторного рестарта.

Машина **вооружена жизненным циклом**: демон также потребляет события
жизненного цикла процесса от Execution Manager.

```cpp
// include/nexigen/phm/em_lifecycle.hpp
enum class EmLifecycleState : std::uint8_t {
    Unknown,      // до изменений: следовать контрольным точкам как раньше
    Running,      // вооружить супервизию, сбросить отказы и дедлайн-часы
    Terminating,  // приостановить: намеренная остановка — не отказ
    Terminated,   // приостановить
    Failed,       // бюджет рестарта исчерпан -> Exhausted
};
```

Это механизм, позволяющий PHM отличить намеренную остановку от отказа Alive.

---

## Канал здоровья

Канал — это транспортный контракт. Состояние едет как id события iceoryx2,
поэтому демон получает переход без сокета и без шага сериализации.

```cpp
// include/nexigen/phm/health_state.hpp
enum class HealthState : std::uint8_t { Ok, Warning, Error, Critical };

// include/nexigen/phm/health_channel.hpp
class HealthChannel {
public:
    [[nodiscard]] static com::Result<HealthChannel> create(com::Node& node,
                                                           const com::ServiceName& name) noexcept;
    [[nodiscard]] com::Status set_state(HealthState state) noexcept; // hot path
};

// include/nexigen/phm/checkpoint.hpp
class CheckpointEmitter {
public:
    [[nodiscard]] static com::Result<CheckpointEmitter> create(com::Node& node,
                                                               const com::ServiceName& name) noexcept;
    [[nodiscard]] com::Status emit(std::uint32_t checkpoint_id) noexcept; // hot path
};
```

`CheckpointEmitter::emit` публикует событие, чей id *и есть* id контрольной
точки; слушатель демона получает его как активацию. `HealthChannel::set_state`
публикует переход `HealthState` тем же способом. Оба неблокирующие, так что
медленный слушатель никогда не останавливает издающий поток. Фабрики `create`
инжектируемы (`Phm_checkpoint_channel`, `Phm_health_channel`).

---

## Клиент на стороне приложения

`SupervisedEntity` объединяет клиентскую поверхность, которую приложение
использует из своего цикла тика:

```cpp
// include/nexigen/phm/supervised_entity.hpp
class SupervisedEntity {
    // report_checkpoint(id)  -> прогресс живости / логики / дедлайна
    // report_health(state)   -> сообщение о невосстановимом отказе
    // current_group_state(g) -> неблокирующее чтение опубликованного SM состояния Function Group
    // claim_identity()       -> опциональный claim идентичности для записи с гейтом
};
```

`current_group_state` читает опубликованное State Manager'ом состояние Function
Group через паттерн Field, так что приложение реагирует на переход `SafeState` в
своём собственном тике.

---

## Идентичность

Потоки контрольных точек гейтятся по идентичности. Процесс заявляет свой pid по
выделенному каналу; демон проверяет владельца pid через `/proc`, гейтит
контрольные точки этим claim'ом и поднимает security-событие, когда claim не
совпадает. `ClaimConfig` (в `supervised_entity.hpp`) объявляет канал claim и
событие, а сущность перепубликует claim не чаще раза за интервал, чтобы
рестарт демона самовосстанавливался без handshake.

---

## Манифест

Демон читает один декларативный JSON-манифест при старте (только JSON; YAML —
будущий конвертер).

```cpp
// include/nexigen/phm/phm_manifest.hpp
struct PhmManifest {
    std::vector<SupervisedProcess> processes{};
    runtime::ThreadSpec bg_thread{};             // запасной поток инфраструктуры
    runtime::ThreadSpec fault_storage_thread{};  // спецификация писателя fault-log
    WatchdogConfig watchdog{};                // аппаратный сторожевой таймер (по умолчанию выключен)
    std::uint64_t recovery_timeout_ms{1000};  // таймаут подтверждения SM (0 отвергается)
};

struct SupervisedProcess {
    std::string name{};                       // имя приложения
    std::string service_name{};               // id сервиса iceoryx2 (канал контрольных точек)
    std::uint64_t alive_reference_cycle_ms{0};// длина окна живости
    std::uint64_t alive_min_margin_ms{0};     // минимальный интервал (babbling-idiot)
    std::uint64_t alive_max_margin_ms{0};     // максимальный разрыв в окне
    std::uint64_t failed_supervision_cycles_tolerance{0};
    std::int64_t alive_expected_indications{0}; // ожидаемое число (0 = хотя бы одна)
    std::int64_t alive_min_margin_cycles{0};
    std::int64_t alive_max_margin_cycles{0};
    bool safety_critical{false};              // эскалация напрямую в SafeState
    std::optional<std::uint32_t> expected_uid{}; // гейт контрольных точек на проверенный claim
    std::vector<std::uint32_t> checkpoints{};
    std::vector<CheckpointTransition> transitions{};  // граф логики
    std::vector<LogicalFork> logical_forks{};         // fork/join-области
    std::vector<DeadlinePair> deadlines{};            // source->target [min,max]
    std::vector<RecoveryRule> recovery_rules{};       // действия при Expired
};
```

`validate_phm_manifest` — это cold-path проверка до старта супервизии: отвергает
нарушения неотрицательных счётчиков, некорректные fork-области и период подачи
сторожевого таймера, который не положителен или больше половины таймаута.

---

## Восстановление

Восстановление — лестница эскалирующих действий:

```cpp
// include/nexigen/contracts/recovery_action.hpp
namespace nexigen::contracts {
enum class RecoveryAction : std::uint8_t {
    RestartProcess,           // попросить EM перезапустить упавший процесс
    SwitchFunctionGroupState, // эскалация: перевести Function Group в SafeState
    TriggerWatchdogReset,     // эскалация: жёсткий сброс через аппаратный сторожевой таймер
};
} // namespace nexigen::contracts
```

- **RestartProcess** — локальное восстановление по request-response каналу PHM→EM.
- **SwitchFunctionGroupState** — эскалация через интерфейс StateClient.
- **TriggerWatchdogReset** — последний рубеж: локальное действие через сторожевой
  таймер.

Процесс `safety_critical` эскалирует напрямую в SafeState; пустой список правил
эскалирует safety-critical дефолт. `FaultKind` помечает записанный отказ, чтобы
оператор мог отличить aliveness gap от determinism violation:

```cpp
// include/nexigen/phm/fault_kind.hpp
enum class FaultKind : std::uint8_t {
    AliveFailure, LogicalFailure, DeadlineFailure, UnknownGroup
};
```

Отказы хранятся **неблокирующе** (`fault_storage.hpp`, с опциональной проверкой
SHA-256 в `fault_log_verify.hpp`).

---

## Сторожевой таймер

Демон владеет аппаратным сторожевым таймером и привязывает политику подачи к
результатам супервизии, так что невосстановимый отказ супервизии или пропущенный
цикл жёстко сбрасывает платформу.

```cpp
// include/nexigen/phm/watchdog.hpp
class Watchdog {
public:
    [[nodiscard]] static core::Result<Watchdog> create(WatchdogDevice& device,
                                                       const WatchdogConfig& config) noexcept;
    void tick(Clock::time_point now, bool any_expired) noexcept; // кормить, когда здорово
    void stop_feeding() noexcept; // дать сработать аппаратному таймауту
    void disarm() noexcept;       // magic close при остановке
};
```

`tick` подаёт сигнал устройству раз за цикл, когда система здорова и цикл
держал период; подача прекращается, пока любой процесс `Expired` или цикл
пропустил период, и возобновляется на следующем здоровом цикле. `stop_feeding`
останавливает подачу без disarm, так что аппаратный таймаут срабатывает — сброс
сторожевого таймера это локальное действие, а не запрос к EM. `disarm` выполняет
magic close при чистой остановке.

---

## Ключевые инварианты и gotcha

- **Цикл на WaitSet** — демон блокируется на активациях и интервальном тике;
  ожидание потребляет 0% CPU, движку не нужны блокировки (единственный писатель).
- **O(1) hot path** — маленькие линейные проходы по предвыделенным векторам;
  стоимость цикла не зависит от скорости потока контрольных точек.
- **Без сокетов и сериализации** — id контрольных точек и состояния здоровья едут
  как id событий iceoryx2.
- **Защита от babbling idiot** — контрольная точка быстрее `alive_min_margin_ms`
  игнорируется целиком.
- **Супервизия, вооружённая жизненным циклом** — `Terminating`/`Terminated`
  приостанавливают процесс, так что намеренная остановка никогда не сообщается
  как отказ.
- **Исчерпание эскалирует** — израсходованный бюджет рестарта эскалирует вместо
  повторного рестарта.
- **Гейт идентичности** — контрольные точки принимаются только после
  проверенного claim pid (с проверкой владельца через `/proc`); расхождение
  поднимает security-событие.

---

## Карта кода

| Забота | Заголовок / исходник |
|---|---|
| Движок супервизии | `include/nexigen/phm/supervisor.hpp`, `src/phm/supervisor.cpp` |
| Словарь статуса / отказа / действия / жизненного цикла | `supervision_status.hpp`, `fault_kind.hpp`, `include/nexigen/contracts/recovery_action.hpp`, `em_lifecycle.hpp` |
| Канал здоровья + контрольная точка | `health_channel.hpp`, `checkpoint.hpp`, `health_state.hpp` |
| Клиент на стороне приложения | `supervised_entity.hpp` |
| Манифест | `phm_manifest.hpp`, `logical_fork.hpp`, `src/phm/phm_manifest.cpp` |
| Идентичность | `checkpoint_identity.hpp`, `checkpoint_claim.hpp`, `claim_publisher.hpp`, `claim_registry.hpp`, `src/phm/checkpoint_identity.cpp` |
| Восстановление | `recovery.hpp`, `recovery_ack.hpp`, `recovery_ack_tracker.hpp`, `recovery_request.hpp`, `recovery_response.hpp`, `recovery_reason.hpp`, `recovery_outcome.hpp` |
| Сторожевой таймер | `watchdog.hpp`, `watchdog_config.hpp`, `watchdog_device.hpp`, `watchdog_state.hpp`, `posix_watchdog_device.hpp`, `src/phm/watchdog.cpp`, `src/phm/posix_watchdog_device.cpp` |
| Хранение отказов | `fault_storage.hpp`, `fault_log_verify.hpp`, `src/phm/fault_storage.cpp`, `src/phm/fault_log_verify.cpp` |
| Security-события | `security_event.hpp`, `security_event_kind.hpp` |
