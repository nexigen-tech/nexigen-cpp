# Привязка к ядрам, планировщики и приоритеты потоков в nexigen::exec

`nexigen::exec` привязывает фоновые потоки к ядрам CPU, выбирает Linux-политики
планировщика и задаёт real-time приоритеты через один тип — `runtime::ThreadSpec` —
и применяет его через небольшой набор POSIX-сисколлов. Статья описывает словарь,
правила валидации, точную последовательность применения и то, как манифест suite
мапит каждую часть на собственные потоки менеджера исполнения и на
supervised-процессы-дети, с примерами манифестов.

---

## Словарь

### `CpuSet` — 1024-битная маска аффинности

```cpp
// include/nexigen/runtime/thread_management.hpp
class alignas(64) CpuSet {  // 128 байт, выравнивание на cache line
    static constexpr CpuSet from_core_mask(std::uint64_t mask) noexcept; // биты 0..63
    static constexpr Result<CpuSet> from_cpus(std::span<const std::uint32_t>) noexcept;
    std::string to_string() const;  // "0,2-4,70", или "[]" когда пусто
};
```

Набор держит до CPU 1023. `from_core_mask` мапит устаревшую 64-битную маску,
`from_cpus` принимает список id и отвергает дубли и out-of-range id, а
`to_string` рендерит компактную восходящую форму. В JSON `CpuSet` — массив id
ядер, например `"cpus": [0, 1, 2, 3]`.

### `SchedulingPolicy` и `ThreadApplyMode`

```cpp
// include/nexigen/runtime/thread_management.hpp
enum class SchedulingPolicy : std::uint8_t {
    Other, // "other" -> SCHED_OTHER (разделение времени)
    FIFO,  // "fifo"  -> SCHED_FIFO  (fixed-priority real-time)
    RR     // "rr"    -> SCHED_RR    (round-robin real-time)
};
enum class ThreadApplyMode : std::uint8_t {
    BestEffort, // "best_effort" — попробовать каждый атрибут, сообщить отказы, работать дальше
    Required    // "required"    — прервать старт и откатить при любом отказе
};
```

### `ThreadSpec` — фиксированный запрос

```cpp
// include/nexigen/runtime/thread_management.hpp
class alignas(64) ThreadSpec {
    void set_cpus(const CpuSet&) noexcept;                       // пусто = наследовать аффинность
    Status set_name(std::string_view) noexcept;                  // <= 15 байт, без NUL
    constexpr Status set_scheduler(SchedulingPolicy, std::int32_t priority) noexcept;
    void set_apply_mode(ThreadApplyMode) noexcept;
    Status validate() const noexcept;
};
```

`ThreadSpec` по умолчанию запрашивает **никакой сисколл**: пустое имя и набор CPU
пропускают эти операции, а планировщик не настроен, пока не вызван
`set_scheduler`. Отдельный бит присутствия позволяет явно сбросить планировщик на
`Other, 0`, при том что дефолт всё ещё сохраняет унаследованную политику.

---

## Валидация

`validate_scheduler` заставляет соблюдать портируемый real-time диапазон Linux:

```cpp
// include/nexigen/runtime/thread_management.hpp
static constexpr Status validate_scheduler(SchedulingPolicy policy, std::int32_t priority) noexcept {
    if (policy == SchedulingPolicy::Other) {
        return priority == 0 ? Status{} : Status{std::unexpected(ErrorCode::InvalidArgument)};
    }
    if (policy == SchedulingPolicy::FIFO || policy == SchedulingPolicy::RR) {
        return priority >= 1 && priority <= 99
                   ? Status{}
                   : Status{std::unexpected(ErrorCode::InvalidArgument)};
    }
    return std::unexpected(ErrorCode::InvalidArgument);
}
```

`Other` требует приоритет 0; `FIFO`/`RR` требуют 1..99. Неверная пара — это
`InvalidArgument` до любого сисколла.

---

## Последовательность применения

Единственная точка входа — `apply_thread_spec_self`:

