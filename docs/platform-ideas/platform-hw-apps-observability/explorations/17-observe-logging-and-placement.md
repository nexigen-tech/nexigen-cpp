# Заход 17 — `nexigen-observe`: встроенное логирование и placement/limits

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** определить, как встроить в `nexigen-observe` собственное
логирование (файл в отдельной конфигурируемой директории + UI-консоль,
ротация с удалением самых старых файлов) и возможность задавать привязку к
ядрам, приоритеты/политики планирования и ограничения ресурсов.

## Контекст и текущий дизайн

`nexigen-observe` спроектирован как read-only C++23 tool-local приложение с
двумя рабочими потоками (`observe-collector`, `observe-http`), без
собственного логгера/лог-файла и без placement/limits; конфигурация
задавалась только CLI. Контракт read-only запрещает запись в наблюдаемые
run/session/artifact каталоги, `/proc`, `/sys` — для собственного
лог-каталога вводится явное исключение: запись разрешена только в
сконфигурированный отдельный каталог логов, который проверяется на
пересечение с наблюдаемыми путями и псевдо-ФС.

## Факты по существующей инфраструктуре

### Логирование

- `nexigen::logging::FileLogger` — async wait-free JSON-lines логгер с
  фоновым writer-потоком. Поддерживает scheduled directory rotation
  (`RotationSchedule::None|Hourly|Daily|Custom`), size-based segment rotation
  (`max_file_size_bytes`, сегменты `app.<N>.jsonl`) и open-before-close при
  ротации.
- **Удаления старых файлов в `FileLogger`/`FileSink` нет**: retention есть
  только локально в `nexigen-logd` (`max_archive_files`) и не покрывает
  `FileLogger`/period-каталоги.
- Scheduled rotation `FileSink` зависит от `chrono::TimeBaseClock`
  (`utc_from_canonical`); без привязанной time base period rotation не
  срабатывает, а size-based сегменты продолжают работать. Для standalone
  observe нельзя рассчитывать только на календарную ротацию.
- `ConsoleLogger` — отдельный async sink в stdout/stderr с отдельным
  worker-потоком; `CompositeLogger<FileLogger, ConsoleLogger>` даёт два
  фоновых потока. Для UI-консоли observe это не подходит: нужен bounded
  in-memory ring собственных записей observe.
- `FileLoggerConfig`/`ConsoleLoggerConfig` сейчас имеют только
  `background_cpus`, без `worker_thread`; `Iceoryx2LoggerConfig` уже имеет
  optional `worker_thread` (`ThreadSpec`) и общий helper
  `detail::effective_worker_thread` (empty spec → legacy `background_cpus`;
  requested spec без CPU наследует pool; явные CPU перекрывают pool).
- `ConsoleLogger` уже имеет в спеке требование «Console writer accepts a
  thread specification» с `ThreadSpec`, но конфиг/реализация отстают — новый
  prerequisite change приводит их в соответствие.

### Placement и limits

- `runtime::ThreadSpec` поддерживает `name`, `cpus`, `policy`
  (`Other|FIFO|RR`), `priority`, `mode` (`BestEffort|Required`).
- `runtime::apply_thread_spec_self(spec, report)` применяет spec к
  вызывающему потоку (main) с rollback в `Required`;
  `WorkerThread<Body>` применяет spec до входа в тело worker'а;
  `logging::FileLogger`/`ConsoleLogger` применяют worker spec до drain-loop.
- Прецеденты:
  - `nexigen-metrics-bridge`: `ThreadSpec` per role, `BestEffort` warning vs
    `Required` abort, `memory_limit_mb` → `RLIMIT_AS`, startup memory plan,
    `allow_rt_priority` + запрет RT при ненулевом `cpu_quota_us`; cgroup-лимиты
    применяет EM, bridge их не пишет.
  - `nexigen-probe`: lowering-only `RLIMIT_AS`/`RLIMIT_NOFILE` с проверкой
    стартового плана и inherited hard limit; read-only проверка inherited
    cgroup v2 (`expected_path`, `cpu.max`, `memory.max`, `pids.max`), cgroup
    не пишется.
- `nexigen-observe` standalone (не suite-managed daemon), поэтому cgroup не
  создаёт и не пишет: повторяет probe-подход lowering-only rlimit + read-only
  audit inherited cgroup.

## Принятые решения

### 1. Конфигурация

`nexigen-observe` получает optional `--config <path>` (JSON `ObserveConfig`)
и сохраняет CLI-overrides; precedence `CLI > config > defaults`. В
`ObserveConfig` добавляются секции:

