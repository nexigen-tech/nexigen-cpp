# Полное руководство по Zero-Jitter и Real-Time программированию в Linux (Ядро, C++20/23 и Rust)

## Введение и архитектура
Настоящее сводное методическое пособие объединяет все уровни проектирования систем жесткого реального времени (Hard Real-Time) и приложений с минимальным джиттером (Zero-Jitter) в ОС Linux:
1. **Уровень железа и ядра Linux:** планировщики EEVDF и `SCHED_DEADLINE`, патч `PREEMPT_RT`, параметры загрузки GRUB (`isolcpus`, `nohz_full`, `rcu_nocbs`), изоляция доменов через `cgroups v2` (`cpuset`).
2. **Прикладной уровень на C++20/23:** управление Hugepages (`mmap` с `MAP_HUGETLB | MAP_LOCKED | MAP_POPULATE`), блокировка страниц (`mlockall`), прогрев стека, полиморфные арены (`std::pmr`), Data-Oriented Design (`std::flat_map`), защита от False Sharing и детерминированный цикл с `clock_nanosleep`.
3. **Прикладной уровень на Rust:** статический контроль отсутствия гонок данных (`Send`/`Sync`), zero-allocation контейнеры (`heapless`), *wait-free* SPSC-очереди (`rtrb`), выравнивание кэш-линий (`CachePadded`) и интеграция с `SCHED_DEADLINE` через крейт `libc`.

---

## Часть 1. Планирование потоков в ядре Linux и `SCHED_DEADLINE`

### 1.1. Иерархия классов планирования
Ядро Linux опрашивает классы планирования в строгом порядке убывания приоритета:
1. **Stop-task (`stop_sched_class`)** — системные задачи ядра (горячее отключение CPU, миграция).
2. **Deadline (`dl_sched_class`, политика `SCHED_DEADLINE`)** — наивысший пользовательский приоритет. Использует алгоритм EDF (Earliest Deadline First) и CBS (Constant Bandwidth Server).
3. **Real-Time (`rt_sched_class`, политики `SCHED_FIFO`, `SCHED_RR`)** — статические приоритеты 1–99.
4. **Fair (`fair_sched_class`, политика `SCHED_NORMAL`)** — начиная с Linux 6.6 используется планировщик **EEVDF** (Earliest Eligible Virtual Deadline First).
5. **Idle-task (`idle_sched_class`)** — энергосберегающий простой.

### 1.2. Контракт `SCHED_DEADLINE` и контроль допуска (Admission Control)
Поток задает три параметра в наносекундах через `sched_setattr()`:
* **`runtime`** — бюджет процессорного времени за один период.
* **`deadline`** — относительный крайний срок завершения работы (`runtime <= deadline <= period`).
* **`period`** — интервал повторения задачи.

Формула контроля допуска для $M$ ядер с системным лимитом $U_{limit}$ (по умолчанию $0.95$, задается в `/proc/sys/kernel/sched_rt_runtime_us`):
$$\sum_{i=1}^{N} \frac{\text{runtime}_i}{\text{period}_i} \le M \times U_{\text{limit}}$$

### 1.3. Изоляция ядер: GRUB и `cgroups v2`
Прямой вызов `sched_setaffinity()` для `SCHED_DEADLINE` запрещен (`EINVAL`). Изоляция выполняется через параметры ядра и `cgroups v2`.

**Параметры `/etc/default/grub`:**
```text
GRUB_CMDLINE_LINUX="isolcpus=domain,managed_irq,2-3 nohz_full=2-3 rcu_nocbs=2-3 irqaffinity=0-1 processor.max_cstate=1 intel_idle.max_cstate=0 nosoftlockup"
```

**Настройка изолированного домена `cgroups v2` (например, CPU 3):**
```bash
sudo mkdir -p /sys/fs/cgroup/rt_isolated
echo "+cpuset" | sudo tee /sys/fs/cgroup/cgroup.subtree_control
echo "3" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.cpus
echo "0" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.mems
echo "isolated" | sudo tee /sys/fs/cgroup/rt_isolated/cpuset.cpus.partition
```

### 1.4. Ожидаемые задержки (Latency)
| Конфигурация системы | Средняя задержка | Максимальный выброс (Worst-case) |
| :--- | :--- | :--- |
| Ванильное ядро + `cpuset` | 20 – 50 мкс | 200 – 1000+ мкс |
| Ядро `PREEMPT_RT` + `cpuset` | 5 – 15 мкс | 30 – 80 мкс |
| `PREEMPT_RT` + `isolcpus`, `nohz_full`, IRQ pinning | 3 – 10 мкс | **15 – 30 мкс** |