```cpp
// include/nexigen/runtime/thread_management.hpp
[[nodiscard]] inline Status apply_thread_spec_self(const ThreadSpec& spec,
                                                   ThreadApplyReport& report) noexcept {
    report = ThreadApplyReport{};
    const Status valid = spec.validate();
    if (!valid) { report.first_error_ = valid.error(); return valid; }

    report.requested_ = compute_requested_mask(spec);
    if (report.requested_ == 0U) return {};   // ничего не запрошено: без сисколла

    ThreadStateSnapshot snapshot{};
    snapshot_current(snapshot);               // захватить до, для отката

    const bool required = spec.apply_mode() == ThreadApplyMode::Required;
    if (requested & name_mask)      apply_name(spec, report);
    if (requested & affinity_mask)  apply_affinity(spec, report);
    if (requested & scheduler_mask) apply_scheduler(spec, report);

    if (required && report.failed_ != 0U) {
        rollback_applied_attributes(snapshot, report.applied_, report);
        return std::unexpected(ErrorCode::SystemError);
    }
    return {};
}
```

Атрибуты применяются в порядке **имя → аффинность → планировщик**, а откат идёт
в обратном (планировщик → аффинность → имя). Под капотом:

```cpp
// аффинность
fill_native_cpu_set(spec.cpus(), native);
::pthread_setaffinity_np(::pthread_self(), sizeof(native), &native);  // worker-поток

// планировщик
sched_param scheduler{};
scheduler.sched_priority = spec.priority();
::sched_setscheduler(0, native_policy(spec.policy()), &scheduler);
```

`native_policy` мапит `Other`/`FIFO`/`RR` в `SCHED_OTHER`/`SCHED_FIFO`/`SCHED_RR`.

Семантика двух режимов применения:

- **`best_effort`** — пробует каждый атрибут независимо, фиксирует каждый
  успех/отказ в `ThreadApplyReport` и продолжает работу даже при частичном
  отказе.
- **`required`** — при любом отказе восстанавливает захваченный снапшот
  (сначала планировщик, потом аффинность, потом имя) и возвращает `SystemError`.

---

## Что реально задаёт nexigen::exec

Важное различие — *чьи* атрибуты задаются.

### Собственные потоки EM

