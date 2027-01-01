# nexigen-cpp — краткое описание проекта

**Актуально на:** 22 декабря 2026.
**Платформа:** C++23, Linux (целевая — Ubuntu 26.04 LTS), GCC и Clang, `-fno-exceptions` всегда, `-fno-rtti` в COM-free сборке и `-frtti` для всех TU при `NEXIGEN_ENABLE_COM=ON` (ADR 0048); production-код RTTI-конструкции не использует. Поддержка платформ и профилей сборки — [`platform-support.md`](platform-support.md) и ADR 0141: Tier 1 — Linux x86-64 (Ubuntu 26.04 LTS production target, Ubuntu 24.04 / `gcc:15` CI baseline, CMake 3.28+); Tier 2 — экспериментальный Linux ARM64 без CI/latency/ABI/package-гарантий; non-Linux не поддерживается (fail-closed configure guard). Профили: Base COM-free (`NEXIGEN_ENABLE_COM=OFF` по умолчанию), Full COM + iceoryx2 (producer требует Rust/cargo, self-contained installed package) и non-production stub.
**Роль:** ядро экосистемы nexigen — библиотека и набор инструментов для систем жёсткого реального времени и симуляторов аппаратуры.

Актуальные факты репозитория (обновляются командой
`python3 cmake/check_architecture_docs.py --root . --write`):

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 18 |
| `headers_total` | 534 |
| `headers_public` | 480 |
| `headers_detail` | 54 |
| `source_cpp` | 276 |
| `cli_tools` | 22 |
| `capabilities` | 252 |
| `requirements` | 1934 |
| `scenarios` | 5953 |
| `adrs` | 145 |
| `archived_changes` | 441 |
<!-- architecture-facts:end -->

Актуальное состояние тестового бюджета: `cmake/test-size-budget.tsv` —
`# ceiling 0` без строк (финальная волна `split-test-suites-wave3`, ADR 0124);
девять последних тестовых наборов разделены ниже порога 1 500 строк с
сохранением CTest, проверок и `@scenario`-привязок.

## 1. Назначение

`nexigen-cpp` закрывает инфраструктурный слой приложения реального времени: приложение не пишет собственные часы, логгер, метрики, транспорт и супервизию процессов, а собирает их из готовых модулей с единым контрактом.

Что даёт платформа:

- **время** — монотонные метки, калиброванный TSC, UTC-форматирование, демон базы времени с доменами и holdover;
- **телеметрию** — асинхронные логи, метрики (счётчики, gauge, гистограммы), трассировку (spans, Perfetto/JSONL);
- **межпроцессный обмен** — транспортно-нейтральный SOA-фасад `nexigen::com` поверх приватного backend seam (`iceoryx2` по умолчанию, `stub` для smoke), событийные каналы, фазовая синхронизация;
- **исполнение** — запуск и супервизия suite, Application и Function Group, манифесты, рестарты;
- **платформенные сервисы** — управление состояниями (SM), здоровье и восстановление (PHM), наблюдаемость (logging/metrics/tracing/recorder);
- **данные** — запись raw-сессий, CAN/CAN-FD, конвертация и просмотр;
- **инструменты** — CLI-утилиты и демоны от `nexigen-exec` и `nexigen-export` до `chronod`, `phmd`, `recd` и вьюеров (число — в таблице фактов выше).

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
- **опциональный COM-слой** — собирается только при `NEXIGEN_ENABLE_COM=ON`; backend выбирается `NEXIGEN_COM_BACKEND` (`iceoryx2`/`stub`), публичные заголовки transport-free;
- **сериализация как мандат** — холодные `to_string()`, ADL `to_json`/`from_json`, `std::formatter` для перечислений;
- **концепты вместо виртуальности** — `core::concepts` связывает модули без наследования и виртуальных вызовов.

