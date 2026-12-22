# nexigen-cpp — краткое описание проекта

**Актуально на:** 9 декабря 2026, `HEAD` = `28bd3ef`.
**Платформа:** C++23, Linux (целевая — Ubuntu 26.04 LTS), GCC и Clang, `-fno-exceptions` всегда, `-fno-rtti` в COM-free сборке и `-frtti` для всех TU при `NEXIGEN_ENABLE_COM=ON` (ADR 0048); production-код RTTI-конструкции не использует.
**Роль:** ядро экосистемы nexigen — библиотека и набор инструментов для систем жёсткого реального времени и симуляторов аппаратуры.

Актуальные факты репозитория (обновляются командой
`python3 cmake/check_architecture_docs.py --root . --write`):

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 19 |
| `headers_total` | 608 |
| `headers_public` | 556 |
| `headers_detail` | 52 |
| `source_cpp` | 249 |
| `cli_tools` | 20 |
| `capabilities` | 198 |
| `requirements` | 1531 |
| `scenarios` | 4371 |
| `adrs` | 79 |
| `archived_changes` | 363 |
<!-- architecture-facts:end -->

## 1. Назначение

`nexigen-cpp` закрывает инфраструктурный слой приложения реального времени: приложение не пишет собственные часы, логгер, метрики, транспорт и супервизию процессов, а собирает их из готовых модулей с единым контрактом.

Что даёт платформа:

- **время** — монотонные метки, калиброванный TSC, UTC-форматирование, демон базы времени с доменами и holdover;
- **телеметрию** — асинхронные логи, метрики (счётчики, gauge, гистограммы), трассировку (spans, Perfetto/JSONL);
- **межпроцессный обмен** — SOA поверх iceoryx2, событийные каналы, фазовая синхронизация;
- **исполнение** — запуск и супервизия suite, Application и Function Group, манифесты, рестарты;
- **платформенные сервисы** — управление состояниями (SM), здоровье и восстановление (PHM), наблюдаемость (hub);
- **данные** — запись raw-сессий, CAN/CAN-FD, конвертация и просмотр;
- **инструменты** — CLI-утилиты и демоны от `nexigen-exec` и `nexigen-hub` до `chronod`, `phmd`, `recd` и вьюеров (число — в таблице фактов выше).

Ключевые инварианты: горячий путь без блокировок и выделения памяти; ошибки через `core::Result`/`Status` без исключений; контракт первичен — код приводится к спецификации, а не наоборот; внутренности изолированы в `detail/`.

## 2. Конвейер разработки

Проект ведётся spec-driven: изменение начинается со спецификации и заканчивается архивированной сменой.

| Этап | Артефакт / действие |
|---|---|
| Задача | markdown-файл в `.scratch/<feature-slug>/` |
| Предложение | `openspec/changes/<change>/proposal.md` — зачем и что меняется |
| Проектирование | `design.md` — решения, риски, миграция; ADR в `docs/adr/` для необратимых решений |
| Контракт | delta-спеки `specs/<module>/<capability>/spec.md` — требования и сценарии |
| План | `tasks.md` — задачи, которые закрываются по мере коммитов |
| Реализация | маленькие зелёные коммиты; форматирование и статические гейты на `pre-commit` |
| Проверка | `scripts/validate.sh` (базовый тир, `--tier coverage/sanitize/tidy/viewers`) и CI |
| Фиксация | `openspec archive <change>` — смена уходит в `openspec/changes/archive/` |

Локальные хуки (`scripts/install-git-hooks.sh`, `core.hooksPath=.githooks`):

- **pre-commit** — `clang-format --dry-run --Werror` по staged-файлам и быстрые статические гейты по всему дереву;
- **pre-push** — те же статические гейты по всему дереву.

CI (`.github/workflows/ci.yml`) повторяет локальные тиры: матрица Debug / Release / PortableRelease / TSan / ASan+UBSan, отдельные job'ы для Clang, coverage, COM-сборки, вьюеров, tidy, fuzz, mutation, supply-chain, ABI, release-bar, OpenSpec и сложности. Ночные job'ы дополняют то, что дорого гонять на каждый коммит.

## 3. Архитектура

Принципы, общие для всех модулей:

