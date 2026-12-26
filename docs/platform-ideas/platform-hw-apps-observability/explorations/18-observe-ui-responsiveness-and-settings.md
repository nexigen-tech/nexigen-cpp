# Заход 18 — `nexigen-observe`: адаптация UI к экранам и сохранение настроек

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** определить, как Web UI `nexigen-observe` адаптируется к
различным разрешениям/масштабу экрана и какие пользовательские настройки
сохраняются между перезагрузками/сессиями без нарушения read-only контракта.

## Контекст и что проверено

Прочитаны:
- `docs/platform-ideas/platform-hw-apps-observability/{README.md,reasoning.md,explorations/17-observe-logging-and-placement.md}`;
- `openspec/changes/nexigen-observe/{design.md,specs/observe/web-ui/spec.md,specs/observe/http-api/spec.md,specs/tools/nexigen-observe/spec.md}`;
- существующие UI репозитория: `src/hub/web_assets.cpp`,
  `tools/nexigen-logview/{model/logview_config.*,ui/logview_window.cpp,ui/ui_scale.hpp}`,
  `tools/nexigen-canview/{model/canview_config.*,ui/canview_window.cpp}`;
- поиск по репозиторию (`localStorage`/`sessionStorage`/`ResizeObserver`/`@media`/
  `ui_scale`/layout persistence).

## Факты

- Web UI observe — встроенный vanilla ES2022 JS + HTML/CSS без Node/фреймворка/
  сборки, uPlot 1.6.32 pinned; CSP `default-src 'self'; script-src 'self';
  style-src 'self'; img-src 'self' data:; connect-src 'self'` (inline-скрипты
  запрещены; внешние сети/шрифты запрещены).
- Маршруты hash/history; deep-link должен восстанавливать страницу/suite/app/
  панель. Токен живёт в памяти/`sessionStorage`, очищается на logout/disconnect,
  никогда не попадает в URL/логи.
- `GET`-only API, серверный `ObserveConfig` задаётся `--config`/CLI на старте;
  write-API/UI-редактирования серверного конфига нет.
- В design D7 / web-ui spec не было требований к адаптивности, темам,
  плотности, настройкам пользователя и сохранению prefs.
- `src/hub/web_assets.cpp` — минимальный embedded SPA: только тёмная тема,
  один `@media(max-width:760px)`, фиксированные px/13px, без настроек и
  ResizeObserver. Не образец для observe.
- `nexigen-logview`/`nexigen-canview` (desktop ImGui) используют XDG JSON
  (`logview.json`/`canview.json`) с валидацией и атомарной записью
  (`tmp` + rename), отдельный layout `.ini`, `--ui-scale`/авто-масштаб и
  тесты HiDPI. Полезный паттерн: разделять операционные настройки и
  презентационное состояние, но для web observe серверная запись конфига
  нарушила бы read-only/GET-only контракт.

## Рассмотренные варианты

- **Хранилище настроек:** `localStorage` client-only (выбран) vs серверный
  файл/XDG (требует write-API или перечитывания файла, нарушает read-only
  v1) vs `sessionStorage`/URL/`window.name` (только вкладка/ссылка, не
  переживает закрытие браузера) vs экспорт/импорт JSON (не нужен в v1).
- **Целевые экраны:** только desktop/laptop (выбран) vs tablet/mobile до
  360px (исключён из scope v1); ниже 1024 CSS px допускается минимальная
  деградация без отдельного mobile-дизайна.
- **Тема:** `auto|dark|light` (выбран) vs dark-only.
- **Layout:** адаптивный auto-layout с sidebar/drawer, density, chart
  columns, table page size (выбран); без drag-and-drop/dock-редактора и
  пользовательских resizable-панелей в v1.
- **Навигация vs prefs:** URL hash/history для страницы/сущности/панели/
  фильтров/периода + `localStorage` только для устойчивых prefs (выбран);
  восстановление последней страницы при пустом URL и Export/Import не входят
  в v1.

## Принятые решения

### 1. Целевые экраны и адаптивный layout

- **Полная поддержка:** desktop/laptop при CSS viewport ширине **≥1024 px**
  (типичные 1024×768, 1280×720, 1366×768, 1920×1080, 2560×1440, 3840×2160) с
  учётом HiDPI/`devicePixelRatio` и browser zoom. Отдельного
  mobile/tablet/touch-дизайна нет; ниже 1024 CSS px — best-effort
  деградация (одна колонка, прокрутка внутри широких таблиц/панелей, без
  обрезания критичных действий).
- **Breakpoints и layout:**
  - `wide` ≥1600 px: постоянный sidebar (220–260 px), auto-grid до 3 колонок
    для карточек/панелей, графики auto-fit (min ~360–440 px);
  - `standard` 1280–1599 px: постоянный sidebar, до 2 колонок, графики
    auto-fit 2-up/1-up;
  - `compact` 1024–1279 px: sidebar по умолчанию свёрнут (toggle/overlay
    drawer), одна колонка панелей, графики auto-fit/1-up, тулбары
    переносятся, широкие таблицы скроллятся внутри контейнера;
  - ниже 1024 px: одноколоночный fallback с прокруткой, без обещаний
    мобильного UX.
