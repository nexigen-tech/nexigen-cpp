# Методическое пособие: Готовые решения и лучшие практики Zero-Jitter управления памятью и планирования в C++17 / C++20 / C++23 (Версия 4.0)

Данное руководство систематизирует проверенные инженерные решения, средства стандартов **C++17 / C++20 / C++23** и системные механизмы **Linux** для создания детерминированных приложений реального времени (Zero-Jitter) с интеграцией планировщика **`SCHED_DEADLINE`**.

---

## 1. Сводная таблица готовых инструментов и практик

| Задача | Стандарт C++17 / C++20 / C++23 | Проверенные библиотеки и системные практики Linux |
| :--- | :--- | :--- |
| **Планировщик Hard Real-Time** | Обертка над `syscall(SYS_sched_setattr)` | Политика `SCHED_DEADLINE` + изоляция доменов через `cgroups v2` (`cpuset.cpus.partition = isolated`) |
| **Детерминированный цикл** | `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)` | Отказ от относительного сна (`nanosleep`) во избежание дрейфа фазы (phase drift) |
| **Защита от False Sharing** | `alignas(std::hardware_destructive_interference_size)` (C++17) | Явный `alignas(64)`, `Google Abseil` (`ABSL_CACHELINE_ALIGNED`), `Meta Folly` |
| **Data-Oriented Design (SoA)** | `std::flat_map`, `std::flat_set`, `std::mdspan` (C++23), `std::span` (C++20) | `EnTT` (ECS), `absl::flat_hash_map`, `ankerl::unordered_dense` |
| **Детерминированные аллокаторы** | `std::pmr::monotonic_buffer_resource`, `std::pmr::null_memory_resource` (C++17) | Алгоритм `TLSF` (O(1) alloc/free), `Boost.Container` |
| **Hugepages (2 МБ / 1 ГБ)** | Интеграция через наследника `std::pmr::memory_resource` | `mmap(..., MAP_HUGETLB \| MAP_HUGE_2MB)`, `libhugetlbfs`, `DPDK` (`rte_malloc`) |
| **Блокировка и прогрев (Pre-faulting)** | Вызов в RAII-конструкторе ресурса + прогрев стека потока | `mlockall(MCL_CURRENT \| MCL_FUTURE)`, флаги `MAP_LOCKED \| MAP_POPULATE` |
| **Обработка ошибок без аллокаций** | `std::expected<T, E>` (C++23) | Отказ от исключений (`-fno-exceptions`), исключающий вызов `__cxa_allocate_exception` |
| **Самоконтроль в RT-секции** | RAII-обертка над `getrusage(RUSAGE_THREAD, ...)` | Проверка нулевого прироста `ru_minflt`, `ru_majflt` и `ru_nivcsw` |

---

## 2. Защита от False Sharing (C++17)

В стандарте **C++17** (заголовок `<new>`) введена константа `std::hardware_destructive_interference_size`, определяющая минимальное смещение между двумя объектами, при котором они гарантированно попадают в разные кэш-линии процессора (обычно 64 байта для x86_64 и ARM64).

```cpp
#include <atomic>
#include <cstddef>
#include <new>

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winterference-size"
#endif

constexpr size_t kCacheLineSize = std::hardware_destructive_interference_size;

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

struct alignas(kCacheLineSize) SharedCounters {
    alignas(kCacheLineSize) std::atomic<uint64_t> rx_packets{0};
    alignas(kCacheLineSize) std::atomic<uint64_t> tx_packets{0};
};
```

---

## 3. Data-Oriented Design и локальность кэша (C++20 / C++23)

Узловые контейнеры (`std::map`, `std::list`, `std::unordered_map`) выделяют каждый элемент в произвольном месте кучи, вызывая промахи кэша L1/L2 (60–100 нс на обращение в ОЗУ) и фрагментацию TLB.

* **`std::flat_map` и `std::flat_set` (C++23, `<flat_map>`, `<flat_set>`):** адаптеры контейнеров, хранящие ключи и значения в двух параллельных непрерывных векторах (подход *Structure of Arrays — SoA*). Обеспечивают поиск за $O(\log N)$ по плотной кэш-дружественной памяти без аллокаций на каждый узел.
* **`std::span` (C++20, `<span>`) и `std::mdspan` (C++23, `<mdspan>`):** невледеющие представления непрерывных областей памяти с нулевым копированием.
* **Сторонние решения:** `EnTT` (ECS-архитектура с автоматической упаковкой компонентов в плотные массивы), `absl::flat_hash_map` и `ankerl::unordered_dense` (хэш-таблицы с открытой адресацией в едином массиве).