- **слои и направление зависимостей** — только вниз, от инструментов к примитивам;
- **один namespace — один модуль**, внутренности в `detail/`;
- **горячий и холодный путь** разделены: producer пишет только в свой SPSC-shard, форматирование, JSON и файловый ввод-вывод вынесены на cold path;
- **опциональный COM-слой** — всё, что требует iceoryx2, собирается только при `NEXIGEN_ENABLE_COM=ON`;
- **сериализация как мандат** — холодные `to_string()`, ADL `to_json`/`from_json`, `std::formatter` для перечислений;
- **концепты вместо виртуальности** — `core::concepts` связывает модули без наследования и виртуальных вызовов.

| Слой | Модули | Назначение |
|---|---|---|
| R0 | `core` | `Result`/`ErrorCode`, sink/settings-инфраструктура, integrity |
| R1 | `runtime`, `wire`, `contracts` | потоки и очереди: SPSC-шарды, worker'ы, affinity; CAN wire vocabulary; core-only лексика состояний и recovery |
| R2 | `chrono`, `com` | время и TSC, IPC поверх iceoryx2 |
| R3 | `diagnostics`, `hw`, `logging`, `metrics`, `tracing` | телеметрия, измерения интервалов, CAN-драйверы и адаптеры (`CanClient` — в `tools/can-support`) |
| R4 | `recorder`, `phm`, `sm`, `canopen` | raw-сессии `.nxrec`, здоровье платформы, состояния (включая `ApplicationStateReporter`), CANopen |
| R5 | `app`, `synchro` | бутстрап приложения (`TelemetryCore`, `Application` и политики — декларационные поверхности + definitions support), фазовая сетка |
| R6 | `exec` | супервизия suite; INTERFACE `nexigen_exec` над `exec_manifest`/`exec_state_control`/`exec_supervision` |
| R7 | `hub` | наблюдаемость |
| вне рангов | 20 инструментов `tools/nexigen-*` | CLI, демоны и вьюеры |

Модули собираются как STATIC-библиотеки: словарные и inline-части остаются в заголовках, холодные пути и out-of-line JSON-определения компилируются один раз. `recorder` не линкует COM, media, MCAP или FFmpeg.

## 4. Структура репозитория

```text
include/nexigen/    модули, публичные заголовки (точные числа — в таблице фактов выше)
src/                холодные пути модулей (.cpp — в таблице фактов выше)
tests/              21 каталог; 135 файлов с проверками, 6 fuzz-целей
tools/              CLI-инструменты и демоны (число — в таблице фактов выше)
examples/           11 каталогов, 37 файлов — исполняемые примеры
openspec/           спецификации; архивные смены (числа — в таблице фактов выше)
quality/            ratchet, mutation, quarantine, SBOM, flake-report
cmake/              15 check_*.py и release_bar.py — исполняемые гейты
docs/               архитектура, ADR, safety, статьи по компонентам
scripts/            build.sh, validate.sh, хуки, ночные прогоны
benchmarks/         бенчмарки горячих путей
```

## 5. Исторический снимок на 09.12.2026

| Показатель (снимок на 09.12.2026) | Значение |
|---|---:|
| Коммитов | 567 |
| Период | 24.10.2026 — 09.12.2026 (7 недель) |
| Файлов C++ основного проекта | 1 260 (506 `.cpp` + 754 заголовка) |
| Строк кода проекта | 177 022 |
| Файлов примеров | 37 (30 `.cpp` + 7 заголовков) |
| Строк кода примеров | 6 091 |
| **Всего строк кода** | **183 113** |
| CTest-регистраций | 179 |
| Проверок `NX_CHECK` | 14 552 в 135 файлах |
| Fuzz-целей | 6 |

Числа в таблице — исторический снимок на 09.12.2026, а не текущие значения;
актуальные модули, заголовки, спецификации, ADR и архивные смены — в таблице
фактов в начале документа.

В работе на 09.12.2026 (исторический снимок): `raise-aggregate-coverage` (11/15) и `quality-9-5` (66/67, открыт один пункт).

## 6. Система обеспечения качества

Релизная планка — **двенадцать именованных гейтов** из `cmake/release_bar.py::gates()`, которые читают один `quality/ratchet.tsv` и запускаются одной командой `python3 cmake/release_bar.py`. Порог нельзя понизить без ADR: `cmake/check_ratchet.py` валит такую попытку.