- **CSS/компоненты:** CSS Grid/Flex (`minmax(0,1fr)`), `clamp()`, `rem`,
  `100dvh`, container queries для карточек/графиков + media queries для
  навигации; sticky headers таблиц; `overflow-wrap:anywhere` для длинных
  путей/сообщений; горизонтальный скролл только внутри таблиц/кода, не у
  всей страницы. Только системные шрифты, без внешних ресурсов; тема/цвета —
  CSS custom properties. `prefers-reduced-motion` отключает анимации.
- **Графики:** `ResizeObserver` на контейнере каждого uPlot-графика →
  throttled через `requestAnimationFrame` `setSize({width,height})` только
  при изменении размеров; скрытые/нулевые контейнеры откладывают resize до
  появления/смены вкладки; очистка observer при удалении/смене страницы;
  данные при resize не перезагружаются; HiDPI учитывает uPlot по
  `devicePixelRatio`.
- **Настройки layout v1:** `sidebar.mode` (`auto|expanded|collapsed`),
  `density` (`comfortable|compact`), `charts.columns` (`auto|1|2|3`),
  `tables.page_size` (default 200, диапазон 50–500, ограничен API max 1000).
  Drag-and-drop/dock-редактор, resizable sidebar/console и произвольные
  пользовательские панели в v1 не вводятся. Серверная пагинация/лимиты
  сохраняются; рендер строк ограничен текущей страницей.

### 2. Темы

- `theme`: `auto|dark|light`, default `auto` (следует
  `prefers-color-scheme`). Dark/light реализуются через семантические
  CSS-переменные (фон/панель/линии/текст/dim/accent/warn/err), статусные
  цвета сохраняют контраст; uPlot при смене темы перечитывает цвета осей/
  сетки/серий и перерисовывается без перезагрузки данных.
- Применение до первой отрисовки без inline-скрипта (CSP):
  отдельный внешний embedded-ассет (например `theme-init.js`) загружается
  синхронно в `<head>` из своего origin, читает `localStorage` и выставляет
  `data-theme` на `<html>`; при `auto`/отсутствии значения работает CSS
  `prefers-color-scheme`. Никаких внешних шрифтов/иконок/CDN.
- Тема и `prefers-reduced-motion` применяются и в offline-режиме.

### 3. Сохранение пользовательских настроек

- **Хранилище:** только client-side `localStorage`, ключ
  `nexigen.observe.ui.v1`, версионированный JSON, общий размер ≤16 KiB;
  серверный `ObserveConfig` и API не меняются (никакого write-API).
  `sessionStorage` остаётся только для опционального токена вкладки;
  `localStorage` никогда не содержит auth token, пути/секреты/имена
  пользователей.
- **Схема v1 (целевая):**

```json
{
  "version": 1,
  "theme": "auto",
  "density": "comfortable",
  "sidebar": { "mode": "auto" },
  "charts": { "columns": "auto" },
  "tables": { "page_size": 200 },
  "console": { "min_level": "info", "autoscroll": true }
}
```

- **Загрузка/валидация:** отсутствие/недоступность storage или `SecurityError`
  → работаем с defaults/значениями в памяти + dismissible soft-notice
  «settings not saved»; битый JSON/неизвестная `version` → все defaults;
  неизвестные ключи игнорируются; неверные типы/enum/диапазоны → значение
  этого поля сбрасывается к default; значения нормализуются перед
  применением. Запись debounce (100–250 ms) при изменении настроек;
  `QuotaExceededError`/ошибка записи не ломает UI. `storage` event
  синхронизирует открытые вкладки. `Reset to defaults` очищает ключ и
  сбрасывает controls.
- **Preference vs state:** в URL hash/history живут страница/suite/app/панель/
  фильтры/период (deep-link); в `localStorage` — только устойчивые
  предпочтения. Приоритет: явный URL/deep-link > сохранённый preference >
  auto/default. Последняя открытая страница/сущность автоматически не
  восстанавливается (кроме deep-link); export/import профиля в v1 не нужен.
- **UI:** top-level страница **Settings** (deep-link `#/settings`, доступна из
  навигации): разделы Appearance (theme, density), Layout (sidebar mode,
  chart columns, table page size), Console (min level, autoscroll),
  Connection (read-only состояние подключения/сервера, logout токена),
  Reset to defaults. Изменения применяются сразу, без Save; контролов записи
  серверного конфига/наблюдаемых процессов/файлов нет. Изменение/сброс
  client-local preferences — разрешённое действие UI, не нарушающее
  read-only контракт (нужно явно отразить в web-ui spec).

## Открытые вопросы

Нет; implementation-time детали (точные размеры отступов/цветовые токены,
набор JS-функций нормализации профиля) остаются в задачах OpenSpec change.

## Следующий шаг

Обновить `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
и delta-спеки `observe/web-ui`/`tools/nexigen-observe` (новые требования к
responsive desktop layout, theme, Settings/localStorage-профилю, клиентскому
read-only исключению и тестам), затем синхронизировать `README.md` и
`reasoning.md` идеи. Реализация — только через `/opsx-apply` после
prerequisite changes.