---

## Часть 2. Zero-Jitter проектирование на C++20/23

### 2.1. Сводная карта инструментов C++17/20/23
| Задача | Стандарт C++ | Системные механизмы и библиотеки |
| :--- | :--- | :--- |
| Защита от False Sharing | `std::hardware_destructive_interference_size` | `alignas(64)`, Google Abseil, Meta Folly |
| Data-Oriented Design (SoA) | `std::flat_map` (C++23), `std::span` (C++20) | `EnTT`, `absl::flat_hash_map` |
| Детерминированные аллокаторы | `std::pmr::monotonic_buffer_resource` | `TLSF` ($O(1)$ alloc/free), `libhugetlbfs` |
| Блокировка и прогрев памяти | RAII-обертка над системным API | `mlockall`, `mmap(MAP_HUGETLB \| MAP_LOCKED \| MAP_POPULATE)` |
| Обработка ошибок без аллокаций | `std::expected` (C++23) + `-fno-exceptions` | Коды ошибок POSIX (`errno`) |

### 2.2. Эталонный модуль на C++23 (`rt_deadline_cpp23.cpp`)
```cpp
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <expected>
#include <flat_map>
#include <fstream>
#include <iostream>
#include <linux/sched.h>
#include <linux/sched/types.h>
#include <memory_resource>
#include <new>
#include <optional>
#include <string>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#include <vector>

int sched_setattr(pid_t pid, const struct sched_attr* attr, unsigned int flags) noexcept {
    return static_cast<int>(syscall(SYS_sched_setattr, pid, attr, flags));
}

std::expected<void, int> move_current_thread_to_cgroup(const std::string& cgroup_path) noexcept {
    const pid_t tid = static_cast<pid_t>(syscall(SYS_gettid));
    std::ofstream threads_file(cgroup_path + "/cgroup.threads");
    if (!threads_file.is_open()) return std::unexpected(EACCES);
    threads_file << tid << '\n';
    if (!threads_file.good()) return std::unexpected(EIO);
    return {};
}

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
    [[nodiscard]] FaultStats elapsed() const noexcept {
        rusage now{};
        getrusage(who_, &now);
        return {
            now.ru_minflt - start_.ru_minflt,
            now.ru_majflt - start_.ru_majflt,
            now.ru_nivcsw - start_.ru_nivcsw
        };
    }
private:
    int who_;
    rusage start_{};
};

class HugePagePmrArena {
public:
    static std::expected<HugePagePmrArena, int> create(size_t size_bytes) noexcept {
        constexpr size_t kHugePageSize = 2 * 1024 * 1024;
        const size_t aligned = ((size_bytes + kHugePageSize - 1) / kHugePageSize) * kHugePageSize;

        if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
            return std::unexpected(errno);
        }
        void* buf = mmap(nullptr, aligned, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED | MAP_POPULATE,
                         -1, 0);
        if (buf == MAP_FAILED) {
            return std::unexpected(errno);
        }
        std::memset(buf, 0, aligned);
        return HugePagePmrArena(buf, aligned);
    }

    ~HugePagePmrArena() {
        arena_.reset();
        if (buffer_ && buffer_ != MAP_FAILED) munmap(buffer_, size_);
        munlockall();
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

    [[nodiscard]] std::pmr::memory_resource* resource() noexcept { return &(*arena_); }

private:
    HugePagePmrArena(void* buf, size_t size) noexcept : size_(size), buffer_(buf) {
        arena_.emplace(buffer_, size_, std::pmr::null_memory_resource());
    }
    size_t size_{0};
    void* buffer_{MAP_FAILED};
    std::optional<std::pmr::monotonic_buffer_resource> arena_;
};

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
    auto arena_res = HugePagePmrArena::create(4 * 1024 * 1024);
    if (!arena_res) {
        std::cerr << "Ошибка инициализации Hugepages, errno: " << arena_res.error() << '\n';
        return 1;
    }
    auto* mr = arena_res->resource();

    using PmrKeyVec = std::pmr::vector<uint32_t>;
    using PmrValVec = std::pmr::vector<double>;
    std::flat_map<uint32_t, double, std::less<uint32_t>, PmrKeyVec, PmrValVec>
        sensor_table(PmrKeyVec(mr), PmrValVec(mr));

    PmrKeyVec keys(mr);
    PmrValVec vals(mr);
    keys.reserve(1024);
    vals.reserve(1024);
    sensor_table.replace(std::move(keys), std::move(vals));

    std::jthread rt_worker([&sensor_table]() {
        if (!move_current_thread_to_cgroup("/sys/fs/cgroup/rt_isolated")) {
            std::cerr << "Не удалось переместить поток в cgroup\n";
            return;
        }
        prefault_stack_fixed<512 * 1024>();

        sched_attr attr{};
        attr.size           = sizeof(sched_attr);
        attr.sched_policy   = SCHED_DEADLINE;
        attr.sched_flags    = SCHED_FLAG_RESET_ON_FORK;
        attr.sched_runtime  =   200'000ULL; // 200 мкс
        attr.sched_deadline =   500'000ULL; // 500 мкс
        attr.sched_period   = 1'000'000ULL; // 1 мс

        if (sched_setattr(0, &attr, 0) != 0) {
            std::cerr << "sched_setattr failed: " << errno << '\n';
            return;
        }

        PageFaultGuard fault_guard(RUSAGE_THREAD);
        timespec next_wakeup{};
        clock_gettime(CLOCK_MONOTONIC, &next_wakeup);

        int64_t max_jitter_ns = 0;
        for (size_t iter = 0; iter < 5000; ++iter) {
            timespec_add_ns(next_wakeup, 1'000'000ULL);
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, nullptr);

            timespec actual{};
            clock_gettime(CLOCK_MONOTONIC, &actual);
            const int64_t jitter = timespec_diff_ns(actual, next_wakeup);
            if (jitter > max_jitter_ns) max_jitter_ns = jitter;

            sensor_table.insert_or_assign(static_cast<uint32_t>(iter % 1024), iter * 0.01);
        }

        sched_attr normal_attr{};
        normal_attr.size = sizeof(sched_attr);
        normal_attr.sched_policy = SCHED_OTHER;
        sched_setattr(0, &normal_attr, 0);

        const FaultStats stats = fault_guard.elapsed();
        std::cout << "[C++23] Max jitter: " << max_jitter_ns << " ns | "
                  << "minflt: " << stats.minor_faults << " | majflt: " << stats.major_faults << '\n';
    });

    return 0;
}
```