| Гейт | Что проверяет |
|---|---|
| coverage | строки и ветви по модулям, честный знаменатель по `compile_commands.json`, scope `-`/`com`/`com-viewers` |
| measurement | `check_ratchet.py` и self-test отчёта покрытия |
| flake | запрет `until-pass`, сроки карантина, flake-rate |
| static-depth | `scripts/run-quality-gates.sh` (bounded-parallel `cmake/quality_gate_runner.py`): 24 `check_*.py` (naming, CCN, result, JSON-free, vocabulary, traceability, build budget, definitions-support, layering, test scheduling, architecture docs, docs drift, detail privacy, link graph, closure, com dependencies, header prints, public surface, module namespace, viewer duplication, RTTI policy) плюс `json_free_cycles`, `scenario_map`, `check_json_field_vocabulary` |
| fuzzing | 6 целей и статус `quality/fuzz-status.tsv` (48 ч / 30 дней) |
| mutation | Mull по `core`/`chrono`/`com` против ratchet |
| latency | `quality/latency.tsv` против `quality/latency-budget.tsv` и `quality/latency-history.tsv` (бюджет и регрессия, ADR 0039; ночной артефакт) |
| traceability | capability → тест (жёсткий гейт; 198/198) и scenario-map (ratchet; 1 042 / 4 356 = 23.92 %, глобальный floor 23.92 и staged module floors `app` 40.82, `com` 68.02, `exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46, `core` 8.63, `canopen` 8.10, `hw` 33.24, `synchro` 100.0; ADR 0072) |
| safety | матрица `docs/safety/traceability.md` с владельцем и датой |
| Test-cycle budgets | `quality/test-cycle-budget.tsv`, `cmake/report_test_cycle.py`, CTest `nexigen_test_cycle_report_selftest` | отчётные потолки времени 8 ячеек матрицы и `coverage`/`coverage-com`; `OVER` предупреждает, но не валит гейт (ADR 0068; потолки ужаты ADR 0080: 68/166/67/163/98/203/80/195 и 208/327, внутренний цикл и parallel gate runner — ADR 0080) |
| maintainability | fan-in ≤ 150, header/cpp, лимит фундаментальных заголовков |
| header-cost | `cmake/measure_header_cost.py` по `build-release-com/compile_commands.json`: протокол warmup+interleaved (9 колонок `runs`/`spread_pct`), максимум выборки ≤ 5000 мс, отчёт median/p95 и худшего spread (SKIP без configured build); графовые метрики решают, тайминг подтверждает (ADR 0060) |
| supply-chain | CycloneDX SBOM, OSV, ABI-совместимость (`abidiff`) |

Дополнительно: ASan/UBSan и TSan-сборки, `-fanalyzer`, clang-tidy по всему дереву с baseline из 80 строк на 245 принятых замечаний (дедлайн 2027-03-31), 6 fuzz-целей с корпусами, карантин флейков с владельцем и датой, mutation-скоринг, матрица безопасности с owner/date.

## 7. Текущее качество

Значения ниже получены из текущих артефактов и команд на 19.12.2026; вольные ячейки заменены командой-источником.

| Критерий | Значение | Источник |
|---|---|---|
| Покрытие строк | non-COM **96.7 %** (`app` 97.8 %, `tools` 97.8 %); `com-viewers` **95.4 %** (floor 95.2, ADR 0058; `app` 97.6 %, floor 97.5, три файловых цели 100.0 %, `com` 97.5 %, floor 97.4, ADR 0063) | `quality/ratchet.tsv`, `scripts/validate.sh --tier coverage[-com]` |
| Покрытие ветвей `com` | **89.0 %** (floor 87.3, ADR 0058) | `quality/ratchet.tsv` |
| CCN | 0 функций с CCN > 15 | `python3 cmake/check_complexity.py` |
| Header : cpp | **1.421** измерено / **1.422** потолок | `python3 cmake/check_build_budget.py --root .` |
| Mutation: core / chrono / com | **90.6 / 85.2 / 86.5** (floor 90 / 80 / 80, ADR 0070) | `quality/mutation.tsv` |
| Tidy | **80** строк / **245** принятых замечаний до 2027-03-31 | `cmake/tidy-baseline.tsv` |
| Compile surface | JSON reach **1.8 %** (10 / 556), direct carriers **8**, closure >50 **2**, JSON-free **242** заголовка (+35), header-cost sample **49** (max median 1 313.1 ms / max p95 1 319.2 ms < 5 000 ms, худший spread 18.2 % — тайминг inconclusive по ADR 0060, графовые метрики решают); волна 6 закрыта ADR 0079 (CAN bridge closures 55/53 → 43, `header_closure_over_50` 4 → 2) | `quality/build-budget.tsv`, `cmake/json-free-headers.txt`, `quality/header-cost.tsv`, ADR 0059, ADR 0060, ADR 0065, ADR 0077, ADR 0079 |
| Трассируемость | capability **198/198**; сценарии **1 057 / 4 371 = 24.18 %** (floor 23.92, target 100; модульные floor `app` 40.82, `com` 68.02, `exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46, `core` 8.63, `canopen` 8.10, `hw` 33.24, `synchro` 100.0) | `quality/traceability.tsv`, `quality/scenario-map.tsv`, ADR 0072 |
| Release bar | **9 pass, 0 fail, 3 skip** (coverage/fuzzing/latency — отсутствующие или тяжёлые артефакты; `--strict` превращает skip в fail) | `quality/release-bar.tsv`, `python3 cmake/release_bar.py` |
| TODO / FIXME | 8 / 0 | `grep -rn "TODO\|FIXME" include src tools` |

