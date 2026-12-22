# Tasks

## 1. Nested sink settings and Iceoryx2 policy

- [x] 1.1 Добавить типизированные значения sink-настроек `FileSinkSettings`, `Iceoryx2SinkSettings` в `logging`, `Iceoryx2MetricSinkSettings` в `metrics`, `Iceoryx2TraceSinkSettings` в `tracing` (отдельные заголовки snake_case, `to_string()` + free `to_string`, `std::formatter`, non-throwing `to_json`/`from_json` под `JSON_NOEXCEPTION=1`). Обновить Doxygen-комментарии в новых и затронутых заголовках `include/nexigen/{logging,metrics,tracing}/`. Проверка: unit-тесты сериализации/форматирования/to_string и hostile JSON для каждого типа проходят в COM и COM-free сборках.

- [x] 1.2 Перевести загрузчики `logging::load_logging_settings`, `metrics::load_metrics_settings`, `tracing::load_tracing_settings` на вложенные `sinks.iceoryx2`/`sinks.file`, сохранив `initial_log_level`, capacity, poll interval и `spam_protection` на верхнем уровне; поддержать legacy-алиасы (плоские `log_root_directory`/`max_file_size_bytes` и старый `sink` объект) с диагностикой и приоритетом вложенного значения. Обновить Doxygen-комментарии в затронутых заголовках `include/nexigen/{logging,metrics,tracing}/`. Проверка: тесты в `tests/{logging,metrics,tracing}/settings_test.cpp` покрывают вложенные секции, legacy-алиасы, отсутствие `sinks`, best-effort диагностики и каноническую сериализацию.

- [x] 1.3 Убрать файловые поля `log_root_directory` и `max_file_size_bytes` из `logging::LoggerOptions`; перевести маппинг `FileLoggerConfig` на `sinks.file`, а `ConsoleLoggerConfig`/`Iceoryx2LoggerConfig` — на общие поля и `sinks.iceoryx2` (`service_name`, `throttle`) с сохранением `app_id` из policy. Проверка: обновить `tests/logging/*` и `tests/app/*`; убедиться, что `FileLogger` получает размер/корень из `sinks.file`, а `Iceoryx2Logger` — service/throttle из `sinks.iceoryx2`.