### 2.3. Сборка C++23 (`CMakeLists.txt`)
```cmake
cmake_minimum_required(VERSION 3.25)
project(rt_deadline_cpp23 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

add_executable(rt_deadline_cpp23 rt_deadline_cpp23.cpp)
target_compile_options(rt_deadline_cpp23 PRIVATE
    -O3 -march=native -fno-exceptions -fno-rtti -Wall -Wextra
)
target_link_options(rt_deadline_cpp23 PRIVATE
    -Wl,-z,now -Wl,-z,relro
)
target_link_libraries(rt_deadline_cpp23 PRIVATE pthread)
```

---

## Часть 3. Zero-Jitter проектирование на Rust

### 3.1. Сравнение Rust (Stable) и C++23 в задачах реального времени
| Критерий | C++20 / C++23 | Rust (Stable) |
| :--- | :--- | :--- |
| Защита от гонок данных между потоками | Дисциплина разработчика, TSan | **Гарантия компилятора** (`Send` / `Sync`) |
| Кастомные аллокаторы (Hugepages) | **Стандарт `std::pmr`** | Статические контейнеры `heapless` или `unsafe` |
| Lock-Free SPSC очереди | `boost::lockfree`, `rigtorp/SPSCQueue` | **`rtrb`**, `ringbuf` (*wait-free*) |
| Защита от False Sharing | `alignas(64)` | `crossbeam_utils::CachePadded<T>` |
| Обработка ошибок без аллокаций | `std::expected` + `-fno-exceptions` | `Result<T, E>` + `panic = "abort"` |

### 3.2. Эталонный модуль на Rust (`src/main.rs`)
**Конфигурация `Cargo.toml`:**
```toml
[package]
name = "rt_deadline_rust"
version = "0.1.0"
edition = "2021"

[dependencies]
libc = "0.2"
heapless = "0.8"
rtrb = "0.3"
crossbeam-utils = "0.8"

[profile.release]
opt-level = 3
lto = "fat"
codegen-units = 1
panic = "abort"
strip = "symbols"
```