Сильные стороны: нулевые нарушения сложности, честный знаменатель покрытия, исправленный счётчик gcov для форков, извлечённые швы `exec` с тестами, полный набор статических гейтов и ADR-дисциплина.

Слабые места: привязка сценариев **24.18 %** (1 057 / 4 371; остаточные 3 314; модульные floor по ADR 0072), tidy-baseline **80 строк / 245 замечаний** до 2027-03-31, принятые остаточные floor'ы (2 публичных заголовка с closure >50: `application_events.hpp` 70, `iceoryx2_logger.hpp` 63; CAN bridge closures 43/43; 8 намеренных JSON-keepers / 10 reachable public headers = 1.8 %; измеренные closures `telemetry_core_impl` 74, `application_impl_definitions` 98, `application_impl_state` 36, synchro supports 87/76/85, exec supports 17/20; 7 файлов / 14 строк exclusions и классифицированные 70 защитных строк `com` / 48 `app` по ADR 0063; сводка — в [`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors)), а также открытые продуктовые задачи (`nexigen-hub` dashboard, `.scratch` `viewer-observability` и `canview-heatmap`). Coverage-debt wave 3 закрыта по ADR 0063: `app` **1 937 / 1 985 = 97.6 %** (floor 97.5), `claim_publisher.hpp` **31 / 31 = 100.0 %**, `supervised_entity.hpp` **72 / 72 = 100.0 %**, `time_sync_monitor.cpp` **55 / 55 = 100.0 %**, `com` **2 680 / 2 750 = 97.5 %** (floor 97.4, ветви **89.0 %**), product-only floors `canview` 89.7 / `logview` 91.3 / `videoview` 92.8 / `tools` 97.8, exclusions без изменений (7 файлов / 14 строк); канонические тиры: 26 961 / 27 883 = **96.7 %** non-COM (ветви 15 271 / 17 645 = 86.5 %) и 47 126 / 49 385 = **95.4 %** `com-viewers` (ветви 25 355 / 30 115 = 84.2 %). Compile-surface wave 4 закрыта по ADR 0062: `json_reach_share` **1.8 %** (10 / 567), `json_direct_carriers` **8** (floor), `header_closure_over_50` **3**, `json-free-headers.txt` 242, выборка header-cost **48** (max median 1 418.5 ms / max 1 448.4 ms < 5 000 ms, худший spread 19.1 % — тайминг записан как inconclusive по ADR 0060, решают детерминированные closures), `ApplicationSupervision` 40 → 13, `application_impl_state` 64 → 47, `application_impl_definitions` 148 → 129, `telemetry_core_impl` 94 → 90, synchro supports 103/92/100 → 97/86/94, `execution_time_monitor` 55 → 43, `suite_runtime_state` 66 → 46. Compile-surface wave 5 закрыта по ADR 0065: time-trace аудит и границы `TelemetryCoreRuntime`, `ApplicationConsumerSet`/`EmbeddedTimeBaseGuard`, прямые `EventProducer`/`EventConsumer` в synchro, declaration surface `ExecutionManagerMetrics` и `virtual_can_driver.hpp`; closures `telemetry_core_impl` 90 → 74, `application_impl_definitions` 129 → 98, `application_impl_state` 47 → 36, synchro supports 97/86/94 → 87/76/85, `execution_time_monitor` 43 → 17, `suite_runtime_state` 46 → 20, `virtual_can_driver` 60 → 16; `header_closure_over_50` **3 → 2**, выборка header-cost **49** (max median 1 362.7 ms / max p95 1 412.1 ms < 5 000 ms, худший spread 18.7 %, контрольный дрейф +45.7 % — тайминг inconclusive по ADR 0060, решают детерминированные closures), report-only `incremental_p95_ms` 740.9 → 727.0 ms. Остаточный долг: 2 публичных заголовка с closure >50 (`application_events.hpp` 55, `iceoryx2_logger.hpp` 64), 8 JSON keepers и floor `telemetry_core_impl` 74. Предыдущая волна 3 закрыта по ADR 0059: 35 новых parser-free публичных заголовков, closures `instance_stop` 14 → 7, `span_record` 10 → 9, `application_impl_definitions` 149 → 148, `telemetry_core_impl` 95 → 94. Покрытие wave 2 закрыто по ADR 0058: `tools-hw` **100.0 %**, `hw` **100.0 %** non-COM / **96.2 %** COM, модуль `com` **97.2 %**, ветви `com` **87.4 %** (floor 87.3), `com-viewers` **95.2 %**. На 2026-12-20 (`test-architecture-hygiene`) измерено **96.7 %** non-COM и **95.3 %** `com-viewers` после отдельного учёта test-only источников и product-тестов.