| Слой | Модули | Назначение |
|---|---|---|
| R0 | `core` | `Result`/`ErrorCode`, sink/settings-инфраструктура, integrity |
| R1 | `runtime`, `wire`, `contracts` | потоки и очереди: SPSC-шарды, worker'ы, affinity; CAN wire vocabulary; core-only лексика состояний и recovery |
| R2 | `chrono`, `com` | время и TSC, транспортно-нейтральный IPC-фасад поверх приватного backend seam |
| R3 | `diagnostics`, `hw`, `logging`, `metrics`, `tracing` | телеметрия, измерения интервалов, CAN-драйверы и адаптеры (`CanClient` — в `tools/can-support`) |
| R4 | `recorder`, `phm`, `sm`, `canopen` | raw-сессии `.nxrec`, здоровье платформы, состояния (включая `ApplicationStateReporter`), CANopen |
| R5 | `app`, `synchro` | бутстрап приложения (`TelemetryCore`, `Application` и политики — декларационные поверхности + definitions support), фазовая сетка |
| R6 | `exec` | супервизия suite; INTERFACE `nexigen_exec` над `exec_manifest`/`exec_state_control`/`exec_supervision` |
| вне рангов | 21 инструмент `tools/nexigen-*` | CLI, демоны, вьюеры и привилегированный probe |

Модули собираются как STATIC-библиотеки: словарные и inline-части остаются в заголовках, холодные пути и out-of-line JSON-определения компилируются один раз. `recorder` не линкует COM, media, MCAP или FFmpeg.

```mermaid
flowchart LR
  CMP["components"] --> COM["nexigen::com<br/>transport-free facade"]
  COM --> SEAM["private backend seam<br/>src/com/backend"]
  SEAM --> IOX["iceoryx2<br/>default · production"]
  SEAM --> STUB["stub<br/>explicit · non-production smoke"]
```

## 4. Структура репозитория

