# TODO

## Исторические наблюдения baseline-прогонов (2026-12-25, superseded)

Наблюдения о покрытии, `tsan-com` и флейках матрицы от 2026-12-25 (при
проверке tooling-only смены `platform-contracts-compatibility`, см.
`CHANGELOG.md`) исторические и больше не являются текущими baseline-провалами:
они перекрыты текущей all-PASS последовательной матрицей и валидацией
покрытия. Канонические данные: `docs/agents/quality-gates.md` (generated
quality summary) и `build-matrix/test-matrix-summary.tsv` (все восемь ячеек
Debug/Release/TSan/ASan x COM/COM-free — PASS).

- [x] Покрытие/`tsan-com`/флейки матрицы (2026-12-25) — историческое наблюдение,
  superseded текущими PASS-прогонами; см. `docs/agents/quality-gates.md` и
  `build-matrix/test-matrix-summary.tsv`.

## Остаточные риски после ADR 0131/0132 и ADR 0133

- [x] Освежить `quality/release-bar.tsv` по актуальному протоколу
  `quality/header-cost.tsv` (выполнено 2026-12-30, ADR 0137):
  `python3 cmake/release_bar.py --root . --skip-heavy` против
  `build-release-com` дал 8 PASS / 0 FAIL / 4 SKIP и
  `header-cost PASS 48 header(s): median 472 ms, p95 2898 ms, worst spread
  19.2% on sm/sm_manifest.hpp` (< 5 000 ms hard bound); компиляторно-независимый
  `measurement_calibration_test` проверяет схему 12 гейтов и 48 headers
  sample count, не проверяя тайминги.
- [x] Разобрать превышения report-only бюджетов `quality/test-cycle-budget.tsv`
  (выполнено 2026-12-30, ADR 0138): снят лишний `nexigen-heavy-com` lock с
  изолированного `nexigen_packaging_tests` (3× Debug COM/COM-free soak чисто),
  асимметричный контент-контеншн закрыт CTest scheduling (`PROCESSORS`,
  `PROCESSOR_AFFINITY` для CAN client, bounded stub-build), диагностирована и
  исправлена гонка `asan-com` `nexigen_can_client_tests`; финальные размеры
  matrix wall sum 1 249 s: `debug-nocom` 57/66, `debug-com` 234/270,
  `release-nocom` 55/64, `release-com` 227/262, `tsan-nocom` 78/90,
  `tsan-com` 268/309, `asan-nocom` 59/68, `asan-com` 271/312, `coverage`
  160.21/185, `coverage-com` 396.13/456 — 10/10 `within`, ceilings остаются
  report-only (предупреждение, не гейт).
- [x] Закрыть 12-ю строку `cmake/module-namespace-exceptions.tsv`
  (`com/pubsub/error.hpp → iox2`, ADR 0131): удалена в `com-transport-backend-seam`
  (ADR 0136), `error.hpp` стал pure vocabulary, а 27 error mappings перенесены
  в приватный backend; гейт сообщает 11 исключений.

## Слои модулей — follow-up после `layering-contracts`

Решение и гейт: [docs/adr/0015-module-layering.md](docs/adr/0015-module-layering.md),
`cmake/check_layering.py`, `cmake/layering.tsv`.
Каждый пункт — отдельная openspec-смена; ссылается на ADR 0015.

- [x] `contracts-com-split` — `contracts` сделан core-only и ранг 1 (18
  заголовков и 68 рёбер на дату закрытия, link только `nexigen_core`, без `com`), `ApplicationStateReporter`
  перенесён в COM-gated `sm` (`include/nexigen/sm/application_state_reporter.hpp`,
  namespace `nexigen::sm`), `application_state_service` остался в
  `contracts/app_state.hpp`; ребро `contracts -> com` удалено, добавлено
  `app -> sm` (68 рёбер), shim не добавлялся. Закрыто 2026-12-16
  ([ADR 0045](docs/adr/0045-contracts-core-only.md)).
- [x] `decompose-exec` — разбить `exec` на подобласти manifest/layout,
  supervision и state control (`nexigen_exec` — INTERFACE-зонтик над
  `nexigen_exec_manifest`/`nexigen_exec_state_control`/`nexigen_exec_supervision`,
  63 заголовка и 68 рёбер на дату закрытия); `ExecutionStateTracker` вынесен из заголовка,
  `suite_manifest.cpp` и `execution_manager.cpp` разделены по фазам;
  `telemetry_core.hpp` стал декларационной поверхностью (замыкание 7 вместо
  125) с `app/detail/telemetry_core_impl.hpp` и явными инстанциациями;
  надзор приложения вынесен в отдельный detail-заголовок (позже объединён в `app/detail/application_impl_state.hpp`, ADR 0077);
  четыре definitions-support заголовка в packaging allowlist. Закрыто
  2026-12-16 ([ADR 0046](docs/adr/0046-decompose-exec.md)). Дашборд `nexigen-hub` снят с плана вместе с модулем (ADR 0133);
  P3-42 закрыт
  2026-12-16, P3-30 закрыт 2026-12-18
  ([ADR 0052](docs/adr/0052-hub-http-server-decompose.md)), P3-40 и
  `latency-budget` закрыты и заархивированы
  ([ADR 0039](docs/adr/0039-latency-budget.md)).
