# Tasks

## 1. Application settings and supervision

- [x] 1.1 Добавить default-true параметр `apply_environment` в
  `core::settings_io::load_settings_document` и публичные файловые загрузчики
  `logging::load_logging_settings`, `metrics::load_metrics_settings`,
  `tracing::load_tracing_settings`, `chrono::load_chrono_settings`, а также в
  `app::load_app_settings(paths, out, apply_environment = true)`; пробросить
  флаг в `load_settings_document` так, чтобы `false` полностью пропускал
  environment-overlay для всех этих подсистем. Обновить Doxygen-комментарии в
  затронутых заголовках `include/nexigen/{logging,metrics,tracing,chrono}/` и
  `include/nexigen/app/app_settings.hpp`. Проверка: добавить/обновить unit-тесты
  в `tests/{logging,metrics,tracing,chrono,app}` — при `false` переменная
  `NEXIGEN_LOG_LEVEL`/`NEXIGEN_METRICS_COLLECT_INTERVAL_NS` не меняет
  результат, при `true` поведение существующих тестов не меняется.

- [x] 1.2 Исправить no-`--settings` ветку `load_or_default_settings` в
  `src/app/settings_bootstrap.cpp`: вызывать
  `app::load_app_settings(AppSettingsPaths{}, settings, true)`, обрабатывать
  ошибку/диагностики так же, как в файловой ветке, затем сохранять
  standalone-дефолт `metrics.collect_interval = 1s` и identity-only разбор
  `--app-id/--app-name/--log-level/--help`. Проверка: тесты в
  `tests/app/app_runtime_test.cpp` и `tests/app/command_line_test.cpp` —
  без `--settings` документированный env-override (например
  `NEXIGEN_LOG_LEVEL` или `NEXIGEN_METRICS_COLLECT_INTERVAL_NS`) попадает в
  `Settings`, невалидный env даёт диагностический отказ `create`, а без env
  интервал метрик остаётся `1s`.

- [x] 1.3 Обновить `ApplicationSupervision::initialize` /
  `resolve_supervision_channels`: включать supervision, если непусто
  `SupervisionSettings::function_group` из загруженного снимка **или**
  непуст `NEXIGEN_FUNCTION_GROUP`; при обоих значениях приоритет у
  `settings.function_group`. Обновить Doxygen-комментарии в
  `include/nexigen/app/supervision_channels.hpp`,
  `include/nexigen/app/supervision_settings.hpp` и комментарии в
  `src/app/settings_bootstrap.cpp`/`supervision_channels.cpp`. Проверка:
  COM-тесты в `tests/app/app_runtime_test.cpp` — `supervision.json` с
  `function_group` из `--settings` делает `app->supervised()` истинным и каналы
  выводятся из этой группы; env-only fallback продолжает работать; при
  обоих пустых значениях хендлы не создаются; при конфликте побеждает
  snapshot-группа.

- [x] 1.4 Обновить контракт `--settings` в `include/nexigen/app/command_line.hpp`,
  `src/app/command_line.cpp` и тестах `tests/app/command_line_test.cpp`:
  шесть фиксированных файлов (`logging.json`, `metrics.json`, `tracing.json`,
  `chrono.json`, `supervision.json`, `application.json`), отсутствие
  `--settings` оставляет все шесть locations пустыми, повторный `--settings`
  по-прежнему оставляет последнее значение. Обновить Doxygen-комментарии в
  затронутом заголовке. Проверка: unit-тесты на шесть путей, trailing slash и
  отсутствие директории; `app::make_app_settings_paths` возвращает все шесть
  имён.

## 2. Execution manager snapshot and launch contract

