# observe/web-ui Specification

## Purpose

Defines the embedded English Web UI of `nexigen-observe`: read-only single-page assets without CDN or Node, responsive desktop layout, themes, client-local settings, the required pages and panels, desired-versus-actual and source-separated status presentation, UTC-unresolved time handling, offline reuse, and connection/resync/auth behavior.

## Requirements

### Requirement: Embedded English read-only single-page UI

The observer SHALL embed a single-page English Web UI and vendored lightweight chart library in the binary, served same-origin with no CDN, external fonts/network, Node runtime, or asset build step. It SHALL enforce a same-origin CSP and be read-only for observed processes, files, server config, and logs; only Settings controls may edit/reset browser-local `localStorage` UI preferences.

#### Scenario: UI loads without external network access

- **WHEN** a browser opens `/` while outbound network access is blocked
- **THEN** the page, styles, scripts, and chart assets load from the observer origin without external requests

#### Scenario: Assets are served with correct types

- **WHEN** the browser requests the HTML, JavaScript, CSS, and vendored chart files
- **THEN** each embedded asset is returned with its matching content type and cache headers

#### Scenario: No Node or asset build tooling is required

- **WHEN** the observer is built from a clean checkout
- **THEN** UI assets are embedded without invoking Node or downloading packages, and the vendored chart license is present

#### Scenario: No control actions exist

- **WHEN** an operator inspects every page and control
- **THEN** no UI control starts, stops, restarts, triggers, deletes, edits, or writes any observed process, platform file, log/ring entry, or server configuration

#### Scenario: Client preferences are not platform writes

- **WHEN** the operator changes or resets UI preferences in Settings
- **THEN** only the browser-local `nexigen.observe.ui.v1` storage entry changes, no HTTP write request is issued, and no observed process, file, log, or server config is modified

#### Scenario: Same-origin security headers apply

- **WHEN** the UI document is served
- **THEN** the response enforces a same-origin content security policy and nosniff/no-caching protections for API data

### Requirement: Required pages and navigation

The UI SHALL provide pages Overview; Host & Hardware with Interrupts & IRQ, Sensors/Power, and Inventory; Suites; App/Instance with Overview, Resources, Metrics, Logs, Events, Scheduling, Attempts, and Manifest; Scheduling & Affinity; Logs/Timeline; Sessions/Offline; Console (own bounded logs); and Settings (client-local UI preferences). Deep-link routes SHALL restore the selected page, suite, application, and panel, and missing selections SHALL show explicit unknown or not-found states.

#### Scenario: Every required page and panel is reachable

- **WHEN** an operator navigates the UI
- **THEN** every listed top-level page, Host & Hardware subsection, App/Instance tab, Console page, and Settings page is reachable and renders its data panels

#### Scenario: Deep links restore selection

- **WHEN** a URL naming a page, suite, application, and panel is opened directly
- **THEN** the UI selects those entities and displays the named panel

#### Scenario: Empty and unknown selections are explicit

- **WHEN** the observer has no suites or a route names an unknown suite or application
- **THEN** the UI shows an explicit empty or not-found state without breaking navigation

### Requirement: Responsive desktop and laptop layout

The UI SHALL support desktop/laptop viewports ≥1024 CSS px with HiDPI/zoom, breakpoints ultrawide ≥2560, wide 1600–2559, standard 1280–1599, compact 1024–1279; below 1024 best-effort degradation without mobile UX. It SHALL use CSS Grid/Flex, `clamp`/`rem`/`100dvh`, container queries, auto-fit panels/charts, collapsible sidebar/drawer, table-internal scroll, sticky headers, system fonts, `prefers-reduced-motion`, and throttled `ResizeObserver` uPlot resizing without data reload.

#### Scenario: Breakpoints adapt layout without clipping actions

- **WHEN** the UI is viewed at 1024, 1280, 1366, 1920, 2560, and 3840 CSS px widths
- **THEN** navigation switches between compact collapsible/overlay sidebar and persistent sidebar, panels/charts auto-fit in 1–4 columns including the ultrawide/4K layout, toolbars wrap, and critical actions remain visible without page-level horizontal overflow

#### Scenario: HiDPI and browser zoom keep charts sized

- **WHEN** the viewport changes via browser zoom/HiDPI or sidebar toggle while charts are open
- **THEN** `ResizeObserver` updates uPlot sizes on the next animation frame without reloading series data, hidden containers defer resizing, and observers are removed on route teardown