- [x] Остальные четыре follow-up'а закрыты: `split-core-runtime` (`core` вышел в
  ранг 0 без рантайма, `include/nexigen/runtime/`; архив 2026-12-12,
  [ADR 0024](docs/adr/0024-core-runtime-module.md)), `per-module-cmake` (17
  `src/<module>/CMakeLists.txt` с явными link-рёбрами и 28 целей в 18 модулях
  на дату закрытия; сейчас `cmake/check_link_graph.py` держит 32 цели в 19
  модулях; архив `2026-12-12-module-surface`,
  [ADR 0019](docs/adr/0019-module-surface.md)), `application-slimming` (явные
  `template class Application<...>` в `src/app/`; архив
  `2026-12-13-split-application`,
  [ADR 0018](docs/adr/0018-application-compile-surface.md)), удаление
  форвардинг-shim'ов (0 shim'ов, `quality/shim-budget.tsv` в нуле; архив
  `2026-12-13-shim-removal`). Ранг держит `cmake/check_layering.py`.
- [x] `wire-schema` — `recorder/schema_layout.hpp` вынесен в
  `wire::schema` (`include/nexigen/wire/schema/schema_layout.hpp`), рёбра
  `hw -> recorder` и `synchro -> recorder` удалены, добавлено `synchro -> wire`.
  Закрыто 2026-12-15 (`wire-schema`, [ADR 0043](docs/adr/0043-wire-schema-layout.md));
  см. `.scratch/wire-module-followups/issues/01-recorder-schema-layout-wire-schema.md`.
- [x] `can-client-to-tools` — `can_client`, `can_tool_options` и
  `eds_binding` перенесены в tool-only `tools/can-support` (namespace
  `nexigen::tools::can`, цель `nexigen_can_tool_support`), ребро `hw -> app`
  удалено, `hw` опущен до ранга 3 (69 -> 68 рёбер). Закрыто 2026-12-15
  ([ADR 0044](docs/adr/0044-can-tool-support.md)); см.
  `.scratch/wire-module-followups/issues/02-can-client-options-eds-to-tools.md`.
- [x] `promote-core-shared-utilities` — публичные `core/json_field.hpp`,
  `core/fault_injection.hpp`, `core/int128.hpp` вместо `core/detail`-включений,
  после чего удалить `core-detail-count` строки из `cmake/layering-baseline.tsv`.
  См. [ADR 0015](docs/adr/0015-module-layering.md).
  Закрыто 2026-12-13 (`gate-stale-layering-rows`): 16 строк разрешали 73
  включения, фактических — 0; строки удалены, baseline содержит только заголовок,
  а гейт теперь отвергает строку с нулевым счётом как устаревшую.

## JSON — module-wide out-of-line program (ADR 0032, ADR 0033, ADR 0034, ADR 0035)

Числа волн ниже — исторические снимки на даты закрытия; актуальные ceilings и
список оставшихся carriers — в `Optional`-пункте в конце раздела.

`json-out-of-line-core` (ADR 0031) moved the two core vocabulary pairs and
lowered `json_reach_share` to 67.2 %. `json-out-of-line-modules` (ADR 0032)
converted **wave 1** (`exec`, `chrono`, `canopen`: 68 direct carriers plus 3
headers that reached the parser only through a project header) and re-measured: **222 → 155 direct carriers**, share
**67.2 % → 50.9 %**. `json-out-of-line-wave-2` (ADR 0033) converted
**wave 2** (`tracing`, `metrics`, `synchro`, `app`: 65 direct carriers, plus
`metrics/null_metric_sink.hpp` transitively) and measured **155 → 90 direct
carriers**, share **50.9 % → 41.8 %**. `json-out-of-line-wave-3` (ADR 0034)
converted **wave 3** (`hw`, `recorder`, `logging`, `hub`, `phm`, `contracts`:
59 direct carriers, one keeper) and made `contracts` a compiled module;
measured **90 → 31 direct carriers**, share **41.8 % → 20.9 %**.
`json-out-of-line-wave-4` (ADR 0035) converted **wave 4** (`core`, `sm`,
`runtime`, `diagnostics`: 14 direct carriers, 6 keepers) and measured
**31 → 17 direct carriers**, share **20.9 % → 10.9 %**. Every wave is
its own change: declare with
`<nlohmann/json_fwd.hpp>` (and `core/enum_engine.hpp` for names), compile the
definition in `src/<module>/**/*_json.cpp`, replace `enum_traits.hpp` in the
header, add the header to `cmake/json-free-headers.txt` (when its dependency
closure is parser-free), and lower both ceilings in the same commit. Template
pairs stay inline.

- [x] Wave 2 — `tracing`, `metrics`, `synchro`, `app` (65 convertible pairs):
  measured direct carriers **90**, share **41.8 %** (238 / 570). 22 converted
  headers still reach a later-wave carrier and are recorded in ADR 0033.
- [x] Wave 3 — `hw`, `recorder`, `logging`, `hub`, `phm`, `contracts` (59
  convertible pairs, `logging/log_daemon_config.hpp` keeps the parser):
  measured direct carriers **31**, share **20.9 %** (119 / 570);
  `contracts` is compiled with a 100.0 % non-COM / 99.2 % COM coverage row.
  Crosses the 40 % direction.
- [x] Wave 4 — `core`, `sm`, `runtime`, `diagnostics` (14 convertible pairs):
  measured direct carriers **17**, share **10.9 %** (62 / 570), the pair
  programme's floor. The six keepers are `core/enum_traits`, `core/json_field`,
  `core/pch`, `core/settings_io`, `runtime/thread_spec_settings_json` and
  `runtime/worker_thread_json`; the other 11 carriers are the `tracing` (4),
  `app` (2), `metrics` (2), `chrono` (1), `exec` (1) and `logging` (1)
  stragglers listed in ADR 0035. The budget's ceilings and targets both read
  10.9 % / 17, so the gate enforces no regression.
- **Parser program closed with its target met (2026-12-13).**
  `json_reach_share` is **10.4 %** against the 10.9 % upper-bound target, so
  the row carries no date (change `close-json-reach-target`) and the
  shrink-only 10.4 % ceiling enforces it. `json_direct_carriers` is at 17/17
  and also carries no date. The earlier deferral note in `close-hygiene`
  misread the lower-is-better metric; the remaining parser work stays
  optional.