## 8. Динамика

Историческая динамика: снимки по последнему коммиту каждой ISO-недели (до 09.12.2026),
значения не являются текущими; строки — только C++ (проект без `examples/`).

| Неделя | Даты | Коммитов | Файлов | Строк кода | Спеки | CTest | `NX_CHECK` | Примеры |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| W43 | 24–25 окт | 20 | 28 | 5 064 | 16 | 4 | 532 | 4 файла / 480 |
| W44 | 27 окт – 1 ноя | 57 | 146 | 41 738 | 62 | 17 | 4 032 | 19 / 3 194 |
| W45 | 2–8 ноя | 36 | 294 | 46 801 | 70 | 18 | 4 786 | 19 / 3 182 |
| W46 | 9–15 ноя | 162 | 553 | 77 775 | 121 | 59 | 7 244 | 23 / 4 242 |
| W47 | 16–22 ноя | 39 | 766 | 116 710 | 141 | 83 | 10 674 | 37 / 5 986 |
| W48 | 23–29 ноя | 57 | 1 093 | 156 343 | 161 | 134 | 12 878 | 37 / 6 071 |
| W49 | 30 ноя – 6 дек | 178 | 1 146 | 168 164 | 164 | 137 | 14 377 | 37 / 6 091 |
| W50 | 7–9 дек | 18 | 1 260 | 183 113 | 171 | 179 | 16 318 | 37 / 6 091 |

Фазы:

1. **W43–W44 — запуск.** 5 тыс. → 41,7 тыс. строк: каркас, первые модули, стартовый корпус спецификаций.
2. **W45 — перестройка.** Файлов вдвое больше, строк почти столько же: разбор монолитов на модули.
3. **W46–W48 — основной рост.** 77,8 тыс. → 156,3 тыс. строк, 80% всего кода; одновременно 121 → 161 спецификация.
4. **W49 — неделя качества.** 178 коммитов (рекорд) при +11,8 тыс. строк: гейты, ratchet, трассируемость, честное измерение.
5. **W50 — тесты.** +14,9 тыс. строк за три дня, 16,3 тыс. проверок; крупный коммит на 9 тыс. строк.

Итог динамики: за 6,5 недель код вырос в 36 раз, проверки `NX_CHECK` — в 30 раз, CTest — с 4 до 179. Плотность проверок не размывалась. Примеры замерли на W47 (37 файлов, 6 091 строка) — это 3,3% кода.

## 9. Ближайшая цель

Измеримые разрывы по текущим артефактам (`quality/ratchet.tsv`, ADR 0053):

- ~~**Coverage wave 2**~~ — **закрыто 2026-12-19 (ADR 0058)**: `tools-hw` **100.0 %**,
  `hw` **100.0 %** non-COM / **96.2 %** COM, модуль `com` **97.2 %**, ветви `com`
  **87.4 %** (floor 87.3), `com-viewers` **95.2 %**; все шесть floor/целей сведены к измеренным
  значениям с датой `-`.
