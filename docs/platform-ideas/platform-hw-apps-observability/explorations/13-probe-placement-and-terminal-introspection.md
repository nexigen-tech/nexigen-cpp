# Заход 13 — `nexigen-probe`: placement/resource limits и терминальная интроспекция

**Status:** `done`
**Дата:** 2026-12-24
**Цель захода:** зафиксировать в `nexigen-probe` возможность управлять
размещением/лимитами probe-потоков и добавить локальную терминальную
интроспекцию (состояние probe, клиенты, каталог метрик, последние значения,
watch) без нового демона и без нарушения read-only/privilege-границы.

## Контекст и вход

- Прочитаны `README.md` идеи, `reasoning.md`, заходы 10–12 и активный
  OpenSpec change `nexigen-probe`.
- Проверены `include/nexigen/runtime/thread_management.hpp`,
  `include/nexigen/exec/control/platform_controls.hpp`,
  `include/nexigen/exec/resource/cgroup_budget.hpp`.
- Учтены предыдущие решения захода 12: probe — единственный privileged L2
  коллектор, bridge — единственный unprivileged клиент, observer читает
  `Metrics`/health через bridge и не подключается к probe socket.
- В рабочем дереве также уже были начаты правки `nexigen-probe` под
  per-role CPU placement и `RLIMIT`/cgroup-ограничения; они вошли в этот
  заход и консолидированы в тех же артефактах.

## Что проверено

- `nexigen-probe` уже линкует `nexigen_runtime`: доступны `CpuSet` (1024-bit),
  `ThreadSpec` (name/cpus/policy/priority/mode) и `WorkerThread` (применяет
  spec до тела потока).
- В probe уже есть отдельные потоки: source collectors (`pmu`, `resctrl`,
  `ebpf`, `nvme`, `gpu`), dispatcher, endpoint event-loop и offline writer.
- У probe уже есть per-client bounded outbound queue и counters
  `enqueued`/`dropped`/`bytes_dropped`; peer credentials и `client_id` есть в
  handshake.
- `ProbeConfig` до захода 13 не имел полей CPU placement/resource limits;
  `ProbeRequestKind` ограничен `Status`, `Subscribe`, `Resync`, `Bye`;
  `--status` отдавал только `ProbeHealthStatus`.
- В дизайне уже было обещано, что `Resync` возвращает bounded baseline из
  текущего состояния, но отдельного хранилища последних значений не было.

## Решения: placement и resource limits

1. **Per-role CPU placement через `runtime::ThreadSpec`/`CpuSet`.**
   `ProbePlacementConfig` содержит `default` и overrides для `main`, пяти
   source-коллекторов, `dispatcher`, `endpoint`, `offline_writer`.
   `ProbeThreadPlacement` = `cpus` + `apply_mode` (`BestEffort`/`Required`).
   Роль с непустым `cpus` использует свой набор, иначе `default`; пустой
   effective set наследует affinity. Все probe-потоки работают на
   `SCHED_OTHER` priority 0; RT не конфигурируется, чтобы `cpu.max` реально
   применялся.
2. **Process resource limits.** `ProbeResourceLimitsConfig`:
   - `memory_limit_bytes` (0 = наследовать; `1 MiB..1 GiB`) → lowering-only
     `RLIMIT_AS` до preallocation source-буферов;
   - `max_open_files` (0 = наследовать; `256..65536`) → lowering-only
     `RLIMIT_NOFILE` до открытия source/endpoint дескрипторов;
   - значение проверяется против расчётного startup allocation/fd-плана и
     inherited hard limit; ошибка → `Failed` до открытия ресурсов.
3. **Inherited cgroup v2 проверяется только read-only.** `expected_path`,
   `cpu_quota_us`/`cpu_period_us`, `memory_max_bytes`, `pids_max` задают
   требования к cgroup, которую создаёт система/systemd/launcher. Probe читает
   `/proc/self/cgroup` и собственные `cpu.max`/`memory.max`/`pids.max`; при
   несовпадении/`max`/отсутствии файла — `Failed` до endpoint. Probe не
   создаёт и не пишет cgroup-файлы; строгий read-only сохраняется. Suite
   `exec/resource-groups` probe не управляет: это standalone privileged tool.
4. **Наблюдаемость:** `ProbePlacementStatus` (applied/failed role masks) и
   `ProbeResourceLimitsStatus` (effective limits/flags) входят в
   `ProbeHealthStatus`; ошибки `BestEffort` видны в масках/диагностике.

## Решения: терминальная интроспекция