- [x] 1.4 Перевести `Iceoryx2Policy` на чтение `sinks.iceoryx2` для logger/metric/trace sink, сохранив runtime `app_id` из `TelemetryIdentity`; заменить захардкоженные `nexigen/metrics/stream`/`nexigen/trace/stream` на run-scoped defaults `Nexigen/<run_id>/Log|Metrics|Tracing` и unscoped defaults `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, `Nexigen/Tracing/nexigen`; синхронизировать дефолты `Iceoryx2MetricSinkConfig`/`Iceoryx2TraceSinkConfig`. Обновить Doxygen-комментарии в `include/nexigen/app/policies/iceoryx2_policy.hpp`, `include/nexigen/metrics/iceoryx2_metric_sink_config.hpp`, `include/nexigen/tracing/iceoryx2_trace_sink_config.hpp`. Проверка: COM-тесты `tests/app/*` проверяют mapping настроек, run-scoped имена при `NEXIGEN_RUN_ID`, unscoped defaults и переопределение `service_name`.

- [x] 1.5 Перевести `FilePolicy` на чтение `sinks.file`; при отсутствии файловых путей возвращать `InvalidArgument`; убедиться, что типовой iceoryx2-профиль не требует file sink. Проверка: COM-тесты `FilePolicy` для валидных `sinks.file`, отсутствующих путей и iceoryx2-only настроек.

## 2. Recorder readiness and telemetry profile

- [x] 2.1 Добавить в `nexigen-recd` разбор `--app-name`/`NEXIGEN_APP_NAME` и отчёт `Running` в EM через `ApplicationStateReporter` только после создания сессии, подписки на все включённые потоки и готовности `WaitSet`; ошибка инициализации завершает процесс ненулевым кодом без отчёта. Проверка: тесты/CLI-тесты `tools/nexigen-recd` и unit-тесты readiness reporter подтверждают отсутствие отчёта до готовности, отчёт после инициализации и отсутствие отчёта без имени.

- [x] 2.2 Обновить генерацию snapshot в `ExecutionManager::write_suite_settings`: сохранять вложенные `sinks.iceoryx2`, не генерировать `sinks.file`/`app.jsonl`/`metrics.jsonl`/`traces.jsonl` для типового iceoryx2-профиля, не предсоздавать пустые telemetry-файлы; при явно заданном `sinks.file` по-прежнему переписывать пути внутрь attempt-каталога. Проверка: тесты `tests/exec/app_suite_test.cpp` и `execution_manager_test.cpp` для iceoryx2-only и явного file-sink профилей.

- [x] 2.3 Обновить `examples/suite`, `examples/integration/suite_2_apps` и `examples/integration/simulation_suite`: типовой профиль использует `sinks.iceoryx2` и recorder, файловые настройки удаляются из типового примера; примеры `suite.json`/`sm.json` демонстрируют RootFG-инфраструктуру и зависимости групп. Проверка: `examples/suite/check_invalid_settings.sh` и smoke-скрипты проходят с обновлёнными манифестами.

## 3. RootFG infrastructure processes and EM gating

- [x] 3.1 В `resolve_suite_launch`/`ExecutionManager::build_argv` не добавлять RootFG-процессам автоматические `--settings`, `--app-id`, `--app-name` и не генерировать им application snapshot; сохранить для них явные `args`/`env` и reserved `NEXIGEN_*` identity env. Обновить Doxygen-комментарии в `include/nexigen/exec/control/start_options.hpp` и `include/nexigen/exec/control/execution_manager.hpp`. Проверка: тесты `tests/exec/app_suite_test.cpp` и `execution_manager_test.cpp`: RootFG argv без app-флагов, обычное приложение с флагами, strict CLI `nexigen-recd`/`nexigen-chronod` стартует.

- [x] 3.2 Реализовать запуск RootFG-инфраструктуры как обычных `apps[]` с process-dependencies (`chronod` → `recd` → `sm`/`phmd`) и подтверждением `RootFG:Startup` только после готовности всех RootFG-процессов; failure/timeout инфраструктуры не допускает запуск прикладных групп. Проверка: тесты `tests/exec/root_function_group_test.cpp`/`app_suite_test.cpp` и интеграционный smoke с RootFG-зависимостями.

- [x] 3.3 В COM-пути `StateClient::launch_ready_apps` применять `time_base_ready` к зависимости от `manifest.time_base_process`; в `start_suite_apps` при наличии `RootFG` ставить в очередь только `RootFG:Startup`, а в `StateClient` отклонять не-off-like переходы не-RootFG групп до `RootFG:Run`. Обновить Doxygen-комментарии в `include/nexigen/exec/state/state_client.hpp` и `include/nexigen/exec/suite/detail/suite_supervisor.hpp`. Проверка: тесты `tests/exec/state_client_test.cpp`, `suite_supervisor_control_test.cpp`, `suite_control_test.cpp` покрывают time-base gate, отказ до RootFG Run и успешный переход после RootFG Run.

## 4. SM group dependencies and on-state triggers

- [x] 4.1 Добавить `FunctionGroup::start_requires` в `SmManifest` (парсинг, `to_json`/`from_json`, `to_string`, `std::formatter`) и валидацию: неизвестная группа кроме reserved `RootFG`, неизвестное состояние, цикл зависимостей; обновить Doxygen-комментарии в `include/nexigen/sm/sm_manifest.hpp`. Проверка: unit-тесты `tests/sm/*` на round-trip, hostile JSON, неизвестные group/state и цикл.

- [x] 4.2 Добавить `LightweightStateMachineConfig::on_state` (state + action indices) с валидацией и сериализацией; в `LsmRuntime` выполнять transition actions через EM, при `InProgress` повторять, при `Success` выполнять `on_state` действия ровно один раз, при ошибке/таймауте не выполнять; в `LsmRuntime`/`StateManager` проверять `start_requires` до перехода из off-like состояния. Обновить Doxygen-комментарии в `include/nexigen/sm/lightweight_state_machine.hpp`, `include/nexigen/sm/lsm_runtime.hpp`, `include/nexigen/sm/state_manager.hpp`. Проверка: unit-тесты `tests/sm/*` для `on_state` после подтверждения, подавления при ошибке, guard-отказа без EM-команды и приоритета `RootFG`.

- [x] 4.3 Обновить документацию SM/exec: `docs/articles/sm.md`, `docs/exec-suite.md`, `docs/exec-manifest.md`, `docs/articles/recorder.md`, а также Mermaid-схемы в `docs/architecture.md` для RootFG-инфраструктуры и групповых зависимостей. Проверка: документация содержит примеры `suite.json`/`sm.json`, описание `start_requires`/`on_state` и совпадает с фактическими именами полей.

## 5. Verification and integration

- [x] 5.1 Обновить затронутые спеки/примеры и убедиться, что `openspec validate suite-platform-orchestration --strict` проходит, а legacy-алиасы и новые nested-секции покрыты тестами. Проверка: команда валидации успешна, grep по тестам подтверждает сценарии legacy-алиасов и RootFG/guard/on_state.

- [x] 5.2 Скомпилировать и прогнать 100% unit-тестов под Debug, Release (`-O3 -march=native -flto` с latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) и AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) в COM и COM-free конфигурациях; выполнить `clang-format` и `scripts/run-quality-gates.sh`. Проверка: все сборки и тесты зелёные, полный test matrix `scripts/run-test-matrix.sh -j 64` проходит.

Archive architecture facts: see `amendment.md`.
