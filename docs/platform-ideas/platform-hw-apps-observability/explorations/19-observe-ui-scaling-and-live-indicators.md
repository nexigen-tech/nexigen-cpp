# Заход 19 — `nexigen-observe`: 4K-экраны, масштабирование UI и live-индикаторы

**Status:** `done`
**Дата:** 2026-12-25
**Цель захода:** учесть 4K-экраны и предусмотреть управляемое масштабирование
шрифтов/иконок/элементов UI, а также добавить индикацию подключения к
источнику и счётчики обновлений логов/метрик/событий.

## Контекст и факты

- Заход 18 зафиксировал desktop/laptop UI (≥1024 CSS px), breakpoints
  compact/standard/wide, темы `auto|dark|light`, адаптивный auto-layout,
  `ResizeObserver` для uPlot и client-local `localStorage` профиль
  `nexigen.observe.ui.v1`.
- В существующих desktop-viewer'ах репозитория масштаб уже решён:
  `nexigen-logview/ui_scale.hpp` — явный scale 0.5–4.0, авто по
  monitor content scale (min auto 1.0); `nexigen-canview/ui/canview_window.cpp`
  — авто clamp(monitor content scale, 1.0, 4.0); оба применяют scale к шрифтам,
  ImGui style и размерам окна, есть HiDPI-тесты. Для web observe нужен
  аналог, но без двойного масштабирования поверх OS/browser zoom.
- В observe сейчас есть SSE-события `entity_delta`, `metric_batch`,
  `log_batch`, `event`, `app_phase`, `observe_log`, `gap`, `resync_required`,
  курсоры/`Last-Event-ID`; в D7 уже описаны source-separated liveness/
  freshness и connection UX, но нет постоянно видимых индикаторов состояния
  потока/источников и счётчиков полученных обновлений.
- CSP observe запрещает inline-скрипты/внешние ресурсы; шрифты/иконки должны
  быть встроенными (системные шрифты, inline SVG/currentColor), без CDN и
  растровых иконок.

## Рассмотренные варианты

- **Масштаб:** только browser zoom (недостаточно для 4K при 100% OS scaling и
  не даёт управлять шрифтами/иконками отдельно) vs CSS `transform: scale()`
  (размывает текст, ломает hit-testing/scrollbars) vs **CSS-масштаб через
  `rem`/`em`/CSS custom properties** (выбран) + браузерный zoom как
  дополнительный слой.
- **Авто-масштаб:** множить на `devicePixelRatio` (даёт двойное масштабирование
  при OS scaling 150–200%) vs **ограниченный auto только для нескейленных
  широких 4K/5K** при `devicePixelRatio <= 1.0`, иначе 1.0 (выбран) vs
  оставить auto=1.0 (не помогает на 4K при 100% scaling).
- **Индикация:** только SSE connection badge (недостаточно) vs только source
  cards на страницах (не видно с любой страницы) vs **постоянный header
  indicator (stream + source summary + counters) с раскрытием деталей** (выбран).
- **Счётчики:** серверные счётчики/новый endpoint (не нужны для UI-показа
  полученных обновлений, добавляют контракт) vs **клиентские счётчики по
  доставленным SSE-записям/батчам** (выбран); состояние источников и
  last-update берутся из существующей read-only модели/overview.

## Принятые решения

### 1. 4K и масштабирование шрифтов/иконок

- Добавить breakpoint `ultrawide` ≥2560 CSS px (4K/5K при 100%): sidebar
  260–300 px, auto-grid карточек до 4 колонок, графики/таблицы используют
  доступную ширину; `wide` 1600–2559 — до 3 колонок; `standard`
  1280–1599 — до 2; `compact` 1024–1279 — 1 колонка/свёрнутый sidebar.
  Ниже 1024 — best-effort fallback (без mobile UX).
- В профиль настроек добавить `ui.scale`: `"auto"` (default) или число
  `0.8..2.0` (шаг 0.05; UI показывает проценты/пресеты 100/125/150/175/200%).
  Применять как CSS custom property/root font scale: все типографика,
  отступы, высоты контролов, строки таблиц, sidebar и иконки используют
  `rem`/`em`; **не** использовать `transform: scale()` на странице.
- Иконки — только встроенные inline SVG (`currentColor`, размер `1em`/`rem`,
  без icon-font/CDN/растра); на 4K и при любом масштабе остаются чёткими.
  uPlot: размеры шрифтов осей/подписей и line-width берутся из scale-токенов,
  при смене scale перерисовываются без перезагрузки данных; canvas
  учитывает `devicePixelRatio`.
