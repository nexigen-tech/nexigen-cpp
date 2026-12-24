# Spec Delta

## Purpose

Defines the embedded English Web UI of `nexigen-observe`: read-only single-page assets without CDN or Node, the required pages and panels, desired-versus-actual and source-separated status presentation, UTC-unresolved time handling, offline reuse, and connection/resync/auth behavior.

## ADDED Requirements

### Requirement: Embedded English read-only single-page UI

The observer SHALL embed a single-page English Web UI and its vendored lightweight chart library in the binary, served from the same origin with no CDN, external fonts, external network requests, Node runtime, or asset build step. The UI SHALL be read-only with no start, stop, restart, trigger, delete, edit, or write controls, and SHALL enforce a same-origin content security policy.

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
- **THEN** no UI control starts, stops, restarts, triggers, deletes, edits, or writes any process, file, or configuration

#### Scenario: Same-origin security headers apply

- **WHEN** the UI document is served
- **THEN** the response enforces a same-origin content security policy and nosniff/no-caching protections for API data

### Requirement: Required pages and navigation

The UI SHALL provide pages Overview; Host & Hardware with Interrupts & IRQ, Sensors/Power, and Inventory; Suites; App/Instance with Overview, Resources, Metrics, Logs, Events, Scheduling, Attempts, and Manifest; Scheduling & Affinity; Logs/Timeline; and Sessions/Offline. Deep-link routes SHALL restore the selected page, suite, application, and panel, and missing selections SHALL show explicit unknown or not-found states.

#### Scenario: Every required page and panel is reachable

- **WHEN** an operator navigates the UI
- **THEN** every listed top-level page, Host & Hardware subsection, and App/Instance tab is reachable and renders its data panels

#### Scenario: Deep links restore selection

- **WHEN** a URL naming a page, suite, application, and panel is opened directly
- **THEN** the UI selects those entities and displays the named panel

#### Scenario: Empty and unknown selections are explicit

- **WHEN** the observer has no suites or a route names an unknown suite or application
- **THEN** the UI shows an explicit empty or not-found state without breaking navigation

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