---

## 4. Hugepages, `mlockall`, Pre-faulting и полиморфные аллокаторы (`std::pmr`)

### 4.1. Настройка Hugepages в Linux
Перед запуском приложения необходимо зарезервировать страницы по 2 МБ в ядре Linux:
```bash
echo 4 | sudo tee /proc/sys/vm/nr_hugepages
grep -i huge /proc/meminfo
```

### 4.2. Связка `mmap` + `std::pmr`
1. **Единый вызов `mmap`:** комбинация флагов `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED | MAP_POPULATE` за один системный вызов выделяет огромные страницы, блокирует их в физической памяти и заставляет ядро немедленно заполнить таблицы страниц (*pre-faulting*).
2. **Защита от скрытых аллокаций:** передача `std::pmr::null_memory_resource()` в качестве upstream-ресурса для `std::pmr::monotonic_buffer_resource` гарантирует, что при исчерпании буфера приложение не обратится к системному `new`/`malloc`.

---

## 5. Прогрев стека потока и верификация через `getrusage`

1. **Прогрев стека (`prefault_stack_fixed`):** виртуальная память стека потока выделяется ядром лениво. Чтобы избежать *minor page faults* при вложенных вызовах функций в RT-цикле, перед входом в критическую секцию выполняется запись в каждую 4-килобайтную страницу стека через `volatile` указатель/массив с атрибутом `__attribute__((noinline))`.
2. **Контроль через `getrusage(RUSAGE_THREAD)`:** RAII-класс `PageFaultGuard` фиксирует счетчики `ru_minflt`, `ru_majflt` и `ru_nivcsw` до начала цикла и после его завершения. Эталонное значение всех трех дельт в RT-секции — строго **`0`**.

---

## 6. Интеграция с планировщиком `SCHED_DEADLINE` и `cgroups v2`

При объединении модуля памяти C++23 с планировщиком **`SCHED_DEADLINE`** необходимо соблюдать строгие системные правила:

1. **Изоляция через `cgroups v2` вместо `sched_setaffinity()`:** ядро Linux запрещает вызывать `sched_setaffinity()` для потоков `SCHED_DEADLINE` (возвращает `EINVAL`). Поток переносится в изолированный раздел `cpuset.cpus.partition = isolated` через запись своего TID в `/sys/fs/cgroup/<group>/cgroup.threads` **до** вызова `SYS_sched_setattr`.
2. **Строгий порядок инициализации:**
   * Выделение и прогрев памяти (`HugePagePmrArena` + `reserve()`) в главном потоке.
   * Перенос рабочего потока в изолированный `cpuset` и прогрев его стека (`prefault_stack_fixed()`) в обычном режиме `SCHED_NORMAL`.
   * Перевод потока в `SCHED_DEADLINE` через `syscall(SYS_sched_setattr, ...)` с параметрами `sched_runtime <= sched_deadline <= sched_period`.
   * Запуск периодического цикла с использованием `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, nullptr)`. Вызов `clock_nanosleep` сигнализирует ядру о завершении текущей работы (*job completion*) и пополняет бюджет `runtime` к следующему периоду без накопления дрейфа фазы.
   * Возврат потока в `SCHED_OTHER` перед выполнением операций ввода-вывода (`std::cout`, запись логов).

---

## 7. Полный эталонный модуль на C++23 (`rt_deadline_cpp23.cpp`)

Ниже приведен полный код, объединяющий выделение Hugepages, `std::flat_map`, прогрев стека, `PageFaultGuard`, привязку к `cgroups v2` и цикл реального времени под управлением `SCHED_DEADLINE`.