```text
include/nexigen/    модули, публичные заголовки (точные числа — в таблице фактов выше)
src/                холодные пути модулей (.cpp — в таблице фактов выше)
tests/              21 каталог; 135 файлов с проверками, 5 fuzz-целей
tools/              CLI-инструменты и демоны (число — в таблице фактов выше)
examples/           11 каталогов, 37 файлов — исполняемые примеры
openspec/           спецификации; архивные смены (числа — в таблице фактов выше)
quality/            ratchet, mutation, quarantine, SBOM, flake-report
cmake/              26 check_*.py и release_bar.py — исполняемые гейты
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
| static-depth | `scripts/run-quality-gates.sh` (bounded-parallel `cmake/quality_gate_runner.py`): 40 записей манифеста и 46 файлов `cmake/check_*.py` (naming, CCN, result, JSON-free, vocabulary, traceability, build budget, definitions-support, layering, test scheduling, architecture docs, quality-gates docs summary, docs drift, detail privacy, link graph, closure, header-size, test-size, com dependencies, header prints, public surface, module namespace, viewer duplication, RTTI policy) плюс `json_free_cycles`, `scenario_map`, `check_json_field_vocabulary` |
| fuzzing | 6 целей и статус `quality/fuzz-status.tsv` (48 ч / 30 дней) |
| mutation | Mull по `core`/`chrono`/`com` против ratchet |
| latency | `quality/latency.tsv` против `quality/latency-budget.tsv` и `quality/latency-history.tsv` (бюджет и регрессия, ADR 0039; ночной артефакт) |
| traceability | capability → тест и risk-tiered scenario-map (ratchet; актуальные глобальные, модульные и tier floor'ы, измеренные доли и residual — в каноническом сгенерированном [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и `quality/ratchet.tsv`; `tier:critical` закрыт 100.00 % (2 699 / 2 699), все critical floor'ы `100.0`, новые critical capability стартуют полностью привязанными, `--check` немедленно отклоняет critical floor < 100 и несвязанный critical scenario; stale-floor failure в `--check` и `--update-floors`; ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128) |
| safety | матрица `docs/safety/traceability.md` с владельцем и датой |
| Test-cycle budgets | `quality/test-cycle-budget.tsv`, `cmake/report_test_cycle.py`, CTest `nexigen_test_cycle_report_selftest` | отчётные потолки времени 8 ячеек матрицы и `coverage`/`coverage-com`; `OVER` предупреждает, но не валит гейт (ADR 0068; потолки обновлены ADR 0138 по финальному замеру 2026-12-30: 66/270/64/262/90/309/68/312 и 185/456, 10/10 `within`, matrix wall sum 1249 s; baseline и внутренний цикл — ADR 0080, parallel gate runner — ADR 0080) |
| maintainability | fan-in ≤ 150, header/cpp, лимит фундаментальных заголовков |
| header-cost | `cmake/measure_header_cost.py` по `build-release-com/compile_commands.json`: протокол warmup+interleaved (9 колонок `runs`/`spread_pct`), максимум выборки ≤ 5000 мс, отчёт median/p95 и худшего spread (SKIP без configured build); графовые метрики решают, тайминг подтверждает (ADR 0060) |
| supply-chain | CycloneDX SBOM, OSV, ABI-совместимость (`abidiff`) |

Дополнительно: ASan/UBSan и TSan-сборки, `-fanalyzer`, clang-tidy по всему дереву с baseline из 79 строк на 230 принятых замечаний (дедлайн 2027-03-31), 5 fuzz-целей с корпусами, карантин флейков с владельцем и датой, mutation-скоринг, матрица безопасности с owner/date.

## 7. Текущее качество

Значения ниже — актуальные снимки авторитетных артефактов и команд; вольные ячейки заменены командой-источником.

| Критерий | Значение | Источник |
|---|---|---|
| Покрытие строк | актуальные измеренные значения, floor'ы, exclusions и история волн — в [`docs/agents/quality-gates.md`](agents/quality-gates.md#coverage) и `quality/ratchet.tsv` (non-COM и COM-viewers; ADR 0058, ADR 0063, ADR 0094, ADR 0108) | `quality/ratchet.tsv`, `scripts/validate.sh --tier coverage[-com]` |
| Покрытие ветвей `core` / `com` | **89.4 %** (floor 89.3) / **87.9 %** (floor 87.9) | `quality/ratchet.tsv`, ADR 0058, ADR 0094, ADR 0108 |
| CCN | 0 функций с CCN > 15 | `python3 cmake/check_complexity.py` |
| Header : cpp | **0.8618** измерено / **0.8617594254937163** потолок (480/557) | `python3 cmake/check_build_budget.py --root .` |
| Mutation: core / chrono / com | **90.6 / 85.2 / 86.5** (floor 90 / 80 / 80, ADR 0070) | `quality/mutation.tsv` |
| Tidy | **79** строк / **236** принятых замечаний до 2027-03-31 | `cmake/tidy-baseline.tsv` |
| Compile surface | JSON reach **1.5 %** (7 / 480), direct carriers **6**, header ratio **0.8618** (480/557), public-surface rows **0**, closure >50 **0**, JSON-free **209** заголовков, header-cost sample **48** (2027-01-01: max median 3 178.0 ms / max p95 3 321.6 ms < 5 000 ms, худший spread 20.9 % (`hw/can/com/can_transmitter.hpp`) — тайминг corroborating по ADR 0060, решают графовые метрики), 42 closure-budget заголовка и 0 строк header-size бюджета (`# ceiling 0`; ADR 0089, ADR 0090, ADR 0122, ADR 0132), closures `application.hpp` 24, `application_events.hpp` 49, `com_logger.hpp` 49 | `quality/build-budget.tsv`, `cmake/json-free-headers.txt`, `quality/header-cost.tsv`, [`docs/adr/README.md`](adr/README.md), ADR 0059, ADR 0060, ADR 0065, ADR 0077, ADR 0078, ADR 0079, ADR 0082, ADR 0086, ADR 0089, ADR 0090, ADR 0098, ADR 0122, ADR 0123, ADR 0124, ADR 0126, ADR 0127, ADR 0130, ADR 0131, ADR 0132, ADR 0133, ADR 0136; парные `json_schema_validation.{hpp,cpp}` (390/5 426 строк, manifest `production_descriptors 3`) |
| Трассируемость | capability → тест и risk-tiered scenario-map ratchet: актуальные глобальные, модульные и tier floor'ы, измеренные доли, residual и счётчики реестров — в каноническом сгенерированном [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и `quality/ratchet.tsv`; `tier:critical` закрыт 100.00 %, все critical floor'ы `100.0`, новые critical capability обязаны стартовать полностью привязанными; stale-floor failure в `--check` и `--update-floors` | `quality/traceability.tsv`, `quality/traceability-risk.tsv`, `quality/scenario-map.tsv`, ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128 |
| Release bar | **8 pass, 0 fail, 4 skip** (coverage/fuzzing/mutation/latency — отсутствующие или тяжёлые артефакты; `--strict` превращает skip в fail; свежий отчёт 2027-01-01, ADR 0137) | `quality/release-bar.tsv`, `python3 cmake/release_bar.py` |
| TODO / FIXME | 8 / 0 | `grep -rn "TODO\|FIXME" include src tools` |