```json
{
  "listen": "127.0.0.1:8090",
  "logging": {
    "directory": "./logs/observe",
    "file_name": "observe.jsonl",
    "level": "info",
    "max_file_size_bytes": 67108864,
    "max_files": 8,
    "max_total_bytes": 536870912
  },
  "threads": {
    "main": { "name": "observe-main", "cpus": [0], "policy": "other", "priority": 0, "mode": "best_effort" },
    "collector": { "name": "observe-collect", "cpus": [1], "policy": "other", "priority": 0, "mode": "best_effort" },
    "http": { "name": "observe-http", "cpus": [2], "policy": "other", "priority": 0, "mode": "best_effort" },
    "file_logger": { "name": "observe-file", "cpus": [3], "policy": "other", "priority": 0, "mode": "best_effort" }
  },
  "resources": {
    "memory_limit_bytes": 0,
    "max_open_files": 0,
    "allow_rt_priority": false,
    "cgroup": {
      "expected_path": "",
      "cpu_quota_us": 0,
      "cpu_period_us": 100000,
      "memory_max_bytes": 0,
      "pids_max": 0
    }
  }
}
```

- CLI добавляет `--config <path>` и явные overrides для лог-настроек
  (`--log-dir`, `--log-level`, `--log-max-file-size-bytes`,
  `--log-max-files`, `--log-max-total-bytes`); placement/limits задаются в
  config-файле.
- Строгая валидация до создания лог-каталога/открытия listener: неизвестные
  ключи/неверные типы/диапазоны отклоняются; `ThreadSpec` валидируется
  статически; token остаётся redacted.
- `logging.directory` по умолчанию `./logs/observe`, ≤511 байт; нормализуется
  и проверяется, что не лежит внутри monitored `run_dir`/session/artifact
  путей, не равен `/`, `/proc`, `/sys`, `/proc/irq`, `/sys/fs/cgroup`; symlink
  на существующий лог-каталог отклоняется. Создание/запись разрешены только
  в этот каталог (единственное write-исключение read-only контракта).
- `logging.file_name` по умолчанию `observe.jsonl`, basename ≤63 байт, без
  `/`; `logging.level` — `verbose|debug|info|warning|error|fatal`, default
  `info`; `max_file_size_bytes` default 64 MiB; `max_files` default 8 (0 =
  unlimited); `max_total_bytes` default 512 MiB (0 = unlimited).

### 2. Логирование

- **Файл:** `logging::FileLogger` c `RotationSchedule::None`, size-ротацией
  (`observe.jsonl`, `observe.1.jsonl`, ...), retention по `max_files` +
  `max_total_bytes`; работает без time base, календарная ротация observe в
  v1 не используется.
- **Retention в `logging`:** новый prerequisite OpenSpec change
  `logging-file-retention-placement` добавляет в `FileLoggerConfig` поля
  `max_files`/`max_total_bytes`, а в `FileSink` — pruning на writer-потоке
  при `start()` и после закрытия ротированного файла/смены периода.
  Удаляются только закрытые файлы, соответствующие шаблону имени данного
  логгера (`<file_name>` и `<stem>.<N><ext>`), самые старые первыми (по
  mtime/периоду/индексу); активный файл не удаляется никогда; чужие файлы и
  каталоги не трогаются; ошибки retention не фатальны, латчат `SystemError`
  на следующем `flush()`; при `max_files=0`/`max_total_bytes=0` поведение
  как раньше. Если активный файл один превышает лимит, он остаётся до
  следующей ротации. Сканирование без явных heap-аллокаций (фиксированные
  буферы, `opendir/readdir/unlink`) на writer-потоке.
- **Placement логгера:** тот же prerequisite добавляет optional
  `runtime::ThreadSpec worker_thread` в `FileLoggerConfig` и
  `ConsoleLoggerConfig` (семантика как у `Iceoryx2LoggerConfig`:
  `effective_worker_thread`; пустой spec сохраняет legacy `background_cpus`;
  spec без CPU наследует pool; явные CPU перекрывают pool; `validate()`
  до старта worker'а; `Required` failure валит startup, `BestEffort` —
  предупреждение и работа с inherited атрибутами).
- **UI-консоль observe:** отдельный sink в stdout/stderr не используется;
  вместо `ConsoleLogger` observe ведёт bounded in-memory ring собственных
  записей (`ObserveConsoleRing`: 8 shards × 256 slots × 1024 B + 8 heads
  по 64 B = 2,097,664 B, `alignas(64)`, per-producer wait-free shards для
  main/collector/http, seqlock на слоте, overwrite oldest, no heap). Каждая запись содержит
  `seq`, `mono_ns`, nullable `utc_ns`, level, source file/line и
  обрезанное по UTF-8 сообщение (≤ 960 B). Runtime-логи идут и в
  `FileLogger`, и в ring; `OBS-BOOT`/ошибки до инициализации логгера — в
  stderr; stdout остаётся чистым для `--snapshot-json`.