- `auto` scale: при `devicePixelRatio <= 1.0` и CSS-ширине экрана ≥2560 px
  вычислять `clamp(width / 2560, 1.0, 1.5)` (например 3840 → 1.5, 3200 →
  1.25, 2560 → 1.0); при `devicePixelRatio > 1.0` (OS/browser zoom или HiDPI
  scaling уже масштабируют CSS px) возвращать 1.0, чтобы не удваивать
  масштаб. Пересчитывать auto при resize/смене DPR; ручной выбор всегда
  приоритетнее. Layout при этом не ломается: grid min-width в `rem`,
  auto-fit/container queries, таблицы скроллятся внутри панели; на 1024 px с
  большим scale sidebar остаётся сворачиваемым.
- `ui.scale` входит в тот же версионированный `localStorage` профиль
  `nexigen.observe.ui.v1` (≤16 KiB) и валидируется как остальные поля;
  невалидное значение → `auto`. Меняется в Settings → Appearance (UI scale)
  с живым предпросмотром и Reset.

### 2. Индикация подключения/источников и счётчики обновлений

- **Постоянный header indicator** (виден на всех страницах, сжимается в
  popover на compact ширинах):
  1. **Stream/connection**: состояние браузер↔observe (`connecting`,
     `connected`, `reconnecting` с номером попытки/задержкой, `disconnected`,
     `unauthorized` с действием ввода токена, `offline/snapshot` badge);
     также последний SSE cursor/heartbeat/время последнего события.
  2. **Sources summary**: компактные статусы read-only источников observe:
     EM, PHM, SM, Recorder, Metrics, TimeBase, Host L1 (`/proc`/`/sys`), при
     наличии Bridge/Probe. Используются существующие состояния
     fresh/live/stale/absent/unavailable/conflict и `ObserveDegradation`;
     для локальных источников `/proc`/`/sys` показывается
     available/degraded/unavailable, а не фиктивное «connected». В
     offline/snapshot режиме live-источники помечаются unavailable/offline,
     не «connected». Для каждого источника доступны last update age
     (по серверным mono/UTC; при unresolved UTC — mono), TTL/причина
     stale/degradation; клик раскрывает подробности (без control-действий).
  3. **Update counters**: клиентские счётчики полученных через SSE/API
     обновлений с момента открытия страницы (не сохраняются в localStorage):
     `log_records`/`log_batches`, `metric_frames`/`metric_points`,
     `status/events`/`entity_deltas`, `observe_logs`, `gaps`, `resyncs`,
     `reconnects`, плюс `last_update_mono_ns`/возраст. Показывать totals и
     rate (обновлений/с за 5-секундное окно; окно/rate считаются по
     `performance.now()` только для UI-метринга, не как время событий).
     При reconnect totals не сбрасываются, gap/resync/reconnect считаются
     отдельно; при отсутствии источника/данных — `—`/unavailable, не
     фиктивный 0. Детализация по логам/метрикам доступна в Overview/
     Metrics/Console (Console — счётчик записей/батчей/переполнений ring).
- **Сервер/API:** новые счётчики не требуются — они считаются в UI по
  доставленным SSE-записям/батчам. Для глобальной сводки источников
  `GET /api/v1/overview` расширяется аддитивным read-only массивом `sources`
  (`id`, `state`, `fresh`, `last_update_mono_ns`, nullable
  `last_update_utc_ns`, `age_ms`/TTL-метаданные) из существующей live-модели;
  никаких новых write/control endpoint'ов.
- **UI/доступность/производительность:** числа обновляются throttled
  (не чаще ~1–2 Гц, чтобы не дёргать DOM на каждом событии); счётчики не
  вызывают layout thrash; `aria-live="polite"` только на смену
  connection/source state и gap/resync, не на каждый тик счётчика;
  статус передаётся текстом/иконкой+цветом (не только цветом), числа
  компактные (1.2k) с точным значением в tooltip/title; всё работает в
  offline/snapshot и при reduced-motion.

## Открытые вопросы

Нет; implementation-time детали (точные размеры/цветовые токены, порог
окна rate, конкретные SVG-иконки) остаются в задачах OpenSpec change.

## Следующий шаг

Обновить `openspec/changes/nexigen-observe/{proposal.md,design.md,tasks.md}`
и delta-спеки `observe/web-ui`/`observe/http-api` (4K/ultrawide + UI scale,
иконки, stream/source indicators, counters, overview `sources`), затем
синхронизировать `README.md`/`reasoning.md` идеи. Реализация — через
`/opsx-apply` после prerequisite changes.
