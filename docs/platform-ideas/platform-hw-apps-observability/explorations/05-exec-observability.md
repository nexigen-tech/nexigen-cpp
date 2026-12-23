# Заход 05 — nexigen-exec observability

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** рассмотреть один инфраструктурный компонент — `nexigen-exec`:
каталог событий/метрик/трасс, ранний replay, live-зеркало в `recd` и
взаимодействие с suite-level telemetry-профилем.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md` … `explorations/04-recd-self-observability.md`.
- `openspec list --json`: активных change нет.
- Входные решения заходов 02–04: COM-only инфраструктура; порядок запуска
  `recd -> chronod -> sm -> phmd -> apps[]`; `recd` опционален для готовности
  RootFG; RootFG `--app-id`/`--telemetry-settings`, `exec_manager` в
  `SuiteManifest`; `recd` пишет heartbeat `RecorderStatus` в сервис
  `Nexigen/<run_id>/RecorderStatus` (+ companion `...Event`) с TTL 2 s и
  дедуплицирует кадры по `(publisher_id, sequence)`; ранняя телеметрия `exec`
  остаётся в файле с последующим replay; `nexigen-hub` исключён.

## Что проверено

- `nexigen-exec` имеет две роли: короткоживущий CLI (`start/stop/status`) и
  detached suite supervisor; оба пишут в один `execution_manager.jsonl` через
  `logging::FileLogger` (`src/exec/control/execution_manager_logging.cpp`).
- Логи: `app_name = execution_manager_name` (default `nexigen-exec`), без
  плановой ротации; путь `<artifacts_path>/<suite_id>/execution_manager.jsonl`
  или fallback `<cwd>/.nexigen-exec/`; настройки сейчас из
  `<settings_path>/logging.json` с env-overlay (`load_logging_settings`);
  JSONL-поля: `timestamp`, `mono_ns`, `boot`, `level`, `app`, `thread_id`,
  `message`.
- Каталог `event=...` записей: CLI (`command`, `logging_settings_invalid`,
  `logging_unavailable`, `thread_spec_warning`); supervisor lifecycle
  (`suite_started`, `app_launch`, `app_exit`, `app_launch_failed`,
  `retry_scheduled`, `app_failed`, `dependency_wait`, `dependency_failed`,
  `state_entered`, `state_transition_failed`, `transition_canceled`,
  `transition_failed`, `transition_timeout`, `suite_restart`,
  `stop_requested`, `suite_stopped`, `suite_failed`, `unrecoverable_state`);
  ресурсы/исполнение (`execution_time_budget_violation`,
  `execution_time_meter_unavailable`, `json_write_failed`).
- Fork-safety: `suspend_execution_manager_logging()`/
  `resume_execution_manager_logging()` останавливают и пересоздают
  `FileLogger` worker перед `fork` (`suite_supervisor.cpp` вокруг
  запуска/перезапуска приложений); `exec/logging` требует, чтобы logger
  worker не наследовался через `fork`.
- Метрики: `ExecutionManagerMetrics` (`src/exec/control/execution_manager_metrics.cpp`):
  meter `exec`/`1.0.0`; provider с нулевым `collect_interval` (без фонового
  harvester'а, single-threaded между fork); инструменты —
  `exec.cpu.throttled_usec.<group>` (группы с `cpu_quota_us > 0`) и
  `exec.supervisor.tick_jitter_us`; конфиг provider:
  `max_meters=1`, `max_counters=max(1, budgeted_groups)`,
  `max_gauges=max_states=max_statistics=0`, `max_explicit_histograms=1`.
  Sink factory ставится в `nexigen-exec` под `NEXIGEN_ENABLE_COM`;
  `Iceoryx2ExecutionManagerMetricSink::start()` открывает node/sink после
  регистрации; `app_id` жёстко `"EXEC"`; `publish()` вызывается синхронно на
  supervisor tick из `ExecutionTimeMonitor::sample()`. Раннего spool'а до
  готовности `recd` нет.
- Control-plane события: `ProcessLifecycleEvent` публикуется `ControlHostCom`
  через `com::Publisher` + `EventNotifier` на `Nexigen/PHM/ExecutionState`
  (+ `...Event`) для PHM; это не `EventHeader`/`EventProducer` и не
  run-scoped `Events`.
- Трасс у `exec` нет; `TracerProvider`/`Iceoryx2TraceSink` имеют worker-поток
  (дополнительный fork-safety аспект).
- Профиль/идентичность: по заходу 03 EM получает `exec_manager` (default
  `exec_manager`) и читает suite-level telemetry-профиль; сейчас EM читает
  исходный `logging.json`, а метрики используют жёсткий `EXEC`.
- Гонка CLI/supervisor: в `start --config` CLI сначала запускает detached
  supervisor (`start_suite`), затем активирует свой logger и пишет
  `command=start`; supervisor также пишет в тот же `execution_manager.jsonl`.

## Зафиксированные решения

### 1. Suite-level профиль и загрузка

- EM генерирует suite-level telemetry-каталог
  `<artifacts_path>/<suite_id>/telemetry/` из `settings_path`
  (`logging.json`/`metrics.json`/`tracing.json`, env-изолированно) после
  проверки `settings_digests` и до запуска detached supervisor; `exec` читает
  этот профиль.
- CLI `stop`/`status` используют существующий профиль, при отсутствии —
  fallback; одиночные CLI-команды без suite используют прежний
  `<cwd>/.nexigen-exec/` и не претендуют на recd-телеметрию.
- `execution_manager.jsonl` остаётся обязательным durable-каналом EM; из
  профиля берутся options/`sinks.iceoryx2` логов, `metrics.json` и (на
  будущее) `tracing.json`; имя/путь файлового лога EM не меняются.

### 2. Логи: файл + replay + live-зеркало

- Durable-владелец ранней телеметрии — `execution_manager.jsonl`; replay и
  live-зеркало — зона ответственности detached suite supervisor.
- После heartbeat `recd` (`RecorderStatus` state `Recording`, TTL 2 s):
  1. `flush()` FileLogger, `cut` = размер файла по целым строкам;
  2. replay строк `[0, cut)` как `LogFrame` по правилам захода 03
     (`mono_ns → timestamp_ns`, `app_id = exec_manager`, pid = текущий pid EM,
     `thread_id`/level из JSON, payload ≤ 211 байт, `context_id=0`, версия 2,
     детерминированные replay-заголовки для дедупликации `recd`);
  3. live-зеркало включается после догонки накопленного.
- Replay выполняется ограниченными порциями на supervisor tick (чтобы не
  раздувать `exec.supervisor.tick_jitter_us`); новые записи во время replay
  остаются в файле и догоняются, затем включается live.
- Live-зеркало — **M1**: `CompositeLogger<FileLogger, Iceoryx2Logger>`, конфиг
  из suite-level профиля, `app_id = exec_manager`; существующий
  `suspend/resume` расширяется на остановку/пересоздание обоих worker'ов и
  транспортных handle'ов перед `fork` и в parent.
- CLI-записи (`start`/`stop`/`status`): supervisor — единственный владелец
  replay/live; записи CLI, попавшие в файл до `cut`, реплеятся; написанные
  позже остаются только в durable-файле.
- Добавляются сервисные записи о деградации/восстановлении зеркала:
  `event=telemetry_mirror_degraded` (однократно на эпизод) и
  `event=telemetry_replay_completed records=...`.

### 3. Метрики: каталог, spool и replay

- Оставляем `exec.cpu.throttled_usec.<group>` и
  `exec.supervisor.tick_jitter_us`.
- Добавляем агрегатные счётчики без per-app имён (детали остаются в логах):
  - `exec.app_launch_total`
  - `exec.app_exit_total`
  - `exec.app_failure_total`
  - `exec.app_restart_scheduled_total`
  - `exec.state_transition_total`
  - `exec.state_transition_failure_total`
  - `exec.suite_restart_total`
  - `exec.suite_fail_total`
  - `exec.telemetry_mirror_failures_total`
  - `exec.telemetry_spool_dropped_total`
- `ExecutionManagerMetrics` расширяет регистрацию/ёмкости provider config,
  сохраняя zero-interval single-threaded режим и wait-free запись на tick.
- Ранний spool метрик: до готовности `recd` sink складывает `MetricFrame` +
  `TransportHeader` в ограниченный локальный spool
  `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` (default 16 MiB,
  общий бинарный формат с spool `chronod`); после heartbeat `recd` —
  порционный replay на supervisor tick, затем live; дедупликация выполняется
  `recd` по `(publisher_id, sequence)`.
- `app_id` метрик меняется с `"EXEC"` на resolved `exec_manager`; сервис и
  параметры sink берутся из suite-level `metrics.json` и `run_id`.

### 4. Трассы

- **T1 — спанов у `exec` в v1 нет** (явное «none» в observability-решении):
  EM — cold-path control plane; его наблюдаемость покрывается lifecycle-логами
  и агрегатными метриками. Добавление tracer worker'а создало бы
  дополнительную fork-safety нагрузку без готовой причинной связи
  (`TraceHeader` в общий транспорт не встроен). Вернуться к спанам
  (`exec.state_transition`/`exec.suite_start`) можно после работ по
  trace-propagation.

### 5. Control-plane события

- `ProcessLifecycleEvent` остаётся PHM control-каналом
  (`Nexigen/PHM/ExecutionState`), не переводится в `Events`-поток и не
  дублируется в `recd`: канонические lifecycle-записи EM — его логи.
- Отдельный типизированный `Events`-поток EM в v1 не вводится; при
  необходимости позже — через `EventProducer<T>` + `EventHeader` +
  `SchemaAnnouncer` по контракту захода 04.

## Открытые вопросы (за пределами захода 05)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/device) и границы HW-наблюдаемости.
- Состав метрик/трасс `chronod`/`sm`/`phmd` и нормализация
  `PHM SecurityEvent`.
- Сохранять ли отдельную `.nxrec`-сессию `chronod` (`record_session_path`).
- Детали реализации `CompositeLogger` fork-safety (остановка/пересоздание
  `Iceoryx2Logger` и node handle перед fork) и порогов replay-порций — в
  OpenSpec change.

## Следующий шаг

Заход 06 — следующий компонент по согласованной последовательности:
`nexigen-chronod` (состав телеметрии, spool-детали, вопрос отдельной сессии
`record_session_path`). Затем `nexigen-sm` и `nexigen-phmd`.