- [ ] **Optional** — parser program (a future proposal only if a consumer's
  build cost demands it): remove the remaining **6** direct carriers —
  `chrono/composite_sink.hpp`, `core/enum_traits.hpp`, `core/json_field.hpp`,
  `core/settings_io.hpp`, `exec/instance/instance_file_io.hpp` and
  `runtime/thread_management_json.hpp` — plus the reachable
  `core/integrity/verified_file.hpp` path. Current `quality/build-budget.tsv`
  ceilings are `json_direct_carriers` **6** and `json_reach_share` **1.5 %**
  (**7 / 480**); the 40 % milestone is already met and the pair programme is
  complete.
- Воспроизведение чисел волн:
  `python3 cmake/audit_json_carriers.py --root .` (baseline, keep list и
  ladder); гейт — `cmake/check_build_budget.py`.


## Анализ кода (2026-11-03)

Детали, координаты файлов и строки: [docs/code-analysis-2026-11-03.md](docs/code-analysis-2026-11-03.md).
Статус-волна 2026-11-04: группы дублирования из анализа закрыты сменами `dedup-sink-plumbing` (P3-34) и `dedup-affinity-core` (P3-32 — история пересмотра решения в entry). P3-30 (`HttpServer::Impl`) закрыт 2026-12-18 (ADR 0052), P3-31 (supervisors) закрыт позже — см. entry; из раздела остаётся только P3-38(b) (строка ниже).

### P0 — критические (дефекты, ломающие контракт)

- [x] P0-1. Logging: flush-гонка SPSC — убрать push из flush-потока в `Producer::flush_drop_summaries()` (`producer.hpp:243–256`, `async_logger.hpp:199`), восстановить инвариант «слот трогает только владелец»; добавить многопоточный тест flush. Дропы отдавать владельцам/воркеру, не пушить в чужие кольца. *(готово: воркер синтезирует сводку при ответе на flush-барьер и отдаёт её прямо в sink; штамп берётся worker-side через `Timestamp::now()` — TSan-чисто; см. `openspec/changes/archive/2026-11-03-fix-p0-critical-defects`)*
- [x] P0-2. Runner: handshake-до-exec — писать `setup_status = 0` после успешного `execvp` (`runner.cpp:605–616`); при неудачном exec докладывать ошибку до перенаправления stdout в файл. Тест: запуск несуществующего бинарника → видимый сбой, без публикации resource.json. *(готово: EOF после exec = успех, 4-байтный код только при неудаче; тесты CLI и неxecutable/несуществующего бинарника добавлены; см. openspec-смену `archive/2026-11-03-fix-p0-critical-defects`)*
- [x] P0-3. Hub: path-containment — realpath-проверка, что `artifacts_path` из suite.json и производные пути чтения лежат под run-root (`discovery.cpp:388–397, 474–497`); тест на escape-путь. *(готово: `contained()` на базе `canonical_path()` + slash-border проверка применяется к artifacts_path, instance_dir и производным; escape-тесты добавлены; см. openspec-смену `archive/2026-11-03-fix-p0-critical-defects`)*

### P1 — высокие/средние (гонки и корректность процессов)