#### Scenario: Narrow fallback degrades gracefully

- **WHEN** the CSS viewport is below 1024 px
- **THEN** the UI renders a best-effort single-column/scrollable layout with no mobile-only requirements and no clipped critical controls

#### Scenario: Motion and external resources are constrained

- **WHEN** `prefers-reduced-motion` is set or the page is inspected for assets
- **THEN** nonessential animation is disabled, only system fonts and embedded/self-origin assets are used, and tables/code scroll horizontally inside their panels

### Requirement: 4K and UI scaling

The UI SHALL support 4K/5K desktops with `ui.scale` preference `"auto"` or numeric 0.8–2.0 (step 0.05; presets to 200%). Scale SHALL apply via root font scale/`rem`/`em`/CSS custom properties to typography, spacing, controls, tables, sidebar and inline SVG icons (`currentColor`, `1em`, no icon fonts/raster/CDN), never via page `transform: scale()`; uPlot font/line tokens SHALL redraw without data reload and respect `devicePixelRatio`.

#### Scenario: Auto scale handles unscaled 4K without double scaling

- **WHEN** `ui.scale` is `auto` on an unscaled 4K/5K viewport (`devicePixelRatio <= 1.0`, width ≥2560) or on an OS/browser-scaled viewport (`devicePixelRatio > 1.0`)
- **THEN** auto computes `clamp(width/2560, 1.0, 1.5)` (3840 → 1.5, 3200 → 1.25, 2560 → 1.0) for the unscaled case, returns 1.0 when DPR > 1.0, and recomputes on resize/DPR change only while auto

#### Scenario: Explicit scale resizes fonts, icons, and charts

- **WHEN** the operator selects a scale such as 125%, 150%, or 200% in Settings
- **THEN** fonts, inline SVG icons, spacing, controls, tables, sidebar, and uPlot labels resize through rem/em tokens without page transform blur, the layout remains usable with auto-fit/collapsible sidebar, and the value persists across reload

#### Scenario: 4K assets stay crisp without external resources

- **WHEN** the UI is inspected at 3840×2160 CSS/device pixels
- **THEN** icons are inline vector SVG, charts render at devicePixelRatio resolution, no raster icon/CDN/external font is loaded, and ultrawide grids use up to 4 columns without clipping actions

#### Scenario: Invalid scale falls back to auto

- **WHEN** the stored `ui.scale` is wrong-typed, outside 0.8–2.0, or not `"auto"`
- **THEN** the scale falls back to `"auto"` while valid sibling preferences still apply

### Requirement: Theme selection

The UI SHALL support theme preference `auto|dark|light`, defaulting to `auto` (`prefers-color-scheme`). Themes SHALL use embedded CSS custom properties, system fonts, no external assets, preserve status contrast, and redraw uPlot colors on change; persisted theme SHALL apply before first paint through an external CSP-compatible embedded script (no inline script).

#### Scenario: Auto theme follows operating preference

- **WHEN** theme is `auto` and the OS/browser switches between light and dark color schemes
- **THEN** the UI uses the corresponding palette and status colors remain readable

#### Scenario: Explicit theme overrides and persists

- **WHEN** the operator selects `dark` or `light` in Settings and reloads the page
- **THEN** the chosen palette applies before first paint without a flash and persists in the UI preferences profile

#### Scenario: Theme application respects CSP

- **WHEN** the HTML document and scripts are inspected under `script-src 'self'`
- **THEN** early theme application uses only an embedded self-origin script with no inline script/style and no external request, and setting theme redraws open uPlot charts

### Requirement: Client-local preferences profile

The UI SHALL persist only non-sensitive presentation preferences in browser `localStorage` key `nexigen.observe.ui.v1` as versioned JSON ≤16 KiB (`version`, `theme`, `density`, `ui.scale`, `sidebar.mode`, `charts.columns`, `tables.page_size`, `console.min_level`, `console.autoscroll`). It SHALL validate fields, fall back to defaults/in-memory on corrupt/blocked storage, debounce writes, sync via `storage` events, and never store tokens, secrets, or server config.

#### Scenario: Preferences survive reload

- **WHEN** the operator changes theme, density, UI scale, sidebar mode, chart columns, table page size, console level, or autoscroll and reloads
- **THEN** the normalized profile is restored and applied immediately to the UI