Сильные стороны: нулевые нарушения сложности, честный знаменатель покрытия, исправленный счётчик gcov для форков, извлечённые швы `exec` с тестами, полный набор статических гейтов и ADR-дисциплина.

Слабые места: текущее состояние привязки сценариев и floor'ов — в каноническом [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и `quality/ratchet.tsv` (ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093, ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128; critical tier закрыт на 100 %), tidy-baseline **79 строк / 230 замечаний** до 2027-03-31, принятые остаточные floor'ы (closure >50 закрыт до 0 по ADR 0132; `application_events.hpp` 49, `com_logger.hpp` 49, `application.hpp` 24; CAN bridge closures 36/36; 6 намеренных JSON-keepers / 7 reachable public headers = 1.5 %; измеренные closures `telemetry_core_impl` 75, `application_impl_definitions` 103, `application_impl_state` 42, `application_instruments_definitions` 72, synchro supports 86/75/83, exec supports 19/22; 7 файлов / 14 строк exclusions и классифицированные 70 защитных строк `com` / 48 `app` по ADR 0063; сводка — в [`docs/agents/quality-gates.md`](agents/quality-gates.md#accepted-residual-floors)), а также открытые продуктовые задачи (`.scratch` `viewer-observability` и `canview-heatmap`). Исторические волны и их переходы — в [`docs/adr/README.md`](adr/README.md) и ADR-записях.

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

Измеримые разрывы по текущим артефактам (`quality/ratchet.tsv`, ADR 0072, ADR 0081, ADR 0083):

- **Scenario traceability**: `tier:critical` закрыт на 100.00 %
  (2 699 / 2 699, ноль несвязанных critical сценариев), все 103 critical
  floor'а зафиксированы на `100.0`, новые critical capability обязаны
  стартовать полностью привязанными (ADR 0128); текущие глобальные,
  модульные и tier floor'ы, измеренные доли и residual — в каноническом
  сгенерированном
  [Numeric quality summary](agents/quality-gates.md#numeric-quality-summary) и
  `quality/ratchet.tsv`; stale-floor failure в `--check` и `--update-floors`;
  ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0089, ADR 0091, ADR 0093,
  ADR 0095, ADR 0096, ADR 0099, ADR 0124, ADR 0125, ADR 0128; остаточные
  standard/low сценарии — следующие волны.
- **Compile surface**: текущие closures и бюджеты — по `quality/build-budget.tsv`,
  `cmake/header-closure-budget.tsv`, `cmake/header-size-budget.tsv` и
  ADR 0059/0060/0065/0077/0078/0079/0089/0090/0132; closure > 50 закрыт до 0 (ADR 0132),
  0 заголовков с size-бюджетом (ADR 0090), 6 намеренных JSON-keepers / 7 reachable
  public headers = 1.5 % и floor `telemetry_core_impl` 75.
- **Продуктовый бэклог**: открытые
  `.scratch`-задачи `viewer-observability` и `canview-heatmap`.

Полная карта текущих решений по темам — [`docs/adr/README.md`](adr/README.md).
Ориентир по трудозатратам — 12–18 person-month; это менее 4% полной стоимости проекта.