- **API/UI консоли:** `GET /api/v1/observe/logs?after_seq&level&limit`
  (envelope, bounded, курсор, явный gap/overflow при вытеснении) и SSE
  событие `observe_log` в `/api/v1/stream`; в UI — top-level страница
  **Console** (фильтр по уровню, пауза/автоскролл, без clear/delete —
  read-only). Доступ под той же auth/TLS. Записи файла и ring не зависят
  от time base; `utc_ns=null` при unresolved UTC.
- **Ротация/retention defaults:** `max_file_size_bytes=64 MiB`,
  `max_files=8`, `max_total_bytes=512 MiB`; при `RotationSchedule::None`
  файлы лежат в одном каталоге; удаление старых — в `FileLogger` writer
  thread (отдельный `log_retention` поток не нужен).

### 3. Placement и limits

- Роли потоков: `main`, `collector`, `http`, `file_logger`. Отдельной роли
  `console_logger` нет (UI-консоль — ring без worker-потока), отдельной роли
  `log_retention` нет (retention в writer-потоке `file_logger`).
- Применение:
  - `main` — `apply_thread_spec_self` до создания workers/логгера;
  - `collector`/`http` — `WorkerThread`/`ThreadSpec` до входа в тело;
  - `file_logger` — `FileLoggerConfig.worker_thread` (через prerequisite
    change);
  - `BestEffort` — предупреждение в лог/ring и продолжение с inherited
    атрибутами; `Required` — abort startup до listener/частичного запуска.
- `resources.memory_limit_bytes` → lowering-only `RLIMIT_AS` после проверки
  стартового memory plan (live model 30.5 MiB + SSE/HTTP 6.0 MiB +
  console ring 2.0 MiB + ~2 MiB headroom ≈ **40.5 MiB** default, масштабируется
  от `max_series`/`max_window`) и inherited hard limit.
- `resources.max_open_files` → lowering-only `RLIMIT_NOFILE` после проверки
  fd-плана (listener/epoll/eventfd/signalfd, до 32 HTTP/8 SSE клиентов,
  лог-файлы/retention scan, временные read-only открытия `/proc`/`/sys`/
  session); значение диапазона проверяется против плана и inherited hard
  limit.
- RT-политики: `FIFO`/`RR` требуют `resources.allow_rt_priority == true`
  (default false) и явной проверки inherited cgroup `cpu.max` read-only:
  конечная квота (`cpu_quota_us > 0`/`cpu.max` не `max`) запрещает RT на
  старте; при отсутствии прав (`CAP_SYS_NICE`/root) `BestEffort` даёт
  warning, `Required` валит startup.
- `resources.cgroup` — read-only audit inherited cgroup v2
  (`/proc/self/cgroup`, `cpu.max`, `memory.max`, `pids.max`) как в
  `nexigen-probe`: `expected_path` и верхние границы
  (`cpu_quota_us`/`cpu_period_us`, `memory_max_bytes`, `pids_max`);
  превышение/несоответствие — fail startup; запись в cgroup никогда не
  выполняется.
- `mlockall` и дополнительные `RLIMIT_FSIZE`/`RLIMIT_CPU` в этом заходе не
  вводятся; `RLIMIT_AS`/`RLIMIT_NOFILE` и read-only cgroup audit покрывают
  запрошенные ограничения ресурсов. `working_dir` не требуется.

## Артефакты

- Создан prerequisite OpenSpec change
  `openspec/changes/logging-file-retention-placement/` (retention в
  `FileLogger`/`FileSink`, `worker_thread` в `FileLoggerConfig`/
  `ConsoleLoggerConfig`).
- Обновлены `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
  и delta-спеки `tools/nexigen-observe`, `observe/http-api`, `observe/web-ui`.
- Обновлены `README.md` и `reasoning.md` идеи.

## Открытые вопросы

Открытых вопросов по логированию и placement/limits нет; implementation-time
детали (фактические измерения памяти/латентности и проверки на живых
средах) остаются в задачах OpenSpec changes.

## Следующий шаг

Применить prerequisite change
[`logging-file-retention-placement`](../../../../openspec/changes/logging-file-retention-placement/proposal.md)
(реализация retention в `FileLogger` и `worker_thread` в конфигах
`FileLogger`/`ConsoleLogger`), затем реализовывать
[`nexigen-observe`](../../../../openspec/changes/nexigen-observe/proposal.md)
через `/opsx-apply`.