```cpp
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <expected>          // C++23
#include <fcntl.h>
#include <flat_map>          // C++23
#include <linux/sched.h>
#include <linux/sched/types.h>
#include <memory_resource>
#include <new>
#include <optional>
#include <span>              // C++20
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#include <vector>

// Коды ошибок для работы без исключений (-fno-exceptions)
enum class RtError {
    MlockFailed,
    MmapHugepageFailed,
    CgroupOpenFailed,
    CgroupWriteFailed,
    SchedSetattrFailed,
    GetrusageFailed
};

// 1. Защита от False Sharing (C++17)
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Winterference-size"
#endif
constexpr size_t kCacheLineSize = std::hardware_destructive_interference_size;
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

struct alignas(kCacheLineSize) SharedCounters {
    alignas(kCacheLineSize) std::atomic<uint64_t> processed_ticks{0};
    alignas(kCacheLineSize) std::atomic<uint64_t> deadline_misses{0};
};

// 2. Обертка над системным вызовом sched_setattr (отсутствует в glibc)
inline int sys_sched_setattr(pid_t pid, const struct sched_attr* attr, unsigned int flags) noexcept {
    return static_cast<int>(syscall(SYS_sched_setattr, pid, attr, flags));
}

// 3. Помещение текущего потока в изолированный cgroup v2 cpuset без аллокаций
[[nodiscard]] std::expected<void, RtError> move_thread_to_cgroup(const char* cgroup_threads_path) noexcept {
    const pid_t tid = static_cast<pid_t>(syscall(SYS_gettid));
    const int fd = open(cgroup_threads_path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::unexpected(RtError::CgroupOpenFailed);
    }
    char buf[32];
    const int len = std::snprintf(buf, sizeof(buf), "%d\n", tid);
    const ssize_t written = write(fd, buf, static_cast<size_t>(len));
    close(fd);
    if (written != len) {
        return std::unexpected(RtError::CgroupWriteFailed);
    }
    return {};
}

// 4. Прогрев стека потока (без VLA)
template <size_t StackBytes = 512 * 1024>
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void prefault_stack_fixed() noexcept {
    constexpr size_t kPageSize = 4096;
    volatile uint8_t dummy_stack[StackBytes];
    for (size_t i = 0; i < StackBytes; i += kPageSize) {
        dummy_stack[i] = 0;
    }
}

// 5. Контроль page faults и вытеснений через getrusage
struct FaultStats {
    long minor_faults{0};
    long major_faults{0};
    long involuntary_ctx_switches{0};
};

class PageFaultGuard {
public:
    explicit PageFaultGuard(int who = RUSAGE_THREAD) noexcept : who_(who) {
        getrusage(who_, &start_);
    }

    [[nodiscard]] std::expected<FaultStats, RtError> elapsed() const noexcept {
        rusage now{};
        if (getrusage(who_, &now) != 0) {
            return std::unexpected(RtError::GetrusageFailed);
        }
        return FaultStats{
            now.ru_minflt - start_.ru_minflt,
            now.ru_majflt - start_.ru_majflt,
            now.ru_nivcsw - start_.ru_nivcsw
        };
    }

private:
    int who_;
    rusage start_{};
};

// 6. RAII-арена на Hugepages (2 МБ) + mlockall + Pre-faulting
class HugePagePmrArena {
public:
    static [[nodiscard]] std::expected<HugePagePmrArena, RtError> create(size_t size_bytes) noexcept {
        if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
            return std::unexpected(RtError::MlockFailed);
        }
        const size_t aligned_size = ((size_bytes + kHugePageSize - 1) / kHugePageSize) * kHugePageSize;
        void* ptr = mmap(nullptr, aligned_size,
                         PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED | MAP_POPULATE,
                         -1, 0);
        if (ptr == MAP_FAILED) {
            munlockall();
            return std::unexpected(RtError::MmapHugepageFailed);
        }
        std::memset(ptr, 0, aligned_size);
        return HugePagePmrArena(ptr, aligned_size);
    }

    ~HugePagePmrArena() {
        arena_.reset();
        if (buffer_ && buffer_ != MAP_FAILED) {
            munmap(buffer_, size_);
            munlockall();
        }
    }

    HugePagePmrArena(HugePagePmrArena&& other) noexcept
        : size_(other.size_), buffer_(other.buffer_) {
        other.buffer_ = MAP_FAILED;
        other.size_ = 0;
        if (buffer_ != MAP_FAILED) {
            arena_.emplace(buffer_, size_, std::pmr::null_memory_resource());
        }
    }

    HugePagePmrArena(const HugePagePmrArena&) = delete;
    HugePagePmrArena& operator=(const HugePagePmrArena&) = delete;

    [[nodiscard]] std::pmr::memory_resource* resource() noexcept {
        return &(*arena_);
    }

private:
    HugePagePmrArena(void* buffer, size_t size) noexcept
        : size_(size), buffer_(buffer) {
        arena_.emplace(buffer_, size_, std::pmr::null_memory_resource());
    }

    static constexpr size_t kHugePageSize = 2 * 1024 * 1024;
    size_t size_{0};
    void* buffer_{MAP_FAILED};
    std::optional<std::pmr::monotonic_buffer_resource> arena_;
};

// 7. Вспомогательная арифметика struct timespec
inline void timespec_add_ns(timespec& ts, uint64_t ns) noexcept {
    ts.tv_nsec += static_cast<long>(ns);
    while (ts.tv_nsec >= 1'000'000'000L) {
        ts.tv_nsec -= 1'000'000'000L;
        ts.tv_sec += 1;
    }
}

inline int64_t timespec_diff_ns(const timespec& end, const timespec& start) noexcept {
    return (static_cast<int64_t>(end.tv_sec) - static_cast<int64_t>(start.tv_sec)) * 1'000'000'000LL +
           (static_cast<int64_t>(end.tv_nsec) - static_cast<int64_t>(start.tv_nsec));
}

int main() {
    // ЭТАП 1: Выделение и прогрев Hugepages в главном потоке ДО входа в RT
    auto arena_res = HugePagePmrArena::create(4 * 1024 * 1024); // 4 МБ (2 Hugepages)
    if (!arena_res) {
        std::fprintf(stderr, "Ошибка инициализации HugePagePmrArena (код %d)\n",
                     static_cast<int>(arena_res.error()));
        return 1;
    }
    auto* mr = arena_res->resource();

    // Data-Oriented Design: C++23 std::flat_map поверх std::pmr::vector в Hugepages
    using PmrKeyVec = std::pmr::vector<uint32_t>;
    using PmrValVec = std::pmr::vector<double>;
    std::flat_map<uint32_t, double, std::less<uint32_t>, PmrKeyVec, PmrValVec>
        sensor_table(PmrKeyVec(mr), PmrValVec(mr));

    PmrKeyVec keys(mr);
    PmrValVec vals(mr);
    keys.reserve(1024);
    vals.reserve(1024);
    sensor_table.replace(std::move(keys), std::move(vals));

    SharedCounters counters;

    // ЭТАП 2: Запуск изолированного потока реального времени
    std::jthread rt_worker([&sensor_table, &counters]() {
        // 2.1. Переносим поток в изолированный домен cgroups v2 (например, CPU 3)
        if (auto res = move_thread_to_cgroup("/sys/fs/cgroup/rt_isolated/cgroup.threads"); !res) {
            std::fprintf(stderr, "Ошибка привязки к cgroup (код %d)\n", static_cast<int>(res.error()));
            return;
        }

        // 2.2. Прогреваем стек потока ДО перевода в SCHED_DEADLINE
        prefault_stack_fixed<512 * 1024>();

        // 2.3. Переводим поток в режим SCHED_DEADLINE:
        // Период = 1 мс (1000 Гц), Дедлайн = 500 мкс, Бюджет (runtime) = 200 мкс
        constexpr uint64_t kPeriodNs   = 1'000'000ULL;
        constexpr uint64_t kDeadlineNs =   500'000ULL;
        constexpr uint64_t kRuntimeNs  =   200'000ULL;

        sched_attr attr{};
        attr.size           = sizeof(sched_attr);
        attr.sched_policy   = SCHED_DEADLINE;
        attr.sched_flags    = SCHED_FLAG_RESET_ON_FORK;
        attr.sched_runtime  = kRuntimeNs;
        attr.sched_deadline = kDeadlineNs;
        attr.sched_period   = kPeriodNs;

        if (sys_sched_setattr(0, &attr, 0) != 0) {
            std::fprintf(stderr, "Ошибка sched_setattr: %s\n", std::strerror(errno));
            return;
        }

        // 2.4. Включаем мониторинг page faults и запускаем цикл по абсолютным часам
        PageFaultGuard fault_guard(RUSAGE_THREAD);

        timespec next_wakeup{};
        clock_gettime(CLOCK_MONOTONIC, &next_wakeup);

        int64_t max_jitter_ns = 0;
        constexpr size_t kIterations = 5000; // 5 секунд при частоте 1 кГц

        for (size_t iter = 0; iter < kIterations; ++iter) {
            timespec_add_ns(next_wakeup, kPeriodNs);

            // Сон до абсолютной метки времени (пополняет runtime на следующий период)
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, nullptr);

            timespec actual_wakeup{};
            clock_gettime(CLOCK_MONOTONIC, &actual_wakeup);
            const int64_t jitter_ns = timespec_diff_ns(actual_wakeup, next_wakeup);
            if (jitter_ns > max_jitter_ns) {
                max_jitter_ns = jitter_ns;
            }
            if (jitter_ns > static_cast<int64_t>(kDeadlineNs - kRuntimeNs)) {
                counters.deadline_misses.fetch_add(1, std::memory_order_relaxed);
            }

            // --- HOT PATH (полезная работа строго < 200 мкс, 0 page faults) ---
            const uint32_t sensor_id = static_cast<uint32_t>(iter % 1024);
            sensor_table.insert_or_assign(sensor_id, static_cast<double>(iter) * 0.01);
            counters.processed_ticks.fetch_add(1, std::memory_order_relaxed);
        }

        // 2.5. Возвращаем поток в SCHED_OTHER перед вызовом I/O (std::printf)
        sched_attr normal_attr{};
        normal_attr.size = sizeof(sched_attr);
        normal_attr.sched_policy = SCHED_OTHER;
        sys_sched_setattr(0, &normal_attr, 0);

        const auto stats = fault_guard.elapsed();
        std::span<const uint32_t> active_keys = sensor_table.keys();

        if (stats) {
            std::printf("Завершено итераций: %zu (активных ключей: %zu)\n",
                        kIterations, active_keys.size());
            std::printf("Максимальный джиттер пробуждения: %ld нс\n", max_jitter_ns);
            std::printf("Minor page faults: %ld | Major page faults: %ld | Вытеснений: %ld\n",
                        stats->minor_faults, stats->major_faults, stats->involuntary_ctx_switches);
        }
    });

    return 0;
}
```