- [x] 2.1 Расширить `exec::StartOptions`
  (`include/nexigen/exec/control/start_options.hpp`) полями
  `settings_snapshot_dir`, `function_group` и `time_base_segment` с
  Doxygen-комментариями и включить их в `to_string()`. В `resolve_suite_launch`
  (`src/exec/suite/suite_launch_plan.cpp`) заполнять
  `settings_snapshot_dir = instance_dir + "/settings"`,
  `function_group = spec.function_group` и
  `time_base_segment = manifest.time_base_segment`, когда
  `manifest.time_base_process` непуст (парсер уже подставляет
  `/nexigen-timebase-<suite_id>`); в `ExecutionManager::build_argv`
  (`src/exec/control/execution_manager.cpp`) добавлять
  `--settings <settings_snapshot_dir>` после существующих `--app-name` и
  `--app-id`, если поле непустое. Проверка: тесты `tests/exec/app_suite_test.cpp`
  и `tests/exec/execution_manager_test.cpp` — suite-запуск без `--settings` в
  `args` получает его в argv после аргументов манифеста; старый манифест с
  собственным `--settings` получает приоритет последнего значения; одиночный
  `ExecutionManager::start` без новых полей argv не меняет.

- [x] 2.2 Переписать `write_suite_settings` в
  `src/exec/control/execution_manager.cpp`: собирать пути
  `AppSettingsPaths` для `logging.json`, `metrics.json`, `tracing.json`,
  `chrono.json`, `supervision.json`; загружать их через
  `app::load_app_settings(paths, settings, false)` (без env-overlay процесса
  EM); накладывать только EM-поля (`log_root_directory`, sink-пути attempt,
  effective `log_level`, а при непустом `options.time_base_segment` —
  `settings.chrono.segment_name = options.time_base_segment` с сохранением
  `required_domains`/`stale_after_ns`/`holdover_ns` из источника); писать
  атомарно все шесть файлов, включая `chrono.json` из
  `to_json(settings.chrono)` и `supervision.json` с
  `function_group = options.function_group` (пустое — исходное значение) и
  сохранёнными channel-override, а также `application.json` с
  `background_cpus`. Проверка: тесты в `tests/exec/app_suite_test.cpp` —
  после запуска существуют все шесть валидных JSON; `sink.path` и
  `log_root_directory` указывают на текущий attempt; значения `chrono.json`
  из источника сохраняются, а при `time_base.segment` из suite-манифеста
  `segment_name` в снимке равен ему при сохранённых domains/timeouts;
  `supervision.json` содержит группу и override; `NEXIGEN_LOG_LEVEL`/другие
  переменные окружения супервизора EM не меняют снимок;
  нечитаемый/невалидный source-файл по-прежнему валит запуск с
  `SystemError`/`InvalidArgument`.

- [x] 2.3 Убрать двойную доставку `log_level`: удалить
  `SupervisorContext::log_level` и `setenv("NEXIGEN_LOG_LEVEL", ...)` из
  `src/exec/control/execution_manager_launch.cpp`; effective suite/app
  `log_level` остаётся только в snapshot `logging.json`. Сохранить явный
  `NEXIGEN_LOG_LEVEL` из `startup_configs[].env` как узкий child-override.
  Проверка: обновить тесты в `tests/exec/app_suite_test.cpp` — manifest
  `log_level` определяет `initial_log_level` в снимке, автоматического
  `NEXIGEN_LOG_LEVEL` в окружении ребёнка больше нет, явный env в
  `startup_configs[].env` перекрывает snapshot при загрузке приложения,
  отсутствие `log_level` сохраняет merged settings level.

## 3. Documentation, examples, and API docs

- [x] 3.1 Обновить `docs/exec-suite.md` и `README.md`: полный шестифайловый
  snapshot, всегда добавляемый EM `--settings`, удаление ручного `--settings`
  из манифеста, порядок разрешения `defaults -> snapshot -> narrow env -> CLI`,
  отсутствие авто-`NEXIGEN_LOG_LEVEL`, узкий список env-override, генерация
  `chrono.json` (включая `segment_name` из `time_base.segment` и
  клиентские domains/timeouts) и `supervision.json`, изоляция от окружения EM
  и одиночный `--settings` для standalone. Проверка: сверить текст с кодом и
  прогнать `python3 cmake/check_architecture_docs.py` (или актуальную
  docs-проверку репозитория).