```
terminal / CLI
     |
     |  AF_UNIX SOCK_SEQPACKET, Hello/token/SO_PEERCRED (read-only)
     v
nexigen-probe endpoint
     |-- Status/Health       -> ProbeHealthStatus (+ client aggregates)
     |-- ListMetrics         -> ProbeMetricCatalog (fixed catalog)
     |-- ListClients         -> ProbeClientList (<= max_clients)
     |-- QueryValues         -> paged ProbeValueSnapshot (latest cache)
     |-- Subscribe + watch   -> ProbeBatch / ProbeGapMarker / Health (JSONL)
     v
dispatcher (latest-values table, per-client queue/stat counters)
```

5. **CLI modes в том же бинарнике `nexigen-probe`:** к существующему
   `--status` добавляются `--clients`, `--metrics`, `--values`, `--watch`.
   Команды используют `--config` только для IPC-настроек (socket/token), не
   поднимают источники/endpoint/offline capture и не требуют root; являются
   обычными authenticated read-only клиентами с `client_id`
   `nexigen-probe-cli`. Query-соединение помечается `self_query` в
   `ListClients`.
6. **Форматы и фильтры:** `--clients`/`--metrics`/`--values` поддерживают
   bounded-фильтры `--source`, `--metric`, `--entity`, `--cgroup`, `--device`
   и `--format json|table` (default `json`); `--values` автоматически обходит
   страницы `next_cursor`. `--watch` выдаёт JSON-lines по полученным
   `ProbeBatch`/`Gap`/`Health` до SIGINT. Ошибки endpoint/auth/version/query
   завершаются non-zero с redacted diagnostic.
7. **Протокол (schema v1, change ещё не реализован):**
   `ProbeRequestKind` дополняется `ListMetrics`, `ListClients`,
   `QueryValues` (append-only). `ProbeRequest` получает `cursor u64` и
   `limit u16` (0 = default/max, сервер клампит до 64 для values).
   `ProbeResponse` несёт cold payload по типу запроса:
   - `ProbeMetricCatalog` (<=64 `ProbeMetricCatalogEntry` с source/metric/
     unit/scope/flags + source_states/reasons) — 4632 B;
   - `ProbeClientList` (<=16 `ProbeClientStatus` с peer pid/uid/gid, flags,
     source mask, queue depth, timestamps, enqueued/sent/dropped batches и
     bytes, gaps/resyncs; `self_index`, `self_query`) — 2832 B;
   - `ProbeValueSnapshot` (<=64 `ProbeMetricValue` с labels/time/value/flags/
     gap_reason + `next_cursor`/`total_matched`) — 23064 B.
   Все payload'ы ниже default `max_payload_bytes=32768`; encode/decode
   без аллокаций.
8. **Latest-values cache.** Dispatcher владеет preallocated таблицей
   `ProbeMetricValue` на series (до hard cap 8192 записей, 360 B каждая,
   <= 2.95 MiB worst case), размер считается из конфигурации sources/
   selectors и входит в startup allocation plan/`RLIMIT_AS`. Каждый
   sample/gap обновляет запись; gap/reset/unavailable не подменяются нулём.
   Переполнение инкрементит `latest_values_dropped_total` в health и не растит
   память. Эта же таблица питает `Resync` baseline и `QueryValues`; запрос
   значений не запускает sampling.
9. **Client statistics.** Endpoint владеет peer identity/state/sent bytes/
   last send; dispatcher — source mask/queue depth/enqueued/dropped bytes/
   gaps/resyncs. Снимок для `ListClients`/health собирается read-only без
   блокировки sample path; в health добавлены агрегаты `connected_clients` и
   batch/byte counters.
10. **Граница ответственности:** CLI — локальный операторский инструмент
    probe; он не заменяет `nexigen-metrics-bridge`/observer и не добавляет
    suite-каналов/телеметрии. Token и payload клиентов не выводятся.

## Открытые вопросы

- Точную формулу оценки размера latest-values таблицы из configured
  selectors и значения `latest_values_dropped_total` откалибровать при
  реализации по фактическим счётчикам серий; hard cap 8192 и 64 values/page
  зафиксированы как верхние границы.
- Точные наборы колонок `--format table` и имена JSON-полей CLI остаются
  деталью реализации при сохранении стабильных протокольных типов; при
  необходимости отдельный `nexigen-probe-ctl` можно сделать позже тонкой
  обёрткой, текущее решение — один бинарник.
- `--watch` использует существующий `Subscribe`-поток; вопрос включения в
  watch health по умолчанию решается в реализации (сейчас контракт допускает
  batch/gap/health events).

## Следующий шаг

- Правки внесены в `openspec/changes/nexigen-probe/` (proposal/design/specs/
  tasks): placement/resource limits и терминальная интроспекция отражены в
  контрактах и сценариях.
- Следующие активные changes по порядку: `nexigen-probe` → затем
  `nexigen-metrics-bridge` → `nexigen-observe` (`retire-prometheus-exposition`
  и `metrics-observable-labels` уже реализованы/архивированы).