---

## 8. Подготовка окружения и сборка (`CMakeLists.txt`)

### 8.1. Настройка изоляции `cgroups v2` и Hugepages
```bash
# 1. Резервирование 4 Hugepages по 2 МБ
echo 4 | sudo tee /proc/sys/vm/nr_hugepages

# 2. Создание изолированного домена cgroups v2 на физическом ядре 3
sudo mkdir -p /sys/fs/cgroup/rt_isolated
echo "+cpuset" | sudo tee /sys/fs/cgroup/cgroup.subtree_control
echo "3" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.cpus
echo "0" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.mems
echo "isolated" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.cpus.partition
```

### 8.2. Шаблон `CMakeLists.txt` (GCC 14+ / Clang 18+)
```cmake
cmake_minimum_required(VERSION 3.25)
project(rt_deadline_cpp23 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

add_executable(rt_deadline_cpp23 rt_deadline_cpp23.cpp)

target_compile_options(rt_deadline_cpp23 PRIVATE
    -O3
    -march=native
    -fno-exceptions
    -fno-rtti
    -Wall -Wextra -Wpedantic
)

target_link_options(rt_deadline_cpp23 PRIVATE
    -Wl,-z,now
    -Wl,-z,relro
)

target_link_libraries(rt_deadline_cpp23 PRIVATE pthread)

add_custom_target(verify_rt_binary
    COMMAND readelf -d $<TARGET_FILE:rt_deadline_cpp23> | grep BIND_NOW
    DEPENDS rt_deadline_cpp23
    COMMENT "Проверка отключения ленивой линковки символов (BIND_NOW)"
)
```