- **Scenario traceability**: **1 057 / 4 371 = 24.18 %** сценариев (capability-level `@scenario`
  198/198) к цели ratchet 100 % (floor 23.92; staged module floors `app` 40.82,
  `com` 68.02, `exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46,
  `core` 8.63, `canopen` 8.10, `hw` 33.24, `synchro` 100.0; ADR 0072); остаточные 3 314
  сценариев — следующие волны.
- ~~**Compile-surface wave 6**~~ — **закрыто 2026-12-22 (ADR 0079)**: `hw/can/com/can_receiver.hpp` и `hw/can/com/can_transmitter.hpp` стали declaration surfaces над скомпилированным `Impl` в существующих `.cpp`; closures 55/53 → 43, registry closures 40 → 42 строки, `header_closure_over_50` **4 → 2** (остались только `app/application_events.hpp` 70 и `logging/iceoryx2_logger.hpp` 63), header-cost sample 47 → 49 (max median 1 313.1 ms / max p95 1 319.2 ms < 5 000 ms, худший spread 18.2 %, контрольный дрейф −2.48…+2.14 %; spread-хвост — inconclusive для доказательства таймингом по ADR 0060, решают графовые метрики). Публичный API/поведение/диагностика/потоки и ёмкости очередей не менялись; добавлена одна cold-allocation `Impl` на мост.
- ~~**Compile-surface wave 5**~~ — **закрыто 2026-12-20 (ADR 0065)**: time-trace-driven
  границы `TelemetryCoreRuntime`, compiled `ApplicationConsumerSet`/
  `EmbeddedTimeBaseGuard`, прямые endpoint-фабрики synchro, declaration
  surface `ExecutionManagerMetrics` и `virtual_can_driver.hpp`; closures
  `telemetry_core_impl` 90 → 74, `application_impl_definitions` 129 → 98,
  `application_impl_state` 47 → 36, synchro supports 97/86/94 → 87/76/85,
  `execution_time_monitor` 43 → 17, `suite_runtime_state` 46 → 20,
  `virtual_can_driver` 60 → 16; `header_closure_over_50` 3 → 2, header-cost
  sample 48 → 49 (max median 1 362.7 ms / max p95 1 412.1 ms; худший spread
  18.7 %, контрольный дрейф +45.7 % — inconclusive по ADR 0060). Остаточный
  долг — 2 заголовка с closure > 50, 8 JSON keepers и floor
  `telemetry_core_impl` 74.
- ~~**Compile-surface wave 4**~~ — **закрыто 2026-12-20 (ADR 0062)**: support/private
  заголовки `app`/`synchro`/`exec` переведены на declaration surfaces и
  скомпилированные unit'ы; closures `application_impl_definitions` 148 → 129,
  `application_impl_state` 64 → 47, `application_supervision` 40 → 13,
  `telemetry_core_impl` 94 → 90, `sync_generator_impl` 103 → 97,
  `sync_consumer_impl` 92 → 86, `sync_runner_impl` 100 → 94,
  `execution_time_monitor` 55 → 43, `suite_runtime_state` 66 → 46; header-cost
  sample 41 → 48 (max median 1 418.5 ms < 5 000 ms; худший spread 19.1 % —
  тайминг inconclusive под ADR 0060, решают графовые метрики). Остаточный
  долг — 8 намеренных JSON carriers, 10 reachable public headers, 3 заголовка с
  closure > 50 и floor `telemetry_core_impl` 90.
- ~~**Compile-surface wave 3**~~ — **закрыто 2026-12-19 (ADR 0059)**: inline
  diagnostic JSON делегирован compiled-хелперам, `json_reach_share` 7.9 → 1.8 %
  (10 / 567), `json_direct_carriers` 16 → 8, 35 parser-free заголовков,
  closures `instance_stop`/`span_record`/`application_impl_definitions`/
  `telemetry_core_impl` снижены, header-cost 41 / max 1 602.7 ms / худший spread 13.2 % (ADR 0060).
- **Продуктовый бэклог**: дашборд метрик в web UI `nexigen-hub` (`TODO.md`), открытые
  `.scratch`-задачи `viewer-observability` и `canview-heatmap`.

Ориентир по трудозатратам — 12–18 person-month; это менее 4% полной стоимости проекта.