- [x] 3.2 Обновить `docs/application-rus.md` и `docs/application.md`:
  шесть settings-файлов, порядок разрешения настроек, поведение
  no-`--settings` с env-override, six-file mapping, включение supervision по
  `supervision.function_group` из снимка с env-fallback и приоритет группы.
  Проверка: сверить упоминания `four`/`--settings`/`NEXIGEN_FUNCTION_GROUP`
  grep'ом и прогнать docs-проверку.

- [x] 3.3 Обновить `docs/exec-manifest-rus.md` и `docs/exec-manifest.md`:
  описать `settings_path` как источник для собираемого EM снимка, поля
  `log_level`/`background_cpu_affinity`, передачу `time_base.segment` в
  `chrono.json` приложений, отсутствие необходимости дублировать `--settings`
  в `args`, и что `settings_digests` проверяют исходные файлы до сборки снимка.
  Проверка: grep по `--settings`/`settings_path` не находит устаревших
  инструкций; docs-проверка зелёная.

- [x] 3.4 Обновить `docs/architecture.md`: описание потока settings от
  `SuiteManifest` до `instance/settings/` и приложения, при изменении
  архитектурной схемы обновить соответствующие Mermaid-диаграммы (включая
  схему вокруг `settings/application.json` и загрузки настроек). Проверка:
  `python3 cmake/check_architecture_docs.py` проходит, Mermaid-блоки
  синтаксически корректны и отражают шесть файлов и `--settings`.

- [x] 3.5 Убрать ручной `--settings ...` из примеров и скриптов, которые
  запускают приложение через suite snapshot:
  `examples/suite/run_suite_demo.sh`,
  `examples/suite/run_suite_demo_deployed.sh`,
  `examples/integration/suite_2_apps/run_suite_2_apps.sh`,
  `examples/integration/simulation_suite/run_simulation_suite.sh` (и
  аналогичные manifest heredoc'и). Проверка: `bash -n` для изменённых
  скриптов и grep не находит обязательного ручного `--settings` в
  suite-манифестах; примеры/тесты suite по-прежнему поднимают процесс и
  приложение получает сгенерированный снимок.

- [x] 3.6 Обновить Doxygen-комментарии (`/// @brief`, `@param`, `@return`,
  `@tparam`) во всех затронутых заголовочных файлах `include/`: как минимум
  `include/nexigen/app/app_settings.hpp`,
  `include/nexigen/app/command_line.hpp`,
  `include/nexigen/app/supervision_channels.hpp`,
  `include/nexigen/app/supervision_settings.hpp`,
  `include/nexigen/{logging,metrics,tracing,chrono}/settings.hpp`,
  `include/nexigen/exec/control/start_options.hpp`. Проверка: ревью diff'а
  заголовков и успешная сборка/статические docs-гейты.

## 4. Integration verification

- [x] 4.1 Отформатировать изменённые C++ файлы (`clang-format -i`) и
  прогнать быстрый статический цикл: `python3 cmake/check_layering.py`,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci`. Проверка:
  все гейты зелёные до запуска тяжёлых сборок; последовательность запусков
  соблюдена (один тяжёлый job за раз, `-j 64`).

- [x] 4.2 Собрать и добиться 100% прохождения unit-тестов под Debug, Release
  (`-O3 -march=native -flto` с latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`) и AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) последовательно, без параллельных тяжёлых
  сборок; использовать `scripts/build.sh` / `scripts/run-test-matrix.sh -j 64`
  по канонической матрице. Проверка: все четыре конфигурации (включая COM и
  COM-free, где применимо) собираются, 100% тестов проходят, latency-гейты
  Release зелёные.

- [x] 4.3 Прогнать покрытие в обоих деревьях последовательно:
  `scripts/validate.sh --tier coverage` и
  `scripts/validate.sh --tier coverage-com`. Проверка: целевые тесты
  `app`/`exec` выполняются, per-module coverage floors не снижены, гейты
  зелёные.

- [x] 4.4 После изменения кода выполнить `graphify update .`. Проверка:
  обновление графа завершилось успешно; ожидаемый большой diff
  `graphify-out/graph.json` не считать churn.

## Workflow follow-up

- После ревью и зелёных проверок архивировать change и проверить
  архивированный результат.

Archive fact amendment: see `amendment.md`.
