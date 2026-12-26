# Заход 16 — `nexigen-observe`: стек технологий реализации

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** обсудить и выбрать стек технологий для реализации
`nexigen-observe` до запуска `opsx-apply`; сверить текущий дизайн change с
фактическим стеком репозитория и доступными зависимостями.

## Контекст и вход

- `openspec list --json`: активный change сейчас только `nexigen-observe`
  (40 задач, реализация не начата); `nexigen-metrics-bridge` и probe
  prerequisites уже реализованы/архивированы.
- Прочитаны `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
  и delta-спеки `tools/nexigen-observe`, `observe/{live-data,host-hardware,http-api,web-ui}`.
- Сверено с фактическим окружением и кодом:
  - C++23 tool-local библиотеки, `-fno-exceptions`, `core::Result`/`Status`,
    `nlohmann/json` ровно 3.12.0 (`JSON_NOEXCEPTION=1`), CMake 4.2;
  - `nexigen::com` (iceoryx2 через существующий COM-gate), `chrono::TimeBaseReader`,
    `recorder::SessionTail`/`SessionReader`, `runtime::ThreadSpec`/`WorkerThread`;
  - существующий `src/hub`: связка epoll HTTP/1.1 + SSE + inline web assets,
    но без token/TLS/строгих bounded-очередей; `nexigen-hub` по дизайну не
    переиспользуется и не линкуется;
  - существующие viewer-инструменты (`nexigen-logview`/`canview`/`videoview`)
    используют ImGui/ImPlot/GLFW/OpenGL — это desktop GUI, не web-консоль;
  - окружение: GCC 15.2 / Clang 21.1, CMake 4.2.3, OpenSSL 3.5.5 (dev),
    Python 3.14; Node 22 на host есть, но по контракту observe не должен
    требовать Node/CDN при сборке и запуске.
- `NEXIGEN_BUILD_OBSERVE` и `tools/nexigen-observe/` в коде пока отсутствуют —
  это задача 1.1 реализации.

## Стек (согласовано 2026-12-25)

| Слой | Технология | Зачем |
|---|---|---|
| Backend | C++23, `-fno-exceptions`, без RTTI-конструкций, `core::Result`/`Status` | единый стиль и ABI репозитория; tool-local библиотеки без нового module/rank |
| Build | CMake 4.2, `NEXIGEN_BUILD_OBSERVE`, Python-скрипт `embed_assets.py` | offline embedded UI без Node/FetchContent на ассеты; только существующие зависимости |
| IPC / live | `nexigen::com` (iceoryx2): read-only `FieldListener`, `Subscriber<MetricFrame>`, `EventListener`; `chrono::TimeBaseReader` для shm | строго read-only каналы без собственного протокола; работает без probe/bridge |
| History / offline | `recorder::SessionTail`/`SessionReader`, read-only `.nxrec`, JSONL-логи/метрики | read-through без второго TSDB |
| Host/HW L1 | собственные bounded-парсеры `/proc`/`/sys` с injectable roots | нет `libsensors`/`hwloc`/`libudev`; тестируемо фикстурами; read-only |
| HTTP/SSE | tool-local epoll HTTP/1.1 сервер на C++ + SSE | bounded queue/backpressure, GET-only, без тяжёлого фреймворка; контроль над памятью |
| TLS | опционально system OpenSSL 3 (`SSL_CTX`/nonblocking), только в HTTP target | token/TLS opt-in; non-TLS сборка не тянет TLS-типы в остальные цели |
| JSON | `nlohmann/json` 3.12.0, `JSON_NOEXCEPTION=1` | мандат проекта; холодный путь сериализации, горячий ring — без JSON |
| Web UI | статические English `index.html`/`app.js`/`style.css` без фреймворка; vendored `uPlot` **1.6.32** (MIT) для графиков; `fetch` streaming для SSE с Bearer-заголовком | нет Node/CDN, малый payload, CSP `self`, offline/embedded |
| Live state | preallocated ring/seqlock/status cells (`alignas(64)`), один collector thread + один HTTP thread | предсказуемая память, отсутствие heap в sample/ring update, TSan/ASan тесты |
| Persistence | нет БД; live ring только в RAM, история — read-through файлов | запрет второго TSDB; restart очищает live window |
| Tests/quality | CTest, fixture trees, golden JSON, allocation traps, ASan/TSan, matrix `-j 64` | существующие quality gates и ratchet/coverage требования |

## Варианты и компромиссы

### 1. Backend: C++23 vs другой язык

- **C++23 (рекомендуется):** нативно переиспользует `nexigen::com`/
  `chrono`/`recorder`/`exec`/`phm`/`sm` публичные API, `core::Result`,
  tool-local правила и quality gates; нет FFI-обёрток.
- Rust/Go/Python: потребуют нового IPC-клиента/FFI и нарушат tool-local
  C++ контракт; для однохостовой read-only консоли выгоды нет.
- **Вывод (зафиксировано):** C++23; Rust/Go/Python не используем.

### 2. HTTP/SSE: свой epoll-сервер vs библиотека vs `nexigen_hub`

- **Свой tool-local epoll HTTP/1.1 + SSE (рекомендуется):** полный контроль
  над 4 KiB/8 KiB/2 KiB лимитами запроса, 32 HTTP/8 SSE клиентами, 64 KiB
  output buffer, 512 KiB per-client SSE queue, GET-only, 405/503, auth/TLS;
  нет новых зависимостей; уже есть удачный образец в `src/hub`, но его код
  завязан на hub `Discovery`/`StreamManager` и не имеет нужных лимитов/TLS —
  копировать архитектурный приём, не линковать `nexigen_hub`.
- `cpp-httplib`/Crow/Boost.Beast/Drogon: быстрее старт, но новый FetchContent/
  системный пакет, исключения/RTTI-стиль, меньше контроля над bounded
  очередями и read-only, дополнительный build cost; TLS всё равно OpenSSL.
- Boost.Asio/coroutines: мощно, но тяжёлая новая зависимость и стилистический
  разрыв; для двух потоков и ≤32 клиентов избыточно.
- **Вывод (зафиксировано):** собственный tool-local epoll-сервер в
  `nexigen_observe_http`; `nexigen_hub` и сторонние HTTP-библиотеки не
  используются.

### 3. Web UI: vanilla JS + uPlot vs TypeScript/React/Vite vs ImGui

- **Vanilla ES2022 JS + vendored uPlot (рекомендуется):** без Node/npm/CDN,
  встраивается Python-генератором в бинарник, CSP `default-src 'self'`,
  небольшой объём, полностью офлайн; для страниц/таблиц/форм и SSE достаточно
  небольших модулей.
- React/TypeScript/Vite: удобнее компоненты/типизация, но нужен Node-тулчейн
  или коммит собранного dist, растёт supply-chain и размер ассетов; контракт
  change пока заявляет «no Node runtime / no build-time network».
- ImGui/ImPlot/GLFW (как logview/canview): уже есть в репозитории, но это
  локальное desktop-окно с OpenGL, а observe требует браузерный remote UI,
  offline-страницы и HTTP API; тащить GL/GLFW в observe не нужно.
- **Вывод (зафиксировано):** vanilla ES2022 JS + HTML/CSS + vendored uPlot;
  без React/Vue/TypeScript/Node и без ImGui/GLFW.

### 4. Графики: uPlot vs другие библиотеки

- **uPlot (MIT, canvas, ~десятки KiB):** заточен под time series, быстро
  рисует большие массивы, поддерживает null/gaps-разрывы; вендорится одним
  JS/CSS + LICENSE; хорошо ложится в CSP self.
- Chart.js/ECharts/lightweight-charts: больше возможностей/размер, другие
  лицензии (Apache/MIT) и API; для узких временных рядов observe избыточны.
- Свой canvas-рендер: минимум зависимостей, но много кода на оси/zoom/
  tooltip/легенды; невыгодно.
- **Вывод (зафиксировано 2026-12-25):** uPlot **1.6.32** — последняя
  стабильная версия на npm/GitHub (релиз 2025-03-14, ветка 1.6; отдельной
  LTS-ветки у uPlot нет). Upstream tag/commit
  `e995b061e9fc5476a6d862cd2fb2ebc7452ca012`; npm tarball SHA-256
  `4b8a8191e425658e3ea8c8c1314b0fc679c861ee3a1af2b20c7b16ba50b5133d`.
  В `ui/vendor/uplot/` вендорим `LICENSE`, `uPlot.iife.min.js`,
  `uPlot.min.css` с pinned SHA-256 (файлы `19c8d4c6...`, `df630c6a...`,
  `8f989229...`); сборка остаётся без Node/CDN, CSP `self`.

### 5. TLS: опциональный OpenSSL 3 vs без TLS/другая библиотека

- **Опциональный system OpenSSL 3 (рекомендуется):** уже есть в окружении
  (3.5.5), зрелый nonblocking TLS; `find_package(OpenSSL)` только в
  observe-HTTP target; без TLS-флагов бинарник работает без TLS, при запросе
  TLS без поддержки — явный startup failure. TLS-типы не протекают в
  model/live/host targets.
- Без TLS: проще сборка, но нарушает уже зафиксированный opt-in TLS контракт
  (non-loopback/token/TLS) и безопасность удалённого доступа.
- mbedTLS/wolfSSL: новая зависимость без выигрыша.
- **Вывод (зафиксировано):** system OpenSSL 3 auto-detect в
  `nexigen_observe_http` (`find_package(OpenSSL 3 QUIET)` → при наличии
  `NEXIGEN_OBSERVE_HAS_TLS` и линковка `OpenSSL::SSL`/`OpenSSL::Crypto`;
  иначе HTTP-only сборка); TLS runtime остаётся opt-in через cert/key, без
  поддержки TLS-флаги валят startup. TLS-интеграционные тесты идут при
  наличии OpenSSL, иначе проверяется понятный startup failure; базовый
  non-TLS CI от OpenSSL не зависит.

### 6. Данные/история: без БД vs SQLite/встроенная TSDB

- **Без БД (рекомендуется):** live ring в RAM (seqlock, preallocated) +
  read-through `.nxrec`/JSONL; соответствует запрету второго TSDB и
  воспроизводит модель recd/metricsd/logd.
- SQLite/встроенная TSDB: удобные запросы истории, но вводит вторую
  persistent БД, запись на диск и нарушает read-only/no-second-TSDB контракт.
- **Вывод (зафиксировано):** без БД и второго TSDB; только RAM-ring +
  read-through файлов.

### 7. Язык сериализации и JSON

- **nlohmann/json 3.12.0 (`JSON_NOEXCEPTION=1`)** уже обязателен проектом;
  использовать на холодных HTTP/snapshot/offline путях, не в sample/ring
  update. Для больших серий — bounded pagination и scratch-буферы; при
  необходимости горячий JSON-writer можно оптимизировать позже, не меняя
  контракт.
- simdjson/yyjson/ручной JSON: быстрее, но новая зависимость/код и отход от
  мандата; для v1 не требуется.
- **Вывод (зафиксировано):** `nlohmann/json` 3.12.0; simdjson/yyjson и
  свой JSON-парсер не вводим.

## Решения (подтверждено 2026-12-25)

1. **Backend:** C++23 + CMake 4.2 (`-fno-exceptions`, `core::Result`/`Status`,
   `JSON_NOEXCEPTION=1`); без Rust/Go/Python.
2. **HTTP/SSE:** собственный tool-local epoll-сервер; без `nexigen_hub`,
   `cpp-httplib`, Boost.Beast/Asio и БД.
3. **Web UI:** vanilla ES2022 JS/HTML/CSS, без Node/React/Vue/TypeScript;
   **uPlot 1.6.32** (MIT) vendored с pinned hashes; Python asset embedder.
4. **TLS:** system OpenSSL 3 опционален и auto-detect в HTTP target; TLS
   runtime opt-in; TLS-тесты условны по `NEXIGEN_OBSERVE_HAS_TLS`.
5. **Данные:** preallocated RAM ring + read-through `.nxrec`/JSONL; без
   второго TSDB.
6. **Тесты:** CTest, fixtures, golden JSON, allocation traps, ASan/TSan,
   существующие quality gates; нового test framework нет.

## Следующий шаг

Заход закрыт; решения отражены в `README.md`, `reasoning.md` и
`openspec/changes/nexigen-observe/{design.md,tasks.md}`. Реализация
`nexigen-observe` может запускаться через `opsx-apply`.