#### Scenario: Corrupt or unknown profile falls back safely

- **WHEN** stored JSON is malformed, not an object, or has an unsupported version
- **THEN** all preferences fall back to defaults without throwing and the Settings page remains usable

#### Scenario: Invalid fields and unknown keys are bounded

- **WHEN** the stored profile contains an unknown key, wrong type, invalid enum, or out-of-range page size
- **THEN** unknown keys are ignored, each invalid field resets to its default, and valid sibling preferences still apply

#### Scenario: Blocked storage degrades to memory

- **WHEN** `localStorage` access throws `SecurityError` or writes fail with `QuotaExceededError`
- **THEN** the UI keeps working with in-memory preferences, shows a dismissible `settings not saved` notice, and does not fail normal pages/API calls

#### Scenario: Cross-tab updates and reset

- **WHEN** another tab updates the profile or the operator presses Reset to defaults
- **THEN** open tabs apply the `storage` event update, or Reset clears the key and restores all defaults; no server/observed state is touched

#### Scenario: Secrets never enter preferences

- **WHEN** the profile and `localStorage` contents are inspected while a token is configured
- **THEN** no auth token, path, username, or secret is present and token handling remains memory/`sessionStorage` only

### Requirement: Settings page and state precedence

The UI SHALL provide a top-level `#/settings` Settings page with Appearance, Layout, Console, Connection, and Reset to defaults sections. Changes SHALL apply immediately and affect only browser-local preferences, never calling a write API or mutating observed processes, files, logs, or server config. URL hash/history SHALL own page/entity/panel/filter state with precedence URL > saved preference > auto/default; last page/entity SHALL not auto-restore.

#### Scenario: Settings page exposes required sections

- **WHEN** the operator opens `#/settings` or navigates from the main menu
- **THEN** Appearance (theme, density, UI scale), Layout (sidebar mode, chart columns, table page size), Console (min level, autoscroll), Connection (read-only connection/server info, source summary, logout), and Reset to defaults are available

#### Scenario: Settings apply immediately without Save

- **WHEN** a preference control changes
- **THEN** the presentation updates immediately, the profile write is debounced, no Save button is required, and no HTTP write request or observed state change occurs

#### Scenario: URL state wins over saved preferences

- **WHEN** a deep link names a page/suite/app/panel or filter while saved preferences specify different presentation settings
- **THEN** the URL-selected page/entity/panel/filter is shown, saved presentation preferences still apply, and reload without a hash does not resurrect the previous entity/page

#### Scenario: Reset and logout remain separate

- **WHEN** the operator presses Reset to defaults or logs out
- **THEN** Reset clears only UI preferences; logout clears only the auth token according to the auth rule, and neither touches the other

### Requirement: Stream and source indicators

The UI SHALL show an always-visible header indicator for browser↔observer SSE state (`connecting|connected|reconnecting|disconnected|unauthorized|offline/snapshot`) with reconnect attempt/delay/cursor, and a compact read-only source summary for EM/PHM/SM/Recorder/Metrics/TimeBase/Host L1/optional Bridge/Probe using existing fresh/stale/absent/unavailable/conflict states and server-mono/UTC last-update age (mono if UTC unresolved). Clicking expands details without control actions.

#### Scenario: Stream state is always visible and transitions are explicit

- **WHEN** the SSE stream opens, drops, retries, receives 401, or the server runs offline/snapshot mode
- **THEN** the header indicator shows the matching state with reconnect attempt/delay or auth prompt/offline badge on every page, and recovers to `connected` after successful reconnect/resubscribe

#### Scenario: Source summary preserves real source semantics

- **WHEN** the overview/live model reports EM/PHM/SM/Recorder/Metrics/TimeBase/Host L1/Bridge/Probe states
- **THEN** the header summary distinguishes fresh/live, stale, absent, unavailable, conflict, and degradations; local `/proc`/`/sys` sources use available/degraded/unavailable rather than fake `connected`, and offline/snapshot live sources render unavailable/offline

#### Scenario: Source and stream details are inspectable and accessible

- **WHEN** the operator expands the indicator or a source becomes stale/unavailable/conflicted
- **THEN** details show last-update age from server mono/UTC (mono when unresolved), TTL/degradation reason, and state text+icon+color (not color alone); `aria-live="polite"` announces only state transitions and no control/write action is offered

### Requirement: Update counters