---

## 9. Проверенные источники и документация

1. **ISO/IEC 14882:2023 (C++23 Standard):** разделы `<flat_map>`, `<expected>`, `<memory_resource>` (`std::pmr`), `<new>` (`std::hardware_destructive_interference_size`).
2. **Linux Kernel Documentation — Deadline Task Scheduling:** [kernel.org/doc/html/latest/scheduler/sched-deadline.html](https://www.kernel.org/doc/html/latest/scheduler/sched-deadline.html)
3. **Linux Kernel Documentation — Control Group v2 (`cpuset` partitions):** [kernel.org/doc/html/latest/admin-guide/cgroup-v2.html](https://www.kernel.org/doc/html/latest/admin-guide/cgroup-v2.html)
4. **Linux Kernel Documentation — HugeTLB Pages:** [kernel.org/doc/html/latest/admin-guide/mm/hugetlbpage.html](https://www.kernel.org/doc/html/latest/admin-guide/mm/hugetlbpage.html)
5. **Linux Man-Pages (`man7.org`):** спецификации системных вызовов `sched_setattr(2)`, `clock_nanosleep(2)`, `mmap(2)`, `mlockall(2)`, `getrusage(2)`.
6. **Abseil & Meta Folly Performance Guides:** рекомендации по выравниванию кэш-линий, плоским контейнерам и проектированию систем без блокировок.