- [x] P1-4. Logging: `bump()` — атомарный RMW (`fetch_add`) вместо `store(load+1)` (`producer.hpp:235–237`); параллельный сброс счётчиков из flush-потока (#1). *(готово в `archive/2026-11-03-fix-p0-critical-defects`: `fetch_add(relaxed)` + контракт комментария в `shard_pool.hpp`; TSan-тест «concurrent bump during consumer reset»)*
- [x] P1-5. Runner: identity-проверка супервизора перед kill — сверять `start_time_mono_ns` из resource.json (`runner.cpp:854–925, 946`), защита от PID-recycling. *(готово: якорь `proc_start_ticks` из `/proc/<pid>/stat` (raw-сравнение, без clock-математики) в resource.json и suite.json; гейт в `stop`/`status`/idempotent-ветке; legacy-файлы сохраняют прежнее поведение; TSan/ASan/DD «recycled_pid_identity»; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-6. Runner: обработка ECHILD в `waitpid` — не выходить как «успех» со старым status при ECHILD/ошибках ≠ EINTR (`runner.cpp:287–293, 260–268`). *(готово: `SuperviseResult::status_valid`, «unknown»-запись exit.json без чужого кода; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-7. Logging: `SpscShardRing/Pool` — довести до спецификации (seq-счётчики из design, рецикл слотов: `register_thread` не сканирует Free-слоты, `release_shard` мёртвый) или удалить из дерева до подключения (`spsc_shard_ring.hpp:51–81`, `spsc_shard_pool.hpp`). *(готово: удалены оба заголовка + тест-сюиты; спеки `logging/spsc-shard-*` REMOVE-дельтой — закрывает и P3-27 по этим capability; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-8. Metrics: `MetricProvider::get_meter` — под `harvest_mutex_` (`provider.cpp:174–223`); concurrency-тест get_meter × harvester. *(готово: lookup/create/publish в одном critical-секции; тест `get_meter_harvest_race` (4 creator × collect_now) TSan-чисто; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-9. Logging: атомарная замена конфига `SpamProtection::set_config` (`spam_protection.hpp:41`, `producer.hpp:306–309`) или подписать реальную семантику вместо «wait-free reconfiguration». *(готово: field-atomic конфиг (7 relaxed-мометек), контракт «race-free, per-field» в спеке; тест `spam_config_race`; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-10. Core/logging: семантика при исчерпании TLS-кэша 4 пулов — проверить/исправить silent-дроп при >4 пулов на поток (`shard_pool.hpp:140–181`); править комментарий «keeps producing». *(готово: TLS-кэш 4→8, overflow — counted `slot_exhausted` drop БЕЗ глобального burn на emit; тест `shard_pool_tls_cache`; спек-сценарий в multi-producer; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-11. Tracing: `static_assert(MaxThreads <= 127)` к усечению слота int32→int8 (`tracer_provider.hpp:271–273`). *(готово: static_assert в provider scope)*
- [x] P1-12. Chrono: guard на повторный `start(Logger&)` в `ChronoProvider` (повторный вызов = гонка на `log_binding_`). *(готово: `Conflict` при работающем воркере; тест double-start с вторым logger)*
- [x] P1-13. Hub: IPv6 — поддержка AF_INET6 в bind или честная ошибка при `::1`; исправить парсер хоста в CLI (`rfind(':')` усекает `::1` до `::`) — `tools/nexigen-hub/main.cpp:115–124`. *(готово: `[addr]:port`-форма и ≤1-colon bare; `::` dual-stack (V6ONLY=0), конкретный v6 — V6ONLY=1;_loopback-классификация без усечения; тесты `http_v6` + CLI; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-14. Runner: повторный waitpid при неуспешном старте (transient zombie, `runner.cpp:806–810`, `app_suite.cpp:1427–1431`); проверить NUL в значениях env на CLI-пути (`runner.cpp:103–109`). *(готово: `reap_failed_supervisor()` — bounded WNOHANG dump в обоих лончерах; env-NUL в value валидируется; zombie-free probe в тестах; см. openspec-смену `archive/2026-11-03-fix-p1-races-process-correctness`)*
- [x] P1-15. Тесты на найденные гонки/процессы: многопоточный flush, деструкция-во-время-работы, get_meter × harvester, PID-recycling, path-escape, TLS>4 пулов. *(готово: flush race (P0-смена TSan-тест), `shutdown_drain_race` (деструкция под нагрузком, conservation), `get_meter_harvest_race`, `recycled_pid_identity`, path-escape (P0-смена), `shard_pool_tls_cache` (>8 пулов); полная матрица Debug 35/35, Release 34/35 (единственный fail — средовой strict-latency гейт; бейс-ли HEAD тоже ~130 ns → не регресс кода), TSan 0 отчётов по 6 suite, ASan 15/15, Clang `-Werror` чисто)*
- [x] P1-16. Chrono: `probe_tsc_synchronized()` (`time_base_host_domain.cpp`) читал счётчик и `CLOCK_MONOTONIC_RAW` без защиты от вытеснения — один вытесненный сэмпл на любом из CPU давал spread > 50 µs, проба объявляла когерентный TSC рассинхронизированным, и `nexigen-chronod` навсегда публиковал `Degraded`; флейк `nexigen_chronod_smoke` (1 из 300 под `ctest -j16`, инстр. замер: `cpu=53 offset=54960 ref=3967 spread=50993`). Там же проба оставляла поток пришпиленным к последнему CPU, затирая affinity демона. *(готово: сэмпл = `now → __rdtsc() → now` с midpoint и собственным span, tightest-of-16 (ранний выход на span ≤ 5 µs), тот же приём для двух концов оценки масштаба; `AffinityScope` восстанавливает маску на всех выходах; допуск 50 µs не менялся; тесты `tsc_probe_jitter`/`tsc_probe_skew` через однократный/постоянный `FaultPoint::Chrono_tsc_probe_stall` + проверка сохранения affinity в `host_domain_production`; smoke-loop 300/300 под нагрузкой, полный `ctest -j64` 51/51 трижды; см. openspec-смену `fix-tsc-probe-jitter`)*

### P2 — низкие (сборка, вывод, дрейф API)

- [x] P2-16. CMake: починить LTO (фактический no-op на INTERFACE-цели `nexigen_options`, `Optimizations.cmake:35–42`) — переменная `CMAKE_INTERPROCEDURAL_OPTIMIZATION` или property на реальные цели. *(готово: `CMAKE_INTERPROCEDURAL_OPTIMIZATION` из `nexigen_set_optimizations` с `PARENT_SCOPE` до создания целей — 105 `-flto` правил в Release-билде, свежий LTO-билд собирается и проходит тесты; см. openspec-смену `archive/2026-11-03-fix-p2-observability-and-writers`)*
- [x] P2-17. Вывод «0x» + десятичное: `std::format("{:x}")` для core_mask в трёх модулях (`chrono_provider.cpp:85–86`, `snapshot_format.cpp:462`, `record_format.cpp:470`). *(готово: hex-render через `std::format("{:#x}")` — нашёлся и второй сайт у самой config в chrono (закрыт); тесты `0xa`/64-bit в трёх suite)*
- [x] P2-18. Счётчики тихих дропов батчей при переполнении JSON-скратча (метрики 16 КБ, трейс 8 КБ) — сделать потери наблюдаемыми (`json_file_metric_sink.hpp:192–195`, `sink_format.cpp:207–211`). *(готово: `discarded_batches_`/`discarded_lines_` + to_string; overflow-тесты в metrics/tracing (9216-байтный view на 8K скратче); дельта-спеки metric-sinks + trace-sinks)*
- [x] P2-19. Дрейф LoggerOptions↔Engine: подключить или удалить неиспользуемые поля (`max_producer_threads`, `spsc_ring_buffer_capacity`, dead-поля spam-конфига); `to_string` не печатает `flush_cpu_affinity`. *(готово с уточнением: `max_producer_threads`/`spsc_ring_buffer_capacity`/`message_capacity` УЖЕ подключены через `check_capacity` в File/ConsoleLogger — трассировка к анализу поправлена; удалены 3 мёртвых quota-поля spam-конфига (BREAKING, дельта logger-options); `flush_cpu_affinity` рендерится в to_string)*
- [x] P2-20. Gauge/StateGauge: недостающие обновления при `set` (check-then-act), честная семантика «seqlock-retry» вместо «wait-free», string_view на thread_local-буфер (`gauge.hpp:74–79`, `state_gauge.hpp`). *(готово: `set` = shard-0 reassign без CAS (горячий `add` нетронут), race-тест set-vs-add под TSan; StateGauge-комментарии честные; `read()` документирует thread_local-буфер)*
- [x] P2-21. CMake: tests=ON + tools=OFF должны конфигурироваться (`tests/CMakeLists.txt:105–108, 116–119`). *(готово: CLI-тесты `nexigen-run`/`nexigen-hub` охраняются `if(NEXIGEN_BUILD_TOOLS)` — конфигурация без тулов собирается и проходит 11/11)*
- [x] P2-22. Унификация ошибки Composite-флаша: CompositeLogger возвращает последнюю, CompositeTraceSink — первую (`composite_logger.hpp:187–198`, `composite_trace_sink.hpp:154–158`). *(готово: CompositeLogger::flush возвращает ПЕРВУЮ ошибку — паритет с контрактом trace-sinks (спека прямо фиксирует «first error»); тест на трёхчленном композите)*
- [x] P2-23. App: guard на повторный `SignalWatcher::start`; вынести helper в `Infrastructure::initialize` (fail-идиома ×4, `infrastructure.hpp`). Заодно SIGPIPE на handshake-pipe (`runner.cpp:605–608`). *(готово: watcher-guard `Conflict` (fd-подсчёт в тесте), `emplace_checked` вместо ×4 fail-идиомы, `write_all_no_sigpipe` на 4 handshake-сайтов runner+suite)*
- [x] P2-24. Тесты: глобальное имя сегмента `/nexigen-timebase` — app-фикстура публикует production-дефолт (`tests/app/app_test_support.hpp:601`), а `test_session_requires_time_base` (`tests/tracing/trace_daemon_test.cpp:576`) ждёт, что базы нет, поэтому при параллельном `ctest` старт успешно цепляется к чужой базе и `NX_CHECK(!started.has_value())` падает (замечено при `ctest -j64`, `trace_daemon_test.cpp:582`). Любой другой тест, цепляющийся к дефолтному имени, тоже может получить чужой блок. Рекомендация: pid-уникальные имена в фикстурах (как в `tests/support/test_time_base.hpp`) и явное несуществующее имя в конфиге для проверки «нет базы». *(готово: `TraceDaemonConfig::time_base_segment_name` (по умолчанию `/nexigen-timebase`) используется сессией демона; `requires_time_base` задаёт pid-уникальное несуществующее имя, поэтому параллельный `ctest -j64` больше не цепляется к чужой базе. App-фикстура публикует pid-уникальный `/nexigen-timebase-<pid>`, а app-тесты берут настройки через `test_settings()`; добавлен позитивный тест attach по кастомному имени (`configured_time_base`). Полный `ctest -j64` зелёный.)*
- [x] P2-25. Примеры: settings пишутся в cwd при старте (`nexigen-*-settings/*.json`); два одновременных инстанса одного примера затирают друг друга — воспроизведено 20-ю параллельными `ex_generator` в одном каталоге: 18/20 `SettingsDiagnostic(source=local, message=malformed JSON)` → `Infrastructure::initialize failed: InvalidArgument`. `ctest` даёт каждому тесту свой каталог, так что это бьёт при наложении прогонов (два `ctest` на одном дереве, ручной запуск во время `ctest`) или после падения с обрезанным файлом. Рекомендация: писать через temp+rename и/или уникализировать каталог настроек. *(готово: `ex_generator`, `ex_receiver`, `ex_suite_app`, `ex_app_cli_settings` и `simulation_suite` (`sim_common.hpp`) пишут каждый settings-файл в pid-уникальный temp и заменяют цель через `rename`; 20 параллельных `ex_generator`, `ex_app_cli_settings` и `ex_sim_generator` оставляют только валидный JSON. Остаточные `SystemError` при 20 инстансах — это исчерпание iceoryx2-ресурсов, закрытое для CTest в P2-26.)*
- [x] P2-26. Полный прогон `ctest -j64` в COM-деревьях (`build-*-com`) даёт 6–12 падений на 101 тест: `Infrastructure::initialize failed: SystemError`, `mlockall failed: Cannot allocate memory / Operation not permitted`, латентностные гейты (`tests/diagnostics/diagnostics_test.cpp:870`, `cal_start_stop <= 20.0`). Последовательно всё зелёное (Release 101/101, ASan 70/70, TSan 70/70), CI гоняет `ctest` без `-j`, так что это не блокер. Нужно найти исчерпываемый ресурс (iceoryx2-узлы/сегменты, RLIMIT) и либо задокументировать безопасный параллелизм тестов, либо развести тяжёлые COM-тесты по ресурсам. *(готово: тяжёлые COM/iceoryx2-тесты получили `RESOURCE_LOCK` + `RUN_SERIAL`; тесты со строгими латентностными гейтами (`logging`, `metrics`, `tracing`, `diagnostics`, `com latency`, `tracing_com`) тоже гоняются в одиночку, иначе параллельная нагрузка ломает ns-гейты; `nexigen_hub_cli_tests` сериализован, а ожидание старта увеличено с 5 до 15 с; `test_stopwatch_laps` больше не зависит от растяжения спин-цикла под нагрузкой. Полный `ctest -j64`: `build-com` (Debug) 126/126, `build-asan-com` 145/145, `build-tsan-com` 145/145, `build-release-com` 126/126 (TSan и Release — по два прогона подряд; `can_vcan_smoke` штатно skipped).)*

### P3 — рефакторинг и гигиена

- [x] P3-24. Единый `<nexigen/core/fixed_writer.hpp>` вместо трёх реализаций JSON-писателя (logging/metrics/tracing) — закроет и класс «0x»-багов. *(готово: `nexigen::core::FixedWriter` (НЕ core::detail — страховка от двусмысленного `detail` в тест-TU) + 3 шим-заголовка; 2 cargo-TU удалены)*
- [x] P3-25. Три копии `read_settings_file`/`parse_u64`/`add_diagnostic` (logging/metrics/tracing) — свести в общий вспомогательный модуль. *(готово: `nexigen::core::settings_io` (read_text_file/parse_u64/unsigned_value/add_diagnostic), импорты в anonymous namespace каждого TU)*
- [x] P3-26. `.gitignore`: добавить `build-*/` (asan/tsan/release/coverage лежат незатреканными в корне). *(готово: `build-*/` + `.nexigen-run/`; git check-ignore подтверждает)*
- [x] P3-27. Синхронизировать спецификацию с кодом: `openspec/specs/logging/spsc-shard-ring/spec.md` обещает seq-счётчики; править вводящие в заблуждение комментарии (shard_pool «keeps producing», state_gauge «readers are wait-free»). *(готово: spsc-shard спеки retired в P1-смене; комментарий «keeps producing» у shard_pool переписан в P1-10, «readers are wait-free» у StateGauge — в P2-20)*
- [x] P3-28. Мандатный шаблон to_string/to_json/formatter на десятках типов — вынести в общий CRTP/генератор (по желанию). *(готово в openspec-смене `archive/2026-11-03-refactor-serialization-mandate`: generic `nexigen::core::mandate` machinery — ONE constrained `std::formatter<T>` для всей делегат-семейства + constrained generic `nexigen::to_string`; ~59 пер-типовых делегатов удалено (103 → 44 explicit formatter'а; кастомные `format(text, ctx)`-тела с локальным рендером остаются честными; НОВЫЕ enum/struct достигают mandate-поверхности нулевым boilerplate (demo в core_test). discovery-уроки: (1) MandateToString принимает и string, и string_view (пер-enum хелперы — constexpr string_view), (2) CRTP-friend не виден ADL из соседнего namespace → constrained generic free, (3) JSON-пары остаются per-enum — [basic.lookup.argdep] даёт enum'у ОДИН связанный namespace)*
- [x] P3-34. Волна дедупликации пламбинга стоков (анализ 2026-11-03, группы 1–4): composite-тройка → `nexigen::core::sink_pack::Fanout` (chrono/metrics/tracing-композиты стали тонкими наследниками — погружены verbatim-тела); 4 файл-стока (json_file_metric/trace, chrome_trace, json_file_chrono) → `nexigen::core::sink_io` (`open_output`/`write_all` EINTR-loop/`fsync_fd`); settings-третка → расширение `core::settings_io` (read_uint/sink_field/find_sink/read_sink_string/bool/uint, byte-identical диагностик; chronoSettings наконец на core, −139 строк); CLI-хвосты `nexigen-run` → `cli_fail`/`cli_ok`/`suite_target_options_conflict` (13 call-sites, byte-identity; 2 пути остались bespoke по формату вывода). *(готово в openspec-смене `archive/2026-11-04-dedup-sink-plumbing`: ~−570 строк, main-спека `core/sink-plumbing` 6 req/13 scenarios; core-сьюты sink_pack/sink_io 42 checks + АВТОТЕСТ негативной компиляции `nexigen_sink_pack_negative_compile` (CTest, gcc+clang); вербатим-паритет мигрантских тел проверен); деревья: Debug/Release/TSan/ASan 36/36, tidy чисто, coverage 95.3%. Уроки: (1) `requires`-проб не достаёт до static_assert в телах → негатив-компиляцию (recipe-стиль logging_test) поднять в CI-CTest; (2) shims-подстановка и удаление старых определений компилируются только together (конфликт деклараций); (3) в тестах с конечным `operator new`-ареном не аллицировать вектор — static-буферы; (4) epipe-проба под SIGPIPE-маской оставляет pending-сигнал — пожать через `sigtimedwait` перед подъемом маски)*

### Идеи — follow-up кандидаты (после волны 2026-11-04; обе смена dedup-* уже заархивированы)

- [x] P3-29. Мигрировать `include/nexigen/logging/composite_logger.hpp` на `nexigen::core::sink_pack::Fanout` (найден как четвёртая структурная копия фан-аута; каркас уже готов и обслуживает metrics/tracing/chrono-композиты. Отложено по-прежнему: stateful `set_level`-дерево + `initialize`-оркестрация требуют отдельной смены). *(готово в смене `logging-composite-fanout`: `CompositeLogger` публично наследует `core::sink_pack::Fanout` (как metrics/tracing/chrono); удалены остаточные дубли — теневой `size`, `Base`/`using Base::get`, ручной first-failure fold; `flush()` теперь через `sink_pack::combine`; stateful level-дерево, default-конструирование + `initialize` через `get<>()` и диагностика сохранены без изменения поведения; спека `logging/composite-logger` уточнена — non-polymorphic pack вместо «without a base class»)*
- [x] P3-30. Разрезка `src/hub/http_server.cpp` (854 строки; `HttpServer::Impl` — ~756): шина/транспорт (select-loop, accept/read/write) ↔ роутинг (handle_* — чистые функции над model) ↔ SSE-хаб. *(готово в смене `hub-http-server-decompose`: `http_server.cpp` 854 → 398 строк, `Impl` ~756 → 339; сокетно-независимые швы `src/hub/http_router.{hpp,cpp}` (236 строк) и `src/hub/http_sse_hub.{hpp,cpp}` (173 строки) с прямыми тестами `http_routes_test.cpp`/`http_sse_hub_test.cpp` в `nexigen_hub_tests`, низкоуровневые socket/epoll-хелперы в `http_transport`; все функции затронутых файлов CCN ≤ 12, публичные заголовки/рёбра/цели сохранены, покрытие hub 97.5 % (floor 97.0) в обоих coverage-tier; `header_ratio` 1.485 → 1.477; ADR 0052)*
- [x] P3-31. Декомпозиция `run_instance_supervisor` и `run_suite_supervisor` на этапы (child-setup / supervisor handshake / report-loop). *(готово: `f0f4777` разложил `run_instance_supervisor` на `launch_application_child`/`await_exec_handshake`/`finalize_supervision` (`src/exec/execution_manager.cpp`), `27b8fe3` — `run_suite_supervisor` на `initialize_suite_runtime`/`initialize_runtime_apps`/`install_suite_control`/`start_suite_and_report`/`run_suite_loop` (`src/exec/suite_supervisor.cpp`); публичные API и семантика отказов сохранены. Устаревшие пути `src/runner/*` заменены на `src/exec/*` — модуль переименован в `fb62bc5`)*
- [x] P3-32. Унификация `src/{chrono,logging,metrics,tracing}/affinity.cpp` — ОСТОРОЖНО: копия примерная по замыслу (задокументированная изоляция модулей); кандидат — `core::detail::affinity` только если решат смягчить изоляцию. *(готово в смене `dedup-affinity-core`: реализация переехала в `nexigen::core::affinity` (_named_ namespace, НЕ `core::detail` — тот же hazard «second bare `detail::`», что у fixed_writer/settings_io); четыре `src/*/affinity.cpp` удалены (~236 строк), четыре `detail/affinity.hpp` стали forward-only шимом (все `detail::pin_self` call-sites и сьюты не тронуты); на `nexigen_core` INTERFACE добавлены `Threads::Threads` + `_GNU_SOURCE` (установочный конфиг уже экспортировал Threads). РАЗБОР: комментарий про изоляцию запрещал sibling→sibling-зависимости, а не зависимость от общей базы — все модули уже линкуют core; 4 concat-копии были workaround'ом отсутствия core-примитива. Runner-flavor (`apply_runner_affinity(span)`, «validated CPU list») — другой контракт, остаётся в runner)*
- [x] P3-33. `nexigen_hub_cli_tests` «`[::1]` must not warn» *(проверено 2026-11-21: тест стабильно проходит в build-unify и build-com; отдельная смена не нужна).*
- [x] P3-35. Заменить 2-мс polling-цикл `nexigen-recd` на `com::WaitSet` *(готово в смене `recorder-waitset`: один listener на каждый включённый поток + maintenance interval 100 мс; log/metric уже уведомляли companion-сервис, trace-sink получил такой же notifier, event-канал уведомляет сам; `try_wait` дренирует активации, чтобы WaitSet не прокручивался).*
- [x] P3-36. Добавить app id в `EventHeader` *(готово в смене `event-header-app-id`: 4-байтовый `app_id` на offset 64, заголовок 72 байта, `EventChannel::producer(app_id)`, каналы `event.<app>` с fallback на `event.<service>`, схема конверта обновлена).*
- [x] P3-37. Проверить WaitSet-циклы демонов *(готово в смене `daemon-waitset-drain`: `nexigen-logd` и `nexigen-metricsd` теперь вызывают `EventListener::try_wait` перед drain; `nexigen-traced`, `nexigen-sm`, `nexigen-phmd` и `nexigen-recd` уже дренировали активации).*
- [x] P3-38(a). `exec`: the capacity type is renamed to `HostCapacity` (`host_capacity`), factory `query()`, completed in `quality-9-5`; `include/ src/ tests/ tools/` contain no old spelling, the archives stay frozen.
- [x] P3-39. Release bar `quality-9-5`: ratchet thresholds, honest coverage, viewer/fuzz/mutation/static-depth/traceability/vocabulary/build-budget gates and `cmake/release_bar.py`; docs in `docs/agents/quality-gates.md`.
- [ ] P3-38(b). `exec`: the deployment-manifest rename of the manifest document stays in the separate `rename-machine-manifest` change; the vocabulary allowlist deadline is the only coupling.
- [x] P3-40. **Измерение детерминизма: бюджет латентности и джиттера как гейт.** Единственное обещание платформы, которое сейчас ничем не проверяется: релизный бар из десяти гейтов покрывает покрытие, мутацию, tidy, фаззинг, трассируемость, словарь, сборку и supply-chain, но не p99.9 и не джиттер. `benchmarks/` (вход через `benchmarks/recorder/run_common.hpp`) собирает измерения, однако regression-гейта нет, бюджета в `quality/ratchet.tsv` нет, и CI-раннеры шумные — поэтому цифры не публикуются. Что сделать: (a) снять baseline на выделенном хосте (тот же класс, что `nexigen-cgroup`), с привязкой к CPU (`sched_setaffinity`), `CLOCK_MONOTONIC_RAW`, прогревом и N ≥ 10 000 итераций, и записать `quality/latency.tsv` с p50/p99/p99.9/max отдельно по сценариям: тик супервизора (`supervisor_tick`), публикация телеметрии (`com` publish→receive), горячий путь лога (wait-free emit→consumer drain), запись рекордера (capture→segment write), пробуждение WaitSet (`try_wait`→drain); (b) объявить бюджет строками `latency.p999`/`jitter.p999` в `quality/ratchet.tsv` со стартовым флором = измеренному baseline и ADR (по образцу ADR 0010), а не абсолютными числами «из головы»; (c) добавить `cmake/check_latency.py` с регрессионным правилом «провал, если p99.9 хуже бюджета или хуже прошлого прогона более чем на 15% ИЛИ более чем на 2σ по пяти прогонам» — иначе гейт станет генератором флейков; (d) ночной джоб `latency-nightly` на том же закреплённом ранере, с публикацией артефакта и вердиктом в `cmake/release_bar.py` (если артефакта нет — SKIP, и `--strict` его ловит); (e) владелец метрики по ADR-0005 — одна метрика `exec.supervisor.tick_jitter_us` (p99.9) в EM, без дубля счётчиков `com`/`logging`. Учесть прецедент P1-15: средовой strict-latency гейт уже один раз падал на ~130 ns базовой линии из-за окружения — поэтому сравнение только «с собой на том же хосте» и с калибровкой. Критерий: baseline снят и записан в ADR; бюджет в ratchet со стартовым флором; `quality/latency.tsv` генерируется ночным джобом; инъекция искусственной задержки ×2 в один из сценариев валит гейт; 30 дней без ложных красных; задокументировано в `docs/agents/quality-gates.md` и `docs/architecture.md`. **Статус 2026-12-16:** `latency-baseline` закрыт (ADR 0038; пять сценариев в `benchmarks/latency/`, `quality/latency.tsv`, `cmake/check_latency.py`, ночной `latency-nightly`, report-only строка релизного бара). `latency-budget` был заархивирован 2026-12-16 без выполнения задач (0/15): в дереве нет `quality/latency-budget.tsv`, ADR 0039, режима `--budget`/regression в checker, инъекции задержки и метрики `exec.supervisor.tick_jitter_us`; смена восстановлена в активные `openspec/changes/latency-budget/`, а преждевременно синхронизированные budget-требования убраны из main spec. **Статус 2026-12-16 (закрыто):** `latency-budget` выполнен — бюджет в `quality/latency-budget.tsv` (шесть строк, slack 25 %, `budget_ns = ceil(baseline × 1.25)`), `cmake/check_latency.py --budget` с абсолютным правилом и регрессионным окном пяти прогонов (15 % **AND** 2σ, девять prior-прогонов, проверка `method`), `quality/latency-history.tsv` в ночном `latency-nightly` (restore/append/save/upload даже при ошибке), release-bar `latency` FAIL на breach/отсутствие бюджета, инъекция `NEXIGEN_LATENCY_INJECT_NS` в benchmark-harness, метрика `exec.supervisor.tick_jitter_us` (ExplicitBucketHistogram, `us`, p99.9, единственный владелец `exec`/`nexigen_exec_supervision`), ADR 0039 с 30-дневным окном и доказательством инъекции.

- [x] P3-41. **Агрегатное покрытие 95 % достигнуто, `raise-aggregate-coverage` и `quality-9-5` закрыты.** Чистые прогоны 2026-12-13: non-COM `TOTAL` **95.6 %** (27 438 / 28 689), COM `TOTAL` **95.0 %** (39 371 / 41 423 = 95.047 %). Полосы `coverage.total` подняты 94.1 → 95.0 и 94.5 → 95.0, `cmake/check_ratchet.py` принимает 50 гейтов, оба tier'а пере-прогнаны зелёными. Строки пришли из общих модулей, а не из хвоста железа: `exec` 96.2 % (`suite_supervisor` 166 → 21 непокрытых, `execution_manager` 51 → 47), `logging` 96.5 % (`log_frame.cpp` 32/32 → 0, `log_daemon_config.cpp` 47/47 → 0), `hub` 97.1 % (`http_server` 42 → 25), `metrics` 96.4 % (`provider` 26 → 18, `exponential_histogram.hpp` 21 → 9), `recorder` 96.9 %, `chrono` 96.5 %; `hw`/`tools-hw` остаются в датированных buckets (ADR 0013/0014), исключений не добавлено. Строки задачи 5.2 по модулям не все достигнуты (`tools` 93.4/91.4 %, `com` 94.9 %, `app` 96.9/94.8 %); закрывающим критерием был агрегат плюс принудительные полы (решение D4 `close-hygiene`), stretch-цели остаются датированными в ratchet. Findинг: строки app-child после `detail::coverage_flush()` в `execution_manager.cpp` невидимы gcov (libgcov сбрасывает счётчики после dump в форкнутом ребёнке) — оставлены непокрытыми, без исключения. Изменения `shim-removal`, `split-application`, `raise-aggregate-coverage` и `quality-9-5` заархивированы.
- [x] P3-42. **Пере-адмитировать карантинные тесты до 2027-03-31.** `cmake/quarantine.tsv` держит два теста с датой 2027-03-31: `can_fault_seed_smoke` (`hw-team`, флейк сравнения последовательностей 2026-12-13) и `nexigen_state_client_tests` (`exec-team`, утечка detached child-процессов при 1000-прогонном цикле). Что сделать: починить причину (teardown детей / тайминг e2e), затем прогнать 1000 чистых прогонов на тихом хосте (ночной `flake-nightly` уже запускает карантинные тесты с `NEXIGEN_RUN_QUARANTINE=ON`) и удалить/обновить строку в том же коммите, что и фикс; `cmake/check_flake_policy.py` валит просроченную дату и назовёт тест и владельца. **Статус 2026-12-16 (закрыто):** оба теста исправлены по root cause — `nexigen_state_client_tests` получил RAII-фикстуру с уникальными run-dir, остановкой/reap всех запущенных приложений и проверкой отсутствия оставшихся процессов/каталогов; `can_fault_seed_smoke` — `canmon` сбрасывает каждую JSON-строку (`std::fflush`), stdout/stderr разделены (логгер больше не рвёт JSON), артефакты сохраняются на провале, контракт усилен до строгих 100 записей на прогон; записаны 1000/1000 чистых прогонов каждого теста на тихом хосте (state-client Debug COM 53 мин, smoke Debug 3 ч 05 мин); `cmake/quarantine.tsv` содержит только заголовок, flake policy/rate ceiling остаются.