The UI SHALL show client-side update counters since page open (not persisted) for `log_records`/`log_batches`, `metric_frames`/`metric_points`, `status/events`/`entity_deltas`, `observe_logs`, `gaps`, `resyncs`, and `reconnects`, with totals and a 5-second rate (`performance.now()` only for metering, never event time). Reconnect SHALL NOT reset totals; gap/resync/reconnect stay separate; absent data shows `—`/unavailable, not zero; DOM updates are throttled with details on Metrics/Console.

#### Scenario: Counters track delivered updates

- **WHEN** SSE `log_batch`, `metric_batch`, entity/event/status, and `observe_log` updates arrive
- **THEN** the corresponding totals/rates advance from delivered records/points/batches, last-update uses server mono/UTC, and Metrics/Console show detailed counters while reload starts new page-session counters

#### Scenario: Reconnect and gaps remain separate from totals

- **WHEN** the SSE client reconnects or receives `gap`/`resync_required`
- **THEN** existing totals are preserved, reconnect/gap/resync counters increase separately, and resync snapshot records are not silently counted as live updates

#### Scenario: Absent data is not shown as zero

- **WHEN** a source or stream is unavailable/offline or no rate samples exist yet
- **THEN** the dashboard shows `—`/unavailable for that counter/rate instead of a fabricated zero and keeps already known totals honest

#### Scenario: Counter rendering is throttled and accessible

- **WHEN** updates arrive in a burst
- **THEN** DOM text updates are throttled (~1–2 Hz), rates use a 5-second window with `performance.now()` only for metering, `aria-live` does not fire per tick, and numbers remain readable with exact values in tooltips/titles

### Requirement: In-app Console page

The UI SHALL provide a read-only Console page fed by `/api/v1/observe/logs` and `observe_log` SSE events. It SHALL show observe's own bounded log records with level filter, pause/autoscroll, source line/message, explicit empty/overflow/gap/resync state, and UTC-unresolved mono time; it SHALL NOT provide clear, delete, edit, or configuration-write controls and SHALL use the same auth/TLS header flow as other pages.

#### Scenario: Console shows observe logs with filter and autoscroll

- **WHEN** observe emits runtime logs and the Console page is open with autoscroll enabled
- **THEN** new records appear in order with level and source line, and changing the level filter shows only records at or above the selected severity

#### Scenario: Pause and filter are client-side only

- **WHEN** the operator pauses autoscroll or changes the level filter
- **THEN** the request/stream state on the server is unchanged and no log file/ring entry is modified or deleted

#### Scenario: Overflow or disconnect shows explicit resync state

- **WHEN** the console cursor falls behind the bounded ring or the SSE stream receives `gap`/`resync_required`
- **THEN** the UI shows the gap/resync state and refetches `/api/v1/observe/logs` without silently omitting records

#### Scenario: Console remains read-only

- **WHEN** the operator inspects the Console page and network requests
- **THEN** no clear, delete, edit, or write control exists and only GET requests are issued through the standard auth header flow

### Requirement: Desired-versus-actual and source-separated status presentation

The UI SHALL show desired versus actual scheduling and limits with source and mismatch indication; liveness and health sources separately (EM state/snapshot freshness, `/proc`, PHM supervision/health/checkpoint freshness, derived liveness); conflicts, stale, and unavailable values explicitly; checkpoint age and accepted count without a `stalled` label; and application phase only from EM. PHM unavailable SHALL NOT render as healthy.

#### Scenario: Scheduling mismatch shows both values

- **WHEN** a process's desired affinity, policy, priority, or limit differs from the actual `/proc`, cgroup, or report value
- **THEN** the Scheduling & Affinity and app Scheduling views show both values with sources and highlight the mismatch

#### Scenario: Sources are shown separately

- **WHEN** an application or daemon overview is displayed
- **THEN** EM snapshot freshness, `/proc` identity, PHM supervision/health/checkpoint freshness, and derived liveness appear as separate items

#### Scenario: Conflict, stale, and unavailable are distinct

- **WHEN** liveness sources disagree or a source is stale or unavailable
- **THEN** the UI displays the corresponding `conflict`, `stale`, or `unavailable` state with the affected source

#### Scenario: Checkpoint age replaces stall thresholds

- **WHEN** a supervised application has checkpoint information
- **THEN** the UI shows `last_checkpoint_age_ms` and `checkpoints_accepted_total`, de-emphasizes age when suspended, and never invents a `stalled` state