У менеджера исполнения два фоновых потока, и их размещение объявляется в
манифесте как полноценные объекты `ThreadSpec`:

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp  (PhmManifest аналогичен)
runtime::ThreadSpec execution_manager_control_thread{}; // размещение control-потока EM
runtime::ThreadSpec execution_manager_logger_thread{};  // размещение logger-потока EM
```

Они идут через `runtime::WorkerThread`, который вызывает `apply_thread_spec_self` на
worker до запуска его тела — так что control и logger потоки EM получают полную
обработку policy + priority + affinity (с откатом в режиме `required`).

### Процессы-дети

Supervised-ребёнок **не** получает от манифеста политику или приоритет
планировщика. У `AppSpec` нет полей policy/priority. Что `exec` задаёт ребёнку:

1. **Аффинность CPU** — из `AppSpec::cpus` (или дефолта `ResourceGroupConfig::cpus`),
   применяется внутри ребёнка до `exec`:

```cpp
// src/exec/control/execution_manager.cpp  (apply_child_environment)
if (!context.options->cpus.empty()) {
    cpu_set_t mask;
    core::thread_management_detail::fill_native_cpu_set(context.options->cpus, mask);
    if (::sched_setaffinity(0, sizeof(mask), &mask) != 0) {
        child_fail_setup(setup_fd, 2);   // статус setup 2 = отказ аффинности
    }
}
```

   `sched_setaffinity(0, ...)` пинит вызывающий процесс, а поскольку это
   выполняется до `execvp`, exec-образ наследует аффинность.

2. **Бюджет CPU в cgroup** — `ResourceGroupConfig::cpu_quota_us` и
   `cpu_period_us` становятся квотой/периодом cgroup v2 `cpu.max` для ребёнка.

3. **Capability real-time приоритета** — `AppSpec::allow_rt_priority` решает,
   останется ли `CAP_SYS_NICE` в capability bounding set ребёнка. По умолчанию
   ребёнок сбрасывает `CAP_SYS_NICE`, поэтому не может сам поднять планировщик
   до real-time политики; `allow_rt_priority: true` возвращает её.

Итак, разделение такое: **потоки** EM берут полный `ThreadSpec` (policy, priority,
affinity, name, mode); **дети** берут affinity + cgroup + RT capability и сами
управляют своей политикой планировщика, если им разрешено.

---

## Примеры манифестов

### Размещение потоков EM: control-поток припинен и real-time

`execution_manager_control_thread` — полноценный `ThreadSpec`: CPU 0,
`SCHED_FIFO` приоритет 80, режим `required` (старт прерывается, если применить
не удалось).

```json
{
  "version": 1,
  "suite_id": "pinned",
  "run_dir": "/var/run/nexigen/pinned",
  "artifacts_path": "/var/log/nexigen/pinned",
  "execution_manager_control_thread": {
    "name": "em-control",
    "cpus": [0],
    "policy": "fifo",
    "priority": 80,
    "mode": "required"
  },
  "execution_manager_logger_thread": {
    "cpus": [1],
    "policy": "other",
    "priority": 0,
    "mode": "best_effort"
  },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "cpus": [2, 3, 4, 5],
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

Ребёнок `worker` припинен к CPU 2–5; он наследует планировщик time-sharing и
сбрасывает `CAP_SYS_NICE`.

### RT-приоритет ребёнка (opt-in)

`allow_rt_priority: true` сохраняет `CAP_SYS_NICE`, так что ребёнок может сам
вызвать `sched_setscheduler` на real-time политику. Это несовместимо с ненулевым
`uid` (сброс учётных данных снимает capability).

```json
{
  "version": 1,
  "suite_id": "rt-child",
  "run_dir": "/var/run/nexigen/rt-child",
  "artifacts_path": "/var/log/nexigen/rt-child",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "control-loop",
      "instance": "1",
      "command": "/opt/nexigen/control-loop",
      "function_group": "app",
      "cpus": [0],
      "allow_rt_priority": true,
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "failure"
    }
  ]
}
```

### Resource group: бюджет CPU в cgroup + аффинность по умолчанию

`resource_groups` объявляет именованный бюджет; приложение присоединяется к нему
через `resource_group`.

```json
{
  "version": 1,
  "suite_id": "bounded",
  "run_dir": "/var/run/nexigen/bounded",
  "artifacts_path": "/var/log/nexigen/bounded",
  "resource_groups": [
    {
      "name": "bounded",
      "cpus": [1, 2],
      "cpu_quota_us": 50000,
      "cpu_period_us": 100000,
      "memory_max_mb": 512
    }
  ],
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "resource_group": "bounded",
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

`cpu_quota_us: 50000` при `cpu_period_us: 100000` означает, что ребёнок получает
не более 50 мс CPU за 100 мс период — потолок 0.5 CPU поверх аффинной привязки.

---

## Ключевые пункты

- `ThreadSpec` — единственный тип запроса; пустой spec не делает **никакого
  сисколла**.
- `SchedulingPolicy`: `other`/`fifo`/`rr` → `SCHED_OTHER`/`SCHED_FIFO`/`SCHED_RR`.
- Приоритет: `0` для `other`, `1..99` для `fifo`/`rr`; неверные пары падают на
  `validate`.
- Порядок применения: имя → аффинность → планировщик; `required` откатывает в
  обратном порядке.
- **Потоки EM** получают полный `ThreadSpec` (policy + priority + affinity);
  **дети** получают affinity + cgroup + RT capability и управляют своим
  планировщиком сами.
- `allow_rt_priority` сохраняет `CAP_SYS_NICE`; ненулевой `uid` снимает её.

---

## Карта кода

| Забота | Файл |
|---|---|
| `CpuSet`, `ThreadSpec`, `SchedulingPolicy`, `ThreadApplyMode` | `include/nexigen/runtime/thread_management.hpp` |
| Применение + откат (`apply_thread_spec_self`) | `include/nexigen/runtime/thread_management.hpp` |
| Worker-поток, применяющий spec | `include/nexigen/runtime/worker_thread.hpp` |
| Аффинность ребёнка (`apply_child_environment`) | `src/exec/control/execution_manager.cpp` |
| Capabilities/credentials/cgroup ребёнка | `src/exec/control/execution_manager.cpp` (`apply_child_capabilities`, `apply_child_credentials`, `apply_child_cgroup`) |
| Поля потоков манифеста | `include/nexigen/exec/suite/suite_manifest.hpp` |