**Код (`src/main.rs`):**
```rust
use crossbeam_utils::CachePadded;
use heapless::LinearMap;
use rtrb::RingBuffer;
use std::fs::OpenOptions;
use std::hint::black_box;
use std::io::{self, Write};
use std::ptr;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::thread;

#[repr(C)]
#[derive(Default)]
struct SchedAttr {
    size: u32,
    sched_policy: u32,
    sched_flags: u64,
    sched_nice: i32,
    sched_priority: u32,
    sched_runtime: u64,
    sched_deadline: u64,
    sched_period: u64,
    sched_util_min: u32,
    sched_util_max: u32,
}

const SCHED_OTHER: u32 = 0;
const SCHED_DEADLINE: u32 = 6;
const SCHED_FLAG_RESET_ON_FORK: u64 = 0x01;

unsafe fn sched_setattr(pid: libc::pid_t, attr: &SchedAttr, flags: u32) -> io::Result<()> {
    let res = libc::syscall(libc::SYS_sched_setattr, pid, attr as *const SchedAttr, flags);
    if res == 0 { Ok(()) } else { Err(io::Error::last_os_error()) }
}

fn move_current_thread_to_cgroup(cgroup_path: &str) -> io::Result<()> {
    let tid = unsafe { libc::syscall(libc::SYS_gettid) } as libc::pid_t;
    let mut file = OpenOptions::new().write(true).open(format!("{}/cgroup.threads", cgroup_path))?;
    writeln!(file, "{}", tid)?;
    Ok(())
}

#[inline(never)]
fn prefault_stack<const STACK_BYTES: usize>() {
    const PAGE_SIZE: usize = 4096;
    let mut dummy_stack = [0u8; STACK_BYTES];
    let mut i = 0;
    while i < STACK_BYTES {
        unsafe { ptr::write_volatile(dummy_stack.as_mut_ptr().add(i), 0); }
        i += PAGE_SIZE;
    }
    black_box(&dummy_stack);
}

#[derive(Debug, Clone, Copy)]
struct FaultStats {
    minor_faults: i64,
    major_faults: i64,
    involuntary_ctx_switches: i64,
}

struct PageFaultGuard {
    who: libc::c_int,
    start: libc::rusage,
}

impl PageFaultGuard {
    fn new(who: libc::c_int) -> io::Result<Self> {
        Ok(Self { who, start: Self::capture(who)? })
    }
    fn elapsed(&self) -> io::Result<FaultStats> {
        let now = Self::capture(self.who)?;
        Ok(FaultStats {
            minor_faults: now.ru_minflt - self.start.ru_minflt,
            major_faults: now.ru_majflt - self.start.ru_majflt,
            involuntary_ctx_switches: now.ru_nivcsw - self.start.ru_nivcsw,
        })
    }
    fn capture(who: libc::c_int) -> io::Result<libc::rusage> {
        let mut ru: libc::rusage = unsafe { std::mem::zeroed() };
        if unsafe { libc::getrusage(who, &mut ru) } == 0 { Ok(ru) } else { Err(io::Error::last_os_error()) }
    }
}

struct HugePageRegion {
    ptr: *mut libc::c_void,
    size: usize,
}

impl HugePageRegion {
    const HUGE_PAGE_SIZE: usize = 2 * 1024 * 1024;
    fn new(requested_bytes: usize) -> io::Result<Self> {
        let size = ((requested_bytes + Self::HUGE_PAGE_SIZE - 1) / Self::HUGE_PAGE_SIZE) * Self::HUGE_PAGE_SIZE;
        unsafe {
            if libc::mlockall(libc::MCL_CURRENT | libc::MCL_FUTURE) != 0 {
                return Err(io::Error::last_os_error());
            }
            let ptr = libc::mmap(
                ptr::null_mut(), size, libc::PROT_READ | libc::PROT_WRITE,
                libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_HUGETLB | libc::MAP_LOCKED | libc::MAP_POPULATE,
                -1, 0,
            );
            if ptr == libc::MAP_FAILED { return Err(io::Error::last_os_error()); }
            ptr::write_bytes(ptr as *mut u8, 0, size);
            Ok(Self { ptr, size })
        }
    }
}

impl Drop for HugePageRegion {
    fn drop(&mut self) {
        unsafe {
            if !self.ptr.is_null() && self.ptr != libc::MAP_FAILED { libc::munmap(self.ptr, self.size); }
            libc::munlockall();
        }
    }
}

struct SharedTelemetry {
    processed_cycles: CachePadded<AtomicU64>,
    stop_flag: CachePadded<AtomicBool>,
}

#[inline(always)]
fn timespec_add_ns(ts: &mut libc::timespec, ns: u64) {
    ts.tv_nsec += ns as libc::c_long;
    while ts.tv_nsec >= 1_000_000_000 {
        ts.tv_nsec -= 1_000_000_000;
        ts.tv_sec += 1;
    }
}

#[inline(always)]
fn timespec_diff_ns(end: &libc::timespec, start: &libc::timespec) -> i64 {
    (end.tv_sec as i64 - start.tv_sec as i64) * 1_000_000_000 + (end.tv_nsec as i64 - start.tv_nsec as i64)
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let _huge_mem = HugePageRegion::new(4 * 1024 * 1024)?;
    let (mut producer, mut consumer) = RingBuffer::<(u32, f64)>::new(2048);

    let telemetry = std::sync::Arc::new(SharedTelemetry {
        processed_cycles: CachePadded::new(AtomicU64::new(0)),
        stop_flag: CachePadded::new(AtomicBool::new(false)),
    });

    let telemetry_logger = telemetry.clone();
    let logger_handle = thread::spawn(move || {
        let mut count = 0u64;
        while !telemetry_logger.stop_flag.load(Ordering::Acquire) || !consumer.is_empty() {
            while let Ok(_) = consumer.pop() { count += 1; }
            thread::sleep(std::time::Duration::from_millis(1));
        }
        println!("[Logger] Получено записей из SPSC: {}", count);
    });

    let telemetry_rt = telemetry.clone();
    let rt_handle = thread::spawn(move || -> Result<(), String> {
        move_current_thread_to_cgroup("/sys/fs/cgroup/rt_isolated").map_err(|e| e.to_string())?;
        prefault_stack::<{ 512 * 1024 }>();

        let mut sensor_table: LinearMap<u32, f64, 1024> = LinearMap::new();
        let dl_attr = SchedAttr {
            size: std::mem::size_of::<SchedAttr>() as u32,
            sched_policy: SCHED_DEADLINE,
            sched_flags: SCHED_FLAG_RESET_ON_FORK,
            sched_runtime: 200_000,
            sched_deadline: 500_000,
            sched_period: 1_000_000,
            ..Default::default()
        };
        unsafe { sched_setattr(0, &dl_attr, 0).map_err(|e| e.to_string())?; }

        let fault_guard = PageFaultGuard::new(libc::RUSAGE_THREAD).map_err(|e| e.to_string())?;
        let mut next_wakeup = libc::timespec { tv_sec: 0, tv_nsec: 0 };
        unsafe { libc::clock_gettime(libc::CLOCK_MONOTONIC, &mut next_wakeup); }

        let mut max_jitter_ns: i64 = 0;
        for iter in 0..5000u64 {
            timespec_add_ns(&mut next_wakeup, 1_000_000);
            unsafe { libc::clock_nanosleep(libc::CLOCK_MONOTONIC, libc::TIMER_ABSTIME, &next_wakeup, ptr::null_mut()); }

            let mut actual = libc::timespec { tv_sec: 0, tv_nsec: 0 };
            unsafe { libc::clock_gettime(libc::CLOCK_MONOTONIC, &mut actual); }
            let jitter = timespec_diff_ns(&actual, &next_wakeup);
            if jitter > max_jitter_ns { max_jitter_ns = jitter; }

            let id = (iter % 1024) as u32;
            let val = (iter as f64) * 0.01;
            let _ = sensor_table.insert(id, val);
            let _ = producer.push((id, val));
            telemetry_rt.processed_cycles.fetch_add(1, Ordering::Relaxed);
        }

        let normal_attr = SchedAttr { size: std::mem::size_of::<SchedAttr>() as u32, sched_policy: SCHED_OTHER, ..Default::default() };
        unsafe { let _ = sched_setattr(0, &normal_attr, 0); }

        let stats = fault_guard.elapsed().map_err(|e| e.to_string())?;
        println!("[Rust RT] Max jitter: {} ns | Stats: {:?}", max_jitter_ns, stats);
        Ok(())
    });

    rt_handle.join().unwrap()?;
    telemetry.stop_flag.store(true, Ordering::Release);
    logger_handle.join().unwrap();
    Ok(())
}
```

### 3.3. Сборка Rust с отключением ленивой линковки (`BIND_NOW`)
```bash
RUSTFLAGS="-C target-cpu=native -C link-arg=-Wl,-z,now -C link-arg=-Wl,-z,relro" cargo build --release
```

---

## Часть 4. Верификация и литература
1. **Тестирование задержек ОС:** `sudo cyclictest --mlockall --smp --priority=99 --interval=200 --distance=0`
2. **Проверка отключения ленивой линковки:** `readelf -d ./binary | grep BIND_NOW`
3. **Официальная документация:**
   * Linux Kernel Documentation: *Deadline Task Scheduling* (`Documentation/scheduler/sched-deadline.rst`).
   * Linux Kernel Documentation: *Control Group v2* (`Documentation/admin-guide/cgroup-v2.rst`).
   * ISO/IEC 14882:2023 (C++23 Standard) — `<memory_resource>`, `<flat_map>`, `<expected>`.
   * The Rustonomicon & `rtrb` / `heapless` Crate Documentation.