#### Scenario: PHM unavailable never appears healthy

- **WHEN** PHM status is unavailable
- **THEN** supervision/health/checkpoint panels show unavailable and do not display an `Ok` or healthy result

### Requirement: Metric statistics, labels, and gap display

The UI SHALL display metric series with their bounded labels, current/last value, optional `DescriptiveStatistics` min/max/mean/stddev/count summaries, and explicit stale/unavailable/gap states. It SHALL NOT present empty-window zero statistics as valid values and SHALL distinguish bridge-produced host metrics from local L1 detail snapshots.

#### Scenario: Statistics panels show current and window summary

- **WHEN** a `DescriptiveStatistics` series with `count > 0` is displayed
- **THEN** the UI shows `last_value` as current plus min/max/mean/stddev/count and labels from the frame

#### Scenario: Empty window and gaps are explicit

- **WHEN** `count == 0` or a validity gap frame arrives
- **THEN** the UI renders unavailable/gap state rather than plotting fabricated zero values as live samples

### Requirement: UTC-unresolved time display

The UI SHALL render UTC timestamps only from server-supplied UTC time-base values and SHALL label time base loss or stale state as UTC unresolved. While UTC is unresolved the UI SHALL display `mono_ns` values and monotonic ages without deriving wall-clock time from the browser clock, and SHALL expose raw monotonic values in tooltips or detail views.

#### Scenario: Unresolved UTC uses no browser clock

- **WHEN** a series or event arrives while the time base is lost and UTC is unresolved
- **THEN** the UI labels time as UTC unresolved and shows monotonic timestamps/ages without calling the browser wall clock

#### Scenario: Resolved UTC uses server time base

- **WHEN** the time base is fresh and resolves UTC
- **THEN** the UI displays UTC values derived from the server time base metadata and sample timestamps

#### Scenario: Time-base loss updates existing views

- **WHEN** the time base transitions from ready to lost while a page is open
- **THEN** the UI switches to the UTC-unresolved label and keeps monotonic data visible

#### Scenario: Raw monotonic values remain inspectable

- **WHEN** a user inspects a sample, log, or event time
- **THEN** the raw `mono_ns` value is available in a detail view or tooltip

### Requirement: Offline mode and sessions reuse the same UI

Offline mode SHALL use the same UI pages and API routes as live mode, marking the source as offline and showing live-only panels as unavailable rather than failed. The Sessions/Offline page SHALL list durable sessions and artifacts, open them read-only, and display source gaps and data boundaries without requiring COM or live daemons.

#### Scenario: Offline uses the same pages

- **WHEN** the UI connects to an observer in offline mode
- **THEN** the same Overview, Host, Suites, App/Instance, Scheduling, Logs/Timeline, and Sessions pages render from durable artifacts with an offline source badge

#### Scenario: Live-only panels degrade cleanly

- **WHEN** an offline session has no live status or shared-memory time base
- **THEN** live-only panels show unavailable rather than an error page and durable metrics/logs/sessions remain usable

#### Scenario: Session list opens read-only

- **WHEN** the operator opens Sessions/Offline and selects a session or artifact
- **THEN** its metadata, gaps, and available history are displayed and no file is modified

### Requirement: Connection, resync, and authentication UX

The UI SHALL show SSE connection state, reconnect with bounded backoff using the last event cursor, and on `gap` or `resync_required` refetch a consistent snapshot before resuming so duplicate or missing records are not silently hidden. On `401` it SHALL prompt for a token, keep the token out of URLs, and clear it on disconnect or logout.

#### Scenario: Disconnection is visible and retried

- **WHEN** the SSE connection drops while a page is open
- **THEN** the UI shows a disconnected state and retries with bounded backoff from the last received cursor

#### Scenario: Gap triggers resync

- **WHEN** the UI receives `gap` or `resync_required`
- **THEN** it fetches a consistent snapshot and resumes streaming without silently omitting or duplicating records

#### Scenario: Authentication prompt keeps token out of URLs

- **WHEN** the API returns `401`
- **THEN** the UI prompts for a token, stores it only in memory or session storage, sends it in the authorization header, and never places it in a URL

#### Scenario: Token is cleared on logout or disconnect

- **WHEN** the user logs out or the session is cleared
- **THEN** the stored token is removed and protected routes require a new token
