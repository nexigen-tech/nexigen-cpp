// nexigen-observe — read-only single-page application (vanilla ES2022 modules).
import {
  DEFAULT_PREFS,
  PreferenceStore,
  applyPrefsToDocument,
  resolveScale,
} from "./settings.js";
import { formatTimeValue, formatAge, timeBaseLabel, timeBaseResolved } from "./time.js";
import { COUNTER_KEYS, UpdateCounters, ThrottledRenderer } from "./counters.js";
import { createChart } from "./charts.js";

// Routes and labels: Overview; Host & Hardware (Interrupts & IRQ, Sensors / Power, Inventory);
// Suites; App/Instance (Overview, Resources, Metrics, Logs, Events, Scheduling, Attempts,
// Manifest); Scheduling & Affinity; Logs / Timeline; Sessions / Offline; Console; Settings.
// Status semantics: PHM unavailable, UTC unresolved, chart columns, table page size,
// desired versus actual with mismatch highlighting and source labels.
const TOKEN_KEY = "nexigen.observe.auth.token";
const LEVELS = ["verbose", "debug", "info", "warning", "error", "fatal"];
const SCALE_PRESETS = [100, 125, 150, 175, 200];

const state = {
  token: null,
  timeBase: { resolved: false, status: "unavailable", sync_mode: "standalone" },
  overview: null,
  streamState: "connecting",
  streamAttempt: 0,
  mode: "live",
  sourceExpanded: null,
  streamDetail: "",
  lastEventId: null,
  counters: new UpdateCounters(),
  consoleRecords: [],
  consoleAfterSeq: 0,
  consolePaused: false,
  consoleGap: null,
  charts: [],
  pageData: {},
  route: { page: "overview", tabs: [] },
};

let prefsStore = null;
let stopStream = null;
let currentRenderToken = 0;

function el(id) {
  return document.getElementById(id);
}

function escapeHtml(value) {
  return String(value === null || value === undefined ? "" : value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#39;");
}

function readToken() {
  try {
    return window.sessionStorage.getItem(TOKEN_KEY);
  } catch (error) {
    return null;
  }
}

function writeToken(token) {
  state.token = token || null;
  try {
    if (token) window.sessionStorage.setItem(TOKEN_KEY, token);
    else window.sessionStorage.removeItem(TOKEN_KEY);
  } catch (error) {
    /* memory-only token fallback */
  }
}

function promptToken() {
  const token = window.prompt("Authorization token (sent only in the Authorization header):");
  if (token) {
    writeToken(token.trim());
    return true;
  }
  return false;
}

function logoutToken() {
  writeToken(null);
  state.streamDetail = "logged out";
  renderHeader();
  connectStream();
}

async function apiGet(path, params = {}) {
  const query = new URLSearchParams();
  for (const [key, value] of Object.entries(params)) {
    if (value !== null && value !== undefined && value !== "") query.set(key, String(value));
  }
  const url = query.toString() ? path + "?" + query.toString() : path;
  const headers = {};
  if (state.token) headers.Authorization = "Bearer " + state.token;
  let response = await fetch(url, { headers, cache: "no-store" });
  if (response.status === 401 && promptToken()) {
    headers.Authorization = "Bearer " + state.token;
    response = await fetch(url, { headers, cache: "no-store" });
  }
  if (response.status === 401) {
    setStreamState("unauthorized", "token required");
    throw new Error("unauthorized");
  }
  if (!response.ok) {
    let message = "HTTP " + response.status;
    try {
      const body = await response.json();
      if (body && body.message) message = body.message;
    } catch (error) {
      /* bounded error fallback */
    }
    throw new Error(message);
  }
  return response.json();
}

function setStreamState(next, detail = "") {
  const changed = state.streamState !== next;
  state.streamState = next;
  state.streamDetail = detail;
  const indicator = el("stream-indicator");
  if (indicator) {
    indicator.setAttribute("data-state", next);
    indicator.setAttribute("aria-live", changed ? "polite" : "off");
  }
  renderHeader();
}

function effectiveScale() {
  const prefs = prefsStore.get();
  return resolveScale(prefs.ui.scale, window.innerWidth || 1024, window.devicePixelRatio || 1);
}

function applyPreferences() {
  const prefs = prefsStore.get();
  const scale = effectiveScale();
  applyPrefsToDocument(prefs, scale);
  const columns = prefs.charts.columns === "auto" ? "auto-fit" : prefs.charts.columns;
  document.documentElement.style.setProperty("--chart-columns", columns);
  for (const chart of state.charts) chart.refreshTheme();
}

function renderHeader() {
  const stateText = el("stream-state-text");
  const detail = el("stream-detail");
  if (stateText) stateText.textContent = state.streamState;
  if (detail) {
    let text = state.streamDetail;
    if (state.streamState === "reconnecting") {
      text = "attempt " + state.streamAttempt + " / delay " + state.streamDelayMs + "ms" +
        (state.lastEventId ? " / cursor " + state.lastEventId : "");
    } else if (state.lastEventId) {
      text = (text ? text + " / " : "") + "cursor " + state.lastEventId;
    }
    detail.textContent = text;
  }
  const offline = el("offline-badge");
  if (offline) offline.hidden = !(state.streamState === "offline/snapshot" ||
    (state.overview && state.overview.mode === "offline"));
  const summary = el("source-summary");
  if (summary) {
    const sources = (state.overview && state.overview.sources) || [];
    summary.innerHTML = sources.map((source) => {
      const resolved = timeBaseResolved(state.timeBase);
      const age = formatAge(source.age_ns, resolved);
      const state_ = escapeHtml(source.state);
      const expanded = state.sourceExpanded === source.id;
      return '<button type="button" class="chip source-chip state-' + state_ +
        '" data-source-id="' + escapeHtml(source.id) + '" aria-expanded="' +
        (expanded ? "true" : "false") + '" title="' +
        escapeHtml(source.id + " last update mono=" + source.last_update_mono_ns +
          " ttl=" + source.ttl_ns + " " + (source.degradation || "")) + '">' +
        '<span class="chip-icon" aria-hidden="true">●</span>' +
        escapeHtml(source.id) + ": " + state_ + " (" + escapeHtml(age) + ")" + "</button>";
    }).join("");
  }
  renderSourceDetails();
  renderCounters();
}

function renderSourceDetails() {
  const target = el("source-details");
  if (!target) return;
  if (!state.sourceExpanded) {
    target.hidden = true;
    target.innerHTML = "";
    return;
  }
  const sources = (state.overview && state.overview.sources) || [];
  const source = sources.find((item) => item.id === state.sourceExpanded);
  if (!source) {
    target.hidden = true;
    return;
  }
  const resolved = timeBaseResolved(state.timeBase);
  const age = formatAge(source.age_ns, resolved);
  const monoText = formatTimeValue(source.last_update_mono_ns, source.last_update_utc_ns,
    state.timeBase);
  target.hidden = false;
  target.innerHTML = "<pre>" + escapeHtml(JSON.stringify({
    id: source.id,
    state: source.state,
    fresh: source.fresh,
    last_update_mono_ns: source.last_update_mono_ns,
    last_update_utc_ns: source.last_update_utc_ns,
    last_update: monoText.text,
    age: age,
    ttl_ns: source.ttl_ns,
    degradation: source.degradation || "",
    read_only: source.read_only,
  }, null, 2)) + "</pre>";
}

function counterLastUpdate() {
  if (state.counters.lastUpdateMono === null || state.counters.lastUpdateMono === undefined) {
    return "—";
  }
  return formatTimeValue(state.counters.lastUpdateMono, null, state.timeBase).text;
}

function counterDetailHtml() {
  return COUNTER_KEYS.map((key) =>
    '<span class="counter" title="' + key + ' total=' + state.counters.display(key) + '">' +
    escapeHtml(key) + ": " + escapeHtml(state.counters.display(key)) + "</span>").join("");
}

const renderCounters = new ThrottledRenderer(() => {
  const target = el("update-counters");
  if (!target) return;
  const keys = ["log_records", "metric_frames", "status_events", "observe_logs", "gaps",
    "resyncs", "reconnects"];
  target.innerHTML = '<span class="counter">last update: ' + escapeHtml(counterLastUpdate()) +
    "</span>" + keys.map((key) =>
    '<span class="counter" title="' + key + ' total=' + state.counters.display(key) + '">' +
    escapeHtml(key) + ": " + escapeHtml(state.counters.display(key)) + "</span>").join("");
  const detail = el("counter-detail");
  if (detail) {
    detail.innerHTML = '<span class="counter">last update: ' + escapeHtml(counterLastUpdate()) +
      "</span>" + counterDetailHtml();
  }
}, 700);

function renderCounters() {
  renderCounters.request();
}

function teardownCharts() {
  for (const chart of state.charts) chart.destroy();
  state.charts = [];
}

function mountMetricCharts() {
  const series = state.pageData.metrics || [];
  for (const container of document.querySelectorAll(".chart-container[data-metric]")) {
    const key = container.getAttribute("data-metric");
    const item = series.find((entry) => entry.key === key);
    const points = item && item.series ? item.series : null;
    if (!points || !Array.isArray(points.values) || points.values.length === 0) {
      container.innerHTML = '<p class="empty-state">No chart samples available.</p>';
      continue;
    }
    const x = (points.t_mono_ns || []).map((value) => Number(value) / 1e9);
    const chart = createChart(container, {
      data: [x, points.values.map((value) => Number(value))],
      label: item.metric || key,
    });
    state.charts.push(chart);
  }
}

function parseRoute() {
  const hash = window.location.hash || "#/overview";
  const cleaned = hash.replace(/^#\/?/, "");
  const parts = cleaned.split("/").filter((part) => part.length > 0)
    .map((part) => decodeURIComponent(part));
  if (parts.length === 0) return { page: "overview", tabs: [] };
  if (parts[0] === "host") {
    return { page: "host", tabs: parts.length > 1 ? [parts[1]] : ["interrupts"] };
  }
  if (parts[0] === "suites") {
    if (parts.length >= 5 && parts[2] === "apps") {
      return { page: "app", suite: parts[1], app: parts[3], tabs: [parts[4]] };
    }
    if (parts.length >= 2) return { page: "suite", suite: parts[1], tabs: [] };
    return { page: "suites", tabs: [] };
  }
  if (parts[0] === "sessions") {
    return { page: "sessions", session: parts[1] || null, tabs: [] };
  }
  const known = ["overview", "scheduling", "logs", "console", "settings"];
  if (known.includes(parts[0])) return { page: parts[0], tabs: parts.slice(1) };
  return { page: "not-found", route: cleaned, tabs: [] };
}

function linkTo(hash, label) {
  return '<a class="tab-link" href="#/' + hash + '">' + escapeHtml(label) + "</a>";
}

function renderTabs(items, current) {
  return '<div class="tabs" role="tablist">' + items.map((item) =>
    '<a role="tab" class="tab' + (item.id === current ? " active" : "") +
    '" href="' + item.href + '">' + escapeHtml(item.label) + "</a>").join("") + "</div>";
}

function fact(label, value, source) {
  return '<div class="fact"><div class="fact-label">' + escapeHtml(label) +
    '</div><div class="fact-value">' + escapeHtml(value === null || value === undefined ? "unavailable" : value) +
    (source ? '<span class="fact-source">' + escapeHtml(source) + "</span>" : "") + "</div></div>";
}

function renderLivenessCard(app) {
  const resolved = timeBaseResolved(state.timeBase);
  const checkpointAge = app.last_checkpoint_age_ms === null || app.last_checkpoint_age_ms === undefined
    ? "unavailable" : app.last_checkpoint_age_ms + " ms";
  return '<section class="panel source-card" data-subject="' + escapeHtml(app.subject) + '">' +
    "<h3>" + escapeHtml(app.subject) + ' <span class="state-chip state-' + escapeHtml(app.state) +
    '">' + escapeHtml(app.state) + "</span></h3>" +
    fact("application phase (EM only)", app.application_phase, "EM") +
    fact("derived liveness", app.state, "derived") +
    fact("EM state", app.em_state || "unavailable", "EM " + (app.em_fresh ? "fresh" : "stale")) +
    fact("/proc identity", app.proc_present ? "present" : (app.proc_readable ? "absent" : "unavailable"), "/proc") +
    fact("PHM supervision", app.phm_supervised ? app.supervision : app.supervision || "not_supervised", "PHM") +
    fact("PHM health", app.phm_fresh ? app.health : "unavailable", "PHM" + (app.health_reported ? " reported" : "")) +
    fact("claim verified", app.claim_verified ? "yes" : "no", "PHM") +
    fact("checkpoint age", checkpointAge + (app.suspended ? " (suspended)" : ""), "PHM") +
    fact("checkpoint accepted total", app.checkpoints_accepted_total, "PHM") +
    '<div class="degradations">' + (app.degradations || []).map((d) =>
      '<span class="chip degradation">' + escapeHtml(d) + "</span>").join("") + "</div>" +
    "</section>";
}

function renderOverview(data) {
  const apps = data.apps || [];
  const sources = data.sources || [];
  const degradations = data.degradations || [];
  return '<div class="page-header"><h1>Overview</h1>' +
    '<p class="muted">' + escapeHtml(timeBaseLabel(state.timeBase)) + "</p></div>" +
    '<section class="panel"><h2>Sources</h2><div class="grid-cards">' + sources.map((source) =>
      '<div class="fact"><div class="fact-label">' + escapeHtml(source.id) + "</div>" +
      '<div class="fact-value">' + escapeHtml(source.state) + " " +
      '<span class="fact-source">' + escapeHtml(formatAge(source.age_ns, timeBaseResolved(state.timeBase))) +
      "</span></div></div>").join("") + "</div></section>" +
    '<section class="panel"><h2>SM groups</h2>' +
    ((data.sm && data.sm.groups && data.sm.groups.length) ?
      '<p class="muted">state: ' + escapeHtml(data.sm.state || "unavailable") + "</p>" +
      '<div class="grid-cards">' + data.sm.groups.map((group) =>
        '<div class="fact"><div class="fact-label">' + escapeHtml(group.name) +
        '</div><div class="fact-value">' + escapeHtml(group.state) +
        '<span class="fact-source">' + (group.stale ? "stale" : "SM") + "</span></div></div>").join("") +
      "</div>" : '<p class="empty-state">No SM group states available.</p>') +
    "</section>" +
    '<section class="panel"><h2>Degradations and health causes</h2>' +
    (degradations.length ? degradations.map((d) => '<span class="chip degradation">' + escapeHtml(d) +
      "</span>").join("") : '<span class="muted">none</span>') + "</section>" +
    '<section class="panel"><h2>Applications</h2>' +
    (apps.length ? '<div class="grid-cards">' + apps.map(renderLivenessCard).join("") + "</div>" :
      '<p class="empty-state">No applications reported by EM.</p>') + "</section>";
}

async function loadOverview() {
  const data = await apiGet("/api/v1/overview");
  await loadOverviewPayload(data);
}

async function loadOverviewPayload(data) {
  state.timeBase = data.time_base || state.timeBase;
  state.overview = data;
  if (data.mode === "offline" || data.mode === "snapshot") {
    state.mode = data.mode;
    if (state.streamState !== "offline/snapshot") setStreamState("offline/snapshot", data.mode);
  } else if (state.streamState === "offline/snapshot") {
    state.mode = data.mode || "live";
  }
  renderHeader();
  return data;
}

function renderHost(tab, data) {
  const tabs = [
    { id: "interrupts", label: "Interrupts & IRQ", href: "#/host/interrupts" },
    { id: "sensors", label: "Sensors / Power", href: "#/host/sensors" },
    { id: "inventory", label: "Inventory", href: "#/host/inventory" },
  ];
  const section = data[tab] || data.host || {};
  const warnings = (data.warnings || []).map((warning) =>
    '<li><span class="chip warning">' + escapeHtml(warning.kind) + "</span> " +
    escapeHtml(warning.subject) + " — " + escapeHtml(warning.detail) + "</li>").join("");
  const sources = (data.sources || []).map((source) =>
    '<tr><td>' + escapeHtml(source.id) + "</td><td>" + escapeHtml(source.path) +
    "</td><td>" + escapeHtml(source.available ? "available" : source.error_class) +
    "</td><td>" + escapeHtml(source.detail) + "</td></tr>").join("");
  return '<div class="page-header"><h1>Host &amp; Hardware</h1></div>' +
    renderTabs(tabs, tab) +
    '<section class="panel"><h2>' + escapeHtml(tabs.find((t) => t.id === tab)?.label || tab) +
    "</h2><pre class=\"code-block\">" + escapeHtml(JSON.stringify(section, null, 2)) + "</pre></section>" +
    '<section class="panel"><h2>Host warnings</h2><ul class="plain-list">' +
    (warnings || '<li class="muted">none</li>') + "</ul></section>" +
    '<section class="panel table-panel"><h2>Source availability</h2><table><thead><tr>' +
    "<th>Source</th><th>Path</th><th>State</th><th>Detail</th></tr></thead><tbody>" +
    (sources || '<tr><td colspan="4" class="empty-state">No host sources collected.</td></tr>') +
    "</tbody></table></section>";
}

function renderSuites(data) {
  const suites = data.suites || [];
  return '<div class="page-header"><h1>Suites</h1></div>' +
    (suites.length ? '<section class="panel table-panel"><table><thead><tr>' +
      "<th>Suite</th><th>Run</th><th>State</th><th>Applications</th></tr></thead><tbody>" +
      suites.map((suite) => '<tr><td><a href="#/suites/' + encodeURIComponent(suite.id) + '">' +
        escapeHtml(suite.id) + "</a></td><td>" + escapeHtml(suite.run_id) + "</td><td>" +
        escapeHtml(suite.suite_state) + "</td><td>" + escapeHtml(suite.app_count) + "</td></tr>").join("") +
      "</tbody></table></section>" : '<p class="empty-state">No suites observed.</p>');
}

function renderSuite(data) {
  const apps = data.apps || [];
  return '<div class="page-header"><h1>Suite ' + escapeHtml(data.id) + "</h1></div>" +
    '<section class="panel"><p>State: <span class="chip">' + escapeHtml(data.suite_state) +
    "</span></p><ul class=\"plain-list\">" + (apps.length ? apps.map((app) =>
      '<li><a href="#/suites/' + encodeURIComponent(data.id) + "/apps/" +
      encodeURIComponent(app.name) + '/overview">' + escapeHtml(app.name) +
      "</a> — " + escapeHtml(app.state) + ", phase " + escapeHtml(app.phase) +
      " </li>").join("") : '<li class="empty-state">No applications in this suite.</li>') +
    "</ul></section>";
}

function renderDesiredActual(row) {
  const desired = row.desired || {};
  const actual = row.actual || {};
  return '<tr class="' + (row.mismatch ? "mismatch-row" : "") + '"><td>' +
    escapeHtml(row.name || row.field || "") + "</td><td>" + escapeHtml(JSON.stringify(desired)) +
    '<span class="fact-source">' + escapeHtml(row.sources?.desired || "desired") + "</span></td><td>" +
    escapeHtml(actual === null || actual === undefined ? "unavailable" : JSON.stringify(actual)) +
    '<span class="fact-source">' + escapeHtml(row.sources?.actual || "actual") + "</span></td><td>" +
    (row.mismatch ? '<span class="chip mismatch">mismatch</span>' : '<span class="chip">match</span>') +
    "</td></tr>";
}

function renderApp(data, route) {
  const tabs = ["overview", "resources", "metrics", "logs", "events", "scheduling", "attempts", "manifest"];
  const labels = {
    overview: "Overview", resources: "Resources", metrics: "Metrics", logs: "Logs",
    events: "Events", scheduling: "Scheduling", attempts: "Attempts", manifest: "Manifest",
  };
  const base = "#/suites/" + encodeURIComponent(route.suite) + "/apps/" + encodeURIComponent(route.app);
  const tab = route.tabs[0] || "overview";
  const tabsHtml = renderTabs(
    tabs.map((id) => ({ id, label: labels[id], href: base + "/" + id })), tab);
  let body = "";
  if (data.derived_reason === undefined && Object.keys(data).length === 0) {
    return '<div class="page-header"><h1>Application not found</h1><p class="empty-state">' +
      escapeHtml(route.suite + " / " + route.app) + " is unknown.</p></div>";
  }
  if (tab === "overview") {
    body = '<div class="grid-cards">' + renderLivenessCard(data) + "</div>";
  } else if (tab === "resources") {
    body = '<section class="panel">' + fact("pid", data.pid, "EM") +
      fact("attempt", data.attempt, "EM") + fact("restarts used", data.restarts_used, "EM") +
      '<pre class="code-block">' + escapeHtml(JSON.stringify(data.resources || {}, null, 2)) +
      "</pre></section>";
  } else if (tab === "metrics") {
    const series = (data.series || []).map((item) =>
      '<div class="stat-card"><h3>' + escapeHtml(item.metric) + " <span class=\"fact-source\">" +
      escapeHtml(item.meter) + "</span></h3>" +
      '<div>' + escapeHtml(item.metric) + " labels " + escapeHtml(JSON.stringify(item.labels || [])) +
      "</div><div>current (last_value): " + escapeHtml(item.last_value) +
      " <span class=\"state-chip\">" + escapeHtml(item.state) + "</span></div>" +
      '<div>min/max/mean/stddev/count: ' + escapeHtml(JSON.stringify({
        min: item.min, max: item.max, mean: item.mean, stddev: item.stddev, count: item.count,
      })) + "</div>" +
      '<div class="chart-container" data-metric="' + escapeHtml(item.key) + '"></div></div>').join("");
    body = '<section class="panel"><h2>Metrics</h2><div id="counter-detail" class="counter-detail">' +
      counterDetailHtml() + "</div>" +
      '<div class="chart-grid">' +
      (series || '<p class="empty-state">No metric series available.</p>') + "</div></section>";
    state.pageData.metrics = data.series || [];
  } else if (tab === "logs" || tab === "events") {
    const records = tab === "logs" ? (data.records || []) : (data.events || []);
    body = '<section class="panel table-panel"><h2>' + escapeHtml(labels[tab]) + "</h2>" +
      (records.length ? "<table><thead><tr><th>Time</th><th>Record</th></tr></thead><tbody>" +
        records.map((record) => {
          const time = formatTimeValue(record.mono_ns || record.t_mono_ns || record.commit_mono_ns,
            record.t_utc_ns, state.timeBase);
          return '<tr><td title="' + escapeHtml(time.tooltip) + '">' + escapeHtml(time.text) +
            "</td><td><code>" + escapeHtml(JSON.stringify(record)) + "</code></td></tr>";
        }).join("") + "</tbody></table>" :
        '<p class="empty-state">No ' + escapeHtml(tab) + " records available.</p>") + "</section>";
  } else if (tab === "scheduling") {
    const rows = (data.scheduling?.rows) || [];
    body = '<section class="panel table-panel"><h2>Scheduling</h2><p class="muted">cpu.max is CFS-only; RT is accounted separately.</p>' +
      '<table><thead><tr><th>Subject</th><th>Desired</th><th>Actual</th><th>Status</th></tr></thead><tbody>' +
      (rows.length ? rows.map(renderDesiredActual).join("") :
        '<tr><td colspan="4" class="empty-state">No scheduling data.</td></tr>') + "</tbody></table></section>";
  } else if (tab === "attempts") {
    const attempts = data.attempts || [];
    body = '<section class="panel"><h2>Attempts</h2><pre class="code-block">' +
      escapeHtml(JSON.stringify(attempts, null, 2)) + "</pre></section>";
  } else if (tab === "manifest") {
    body = '<section class="panel"><h2>Manifest</h2><pre class="code-block">' +
      escapeHtml(JSON.stringify(data.manifest || {}, null, 2)) + "</pre></section>";
  }
  return '<div class="page-header"><h1>' + escapeHtml(route.app) +
    ' <span class="muted">/ ' + escapeHtml(route.suite) + "</span></h1></div>" +
    tabsHtml + '<div class="tab-panel">' + body + "</div>";
}

function renderScheduling(data) {
  const rows = data.rows || [];
  return '<div class="page-header"><h1>Scheduling &amp; Affinity</h1>' +
    '<p class="muted">CFS-only label: cpu.max; RT accounted separately from cpu.stat and /proc.</p></div>' +
    '<section class="panel table-panel"><table><thead><tr><th>Subject</th><th>Desired</th>' +
    "<th>Actual</th><th>Status</th></tr></thead><tbody>" +
    (rows.length ? rows.map(renderDesiredActual).join("") :
      '<tr><td colspan="4" class="empty-state">No scheduled processes observed.</td></tr>') +
    "</tbody></table></section>";
}

function renderLogs(data) {
  const records = data.records || [];
  return '<div class="page-header"><h1>Logs / Timeline</h1></div>' +
    '<section class="panel table-panel"><table><thead><tr><th>Time</th><th>Source</th>' +
    "<th>Record</th></tr></thead><tbody>" +
    (records.length ? records.map((record) => {
      const time = formatTimeValue(record.mono_ns || record.t_mono_ns, record.t_utc_ns,
        state.timeBase);
      return '<tr><td title="' + escapeHtml(time.tooltip) + '">' + escapeHtml(time.text) +
        "</td><td>" + escapeHtml(record.source || record.app || "log") + "</td><td><code>" +
        escapeHtml(JSON.stringify(record)) + "</code></td></tr>";
    }).join("") : '<tr><td colspan="3" class="empty-state">No durable log records.</td></tr>') +
    "</tbody></table></section>";
}

function renderSessions(data) {
  const sessions = data.sessions || [];
  return '<div class="page-header"><h1>Sessions / Offline</h1>' +
    (data.offline ? '<p><span class="offline-badge">offline source</span></p>' : "") + "</div>" +
    '<section class="panel"><h2>Durable sessions</h2>' +
    (sessions.length ? '<ul class="plain-list">' + sessions.map((session) =>
      '<li><a href="#/sessions/' + encodeURIComponent(session.id) + '">' +
      escapeHtml(session.id) + "</a> <span class=\"muted\">" + escapeHtml(session.path) +
      "</span></li>").join("") + "</ul>" :
      '<p class="empty-state">No sessions or artifacts available.</p>') +
    "</section>";
}

function renderSession(data) {
  return '<div class="page-header"><h1>Session ' + escapeHtml(data.id) + "</h1></div>" +
    '<section class="panel"><h2>Bounds and gaps</h2>' +
    '<pre class="code-block">' + escapeHtml(JSON.stringify(data, null, 2)) + "</pre></section>";
}

function renderConsole() {
  const prefs = prefsStore.get();
  const minLevel = state.consoleLevel || prefs.console.min_level;
  const records = state.consoleRecords.filter((record) =>
    LEVELS.indexOf(record.level) >= LEVELS.indexOf(minLevel));
  return '<div class="page-header"><h1>Console</h1>' +
    '<p class="muted">Observe-own bounded log ring. Read-only console: records come from ' +
    "GET /api/v1/observe/logs and observe_log SSE events.</p></div>" +
    '<section class="panel toolbar">' +
    '<label>Level filter <select id="console-level">' + LEVELS.map((level) =>
      '<option value="' + level + '"' + (level === minLevel ? " selected" : "") + ">" +
      escapeHtml(level) + "</option>").join("") + "</select></label>" +
    '<label><input type="checkbox" id="console-autoscroll"' +
    (prefs.console.autoscroll ? " checked" : "") + "> autoscroll</label>" +
    '<label><input type="checkbox" id="console-pause"' + (state.consolePaused ? " checked" : "") +
    "> pause view</label>" +
    '<button type="button" id="console-refetch" class="link-button">refetch snapshot</button>' +
    "</section>" +
    (state.consoleGap ? '<div class="gap-notice" role="status">Gap / overflow detected: cursor ' +
      escapeHtml(state.consoleGap.after) + ", dropped " + escapeHtml(state.consoleGap.dropped) +
      ". Refetch snapshot to resync.</div>" : "") +
    '<section class="panel"><h2>Update counters</h2><div id="counter-detail" class="counter-detail">' +
    counterDetailHtml() + "</div></section>" +
    '<section class="panel table-panel" id="console-table-panel"><h2>Observe logs</h2>' +
    '<table><thead><tr><th>Time</th><th>Level</th><th>Source line</th><th>Message</th></tr></thead>' +
    "<tbody>" + (records.length ? records.map((record) => {
      const time = formatTimeValue(record.mono_ns, record.utc_ns, state.timeBase);
      return '<tr><td title="' + escapeHtml(time.tooltip) + '">' + escapeHtml(time.text) +
        '</td><td><span class="chip level-' + escapeHtml(record.level) + '">' +
        escapeHtml(record.level) + "</span></td><td>" + escapeHtml(record.file_line) +
        "</td><td>" + escapeHtml(record.message) + "</td></tr>";
    }).join("") : '<tr><td colspan="4" class="empty-state">No observe log records.</td></tr>') +
    "</tbody></table></section>";
}

function renderSettings(data) {
  const prefs = prefsStore.get();
  const scaleValue = typeof prefs.ui.scale === "number" ? prefs.ui.scale : "auto";
  const sources = (state.overview?.sources) || [];
  const connectionInfo = {
    mode: state.overview?.mode || "unknown",
    stream_state: state.streamState,
    server: "same-origin read-only observer",
    time_base: timeBaseLabel(state.timeBase),
  };
  return '<div class="page-header"><h1>Settings</h1>' +
    '<p class="muted">Client-local preferences in localStorage ' +
    "nexigen.observe.ui.v1. Changes apply immediately; no server write is performed.</p></div>" +
    '<section class="panel" id="settings-appearance"><h2>Appearance</h2>' +
    '<label>Theme <select id="pref-theme">' + ["auto", "dark", "light"].map((value) =>
      '<option value="' + value + '"' + (prefs.theme === value ? " selected" : "") + ">" +
      value + "</option>").join("") + "</select></label>" +
    '<label>Density <select id="pref-density">' + ["comfortable", "compact"].map((value) =>
      '<option value="' + value + '"' + (prefs.density === value ? " selected" : "") + ">" +
      value + "</option>").join("") + "</select></label>" +
    '<label>UI scale <input id="pref-scale-number" type="number" min="0.8" max="2" step="0.05" value="' +
    escapeHtml(scaleValue === "auto" ? "" : scaleValue) + '" placeholder="auto"></label>' +
    '<div class="preset-row">' + SCALE_PRESETS.map((preset) =>
      '<button type="button" class="preset-button" data-scale-preset="' + (preset / 100) + '">' +
      preset + "%</button>").join("") +
    '<button type="button" class="preset-button" data-scale-preset="auto">auto</button></div>' +
    '<p class="muted">current effective scale: ' + escapeHtml(effectiveScale().toFixed(2)) +
    " (auto = clamp(width/2560, 1.0, 1.5) only when devicePixelRatio &lt;= 1.0 and width &ge; 2560)</p>" +
    "</section>" +
    '<section class="panel" id="settings-layout"><h2>Layout</h2>' +
    '<label>Sidebar mode <select id="pref-sidebar">' + ["auto", "expanded", "collapsed"].map((value) =>
      '<option value="' + value + '"' + (prefs.sidebar.mode === value ? " selected" : "") + ">" +
      value + "</option>").join("") + "</select></label>" +
    '<label>Chart columns <select id="pref-chart-columns">' + ["auto", "1", "2", "3"].map((value) =>
      '<option value="' + value + '"' + (prefs.charts.columns === value ? " selected" : "") + ">" +
      value + "</option>").join("") + "</select></label>" +
    '<label>Table page size <input id="pref-page-size" type="number" min="50" max="500" value="' +
    escapeHtml(prefs.tables.page_size) + '"></label></section>' +
    '<section class="panel" id="settings-console"><h2>Console</h2>' +
    '<label>Minimum level <select id="pref-console-level">' + LEVELS.map((value) =>
      '<option value="' + value + '"' + (prefs.console.min_level === value ? " selected" : "") + ">" +
      value + "</option>").join("") + "</select></label>" +
    '<label><input id="pref-console-autoscroll" type="checkbox"' +
    (prefs.console.autoscroll ? " checked" : "") + "> autoscroll</label></section>" +
    '<section class="panel" id="settings-connection"><h2>Connection</h2>' +
    '<p class="muted">Read-only connection info. The auth token is kept in memory or sessionStorage only, never in URLs or localStorage.</p>' +
    '<pre class="code-block">' + escapeHtml(JSON.stringify(connectionInfo, null, 2)) + "</pre>" +
    '<h3>Source summary</h3><div class="grid-cards">' + sources.map((source) =>
      '<div class="fact"><div class="fact-label">' + escapeHtml(source.id) +
      '</div><div class="fact-value">' + escapeHtml(source.state) + "</div></div>").join("") +
    "</div>" +
    '<button type="button" id="logout-token" class="link-button">Logout token</button>' +
    "</section>" +
    '<section class="panel" id="settings-reset"><h2>Reset</h2>' +
    '<p class="muted">Reset to defaults clears only client-local UI preferences; logout clears only the auth token.</p>' +
    '<button type="button" id="pref-reset">Reset to defaults</button></section>';
}

function wireSettings() {
  const bind = (id, event, handler) => {
    const node = el(id);
    if (node) node.addEventListener(event, handler);
  };
  bind("pref-theme", "change", (e) => prefsStore.update((p) => { p.theme = e.target.value; }));
  bind("pref-density", "change", (e) => prefsStore.update((p) => { p.density = e.target.value; }));
  bind("pref-scale-number", "change", (e) => {
    const value = e.target.value === "" ? "auto" : Number(e.target.value);
    prefsStore.update((p) => { p.ui.scale = value; });
  });
  for (const button of document.querySelectorAll("[data-scale-preset]")) {
    button.addEventListener("click", () => {
      const raw = button.getAttribute("data-scale-preset");
      const value = raw === "auto" ? "auto" : Number(raw);
      prefsStore.update((p) => { p.ui.scale = value; });
    });
  }
  bind("pref-sidebar", "change", (e) => prefsStore.update((p) => { p.sidebar.mode = e.target.value; }));
  bind("pref-chart-columns", "change", (e) =>
    prefsStore.update((p) => { p.charts.columns = e.target.value; }));
  bind("pref-page-size", "change", (e) =>
    prefsStore.update((p) => { p.tables.page_size = Number(e.target.value); }));
  bind("pref-console-level", "change", (e) =>
    prefsStore.update((p) => { p.console.min_level = e.target.value; }));
  bind("pref-console-autoscroll", "change", (e) =>
    prefsStore.update((p) => { p.console.autoscroll = e.target.checked; }));
  bind("pref-reset", "click", () => {
    prefsStore.reset();
    render();
  });
  bind("logout-token", "click", () => logoutToken());
}

function applyConsoleAutoscroll() {
  if (!prefsStore) return;
  const prefs = prefsStore.get();
  if (!prefs.console.autoscroll || state.consolePaused) return;
  const panel = el("console-table-panel");
  if (panel) panel.scrollTop = panel.scrollHeight;
}

function wireConsole() {
  applyConsoleAutoscroll();
  const level = el("console-level");
  if (level) {
    level.addEventListener("change", (event) => {
      state.consoleLevel = event.target.value;
      render();
    });
  }
  const pause = el("console-pause");
  if (pause) {
    pause.addEventListener("change", (event) => {
      state.consolePaused = event.target.checked;
    });
  }
  const autoscroll = el("console-autoscroll");
  if (autoscroll) {
    autoscroll.addEventListener("change", (event) => {
      prefsStore.update((p) => { p.console.autoscroll = event.target.checked; });
    });
  }
  const refetch = el("console-refetch");
  if (refetch) {
    refetch.addEventListener("click", () => { loadConsole(true); });
  }
}

async function loadConsole(reset = false) {
  const prefs = prefsStore.get();
  const params = {
    limit: Math.min(1000, prefs.tables.page_size),
    level: state.consoleLevel || prefs.console.min_level,
  };
  if (!reset && state.consoleAfterSeq > 0) params.after_seq = state.consoleAfterSeq;
  const data = await apiGet("/api/v1/observe/logs", params);
  await loadOverviewPayload(data);
  const records = data.records || [];
  if (reset) {
    state.consoleRecords = records;
    state.consoleGap = data.gap ? { after: state.consoleAfterSeq, dropped: data.dropped } : null;
  } else {
    const seen = new Set(state.consoleRecords.map((r) => r.seq));
    for (const record of records) {
      if (!seen.has(record.seq)) state.consoleRecords.push(record);
    }
    if (data.gap) state.consoleGap = { after: state.consoleAfterSeq, dropped: data.dropped };
  }
  state.consoleAfterSeq = data.next_seq || state.consoleAfterSeq;
  state.consoleRecords.sort((a, b) => a.seq - b.seq);
  state.counters.add("observe_logs", records.length);
  if (!reset && records.length === 0) return;
  return data;
}

async function render() {
  const token = ++currentRenderToken;
  teardownCharts();
  state.route = parseRoute();
  const route = state.route;
  const main = el("main-content");
  if (!main) return;
  try {
    if (route.page === "overview") {
      const data = await apiGet("/api/v1/overview");
      if (token !== currentRenderToken) return;
      await loadOverviewPayload(data);
      main.innerHTML = renderOverview(data);
    } else if (route.page === "host") {
      const tab = route.tabs[0] || "interrupts";
      const data = await apiGet("/api/v1/host/" + encodeURIComponent(tab));
      await loadOverviewPayload(data);
      main.innerHTML = renderHost(tab, data);
    } else if (route.page === "suites") {
      const data = await apiGet("/api/v1/suites");
      await loadOverviewPayload(data);
      main.innerHTML = renderSuites(data);
    } else if (route.page === "suite") {
      const data = await apiGet("/api/v1/suites/" + encodeURIComponent(route.suite));
      await loadOverviewPayload(data);
      main.innerHTML = renderSuite(data);
    } else if (route.page === "app") {
      const tab = route.tabs[0] || "overview";
      const data = await apiGet("/api/v1/suites/" + encodeURIComponent(route.suite) +
        "/apps/" + encodeURIComponent(route.app) + "/" + encodeURIComponent(tab));
      await loadOverviewPayload(data);
      main.innerHTML = renderApp(data, route);
      if (tab === "metrics") mountMetricCharts();
    } else if (route.page === "scheduling") {
      const data = await apiGet("/api/v1/scheduling");
      await loadOverviewPayload(data);
      main.innerHTML = renderScheduling(data);
    } else if (route.page === "logs") {
      const prefs = prefsStore.get();
      const data = await apiGet("/api/v1/logs", { limit: prefs.tables.page_size });
      await loadOverviewPayload(data);
      main.innerHTML = renderLogs(data);
    } else if (route.page === "sessions") {
      if (route.session) {
        const data = await apiGet("/api/v1/sessions/" + encodeURIComponent(route.session));
        await loadOverviewPayload(data);
        main.innerHTML = renderSession(data);
      } else {
        const data = await apiGet("/api/v1/sessions");
        await loadOverviewPayload(data);
        main.innerHTML = renderSessions(data);
      }
    } else if (route.page === "console") {
      await loadConsole(true);
      if (token !== currentRenderToken) return;
      const overview = await apiGet("/api/v1/overview");
      await loadOverviewPayload(overview);
      main.innerHTML = renderConsole();
      wireConsole();
    } else if (route.page === "settings") {
      const data = await apiGet("/api/v1/overview");
      await loadOverviewPayload(data);
      main.innerHTML = renderSettings(data);
      wireSettings();
    } else {
      main.innerHTML = '<div class="page-header"><h1>Page not found</h1>' +
        '<p class="empty-state">Unknown route: ' + escapeHtml(route.route || "") + "</p></div>";
    }
    renderHeader();
  } catch (error) {
    if (token !== currentRenderToken) return;
    main.innerHTML = '<div class="page-header"><h1>Unavailable</h1>' +
      '<p class="error-banner">' + escapeHtml(error.message || "request failed") + "</p></div>";
  }
}

function handleSseEvent(eventName, dataText, eventId) {
  let data = null;
  try {
    data = dataText ? JSON.parse(dataText) : null;
  } catch (error) {
    data = null;
  }
  if (eventId) state.lastEventId = eventId;
  if (data && data.time_base) {
    const previous = JSON.stringify(state.timeBase);
    state.timeBase = data.time_base;
    if (JSON.stringify(data.time_base) !== previous) {
      applyPreferences();
      render();
    }
  }
  if (eventName === "observe_log") {
    const records = (data && data.records) || [];
    state.counters.add("observe_logs", records.length);
    if (state.route.page === "console" && !state.consolePaused) {
      const seen = new Set(state.consoleRecords.map((record) => record.seq));
      for (const record of records) {
        if (!seen.has(record.seq)) state.consoleRecords.push(record);
      }
      state.consoleRecords.sort((a, b) => a.seq - b.seq);
      if (state.consoleAfterSeq < (data && data.next_seq ? data.next_seq : 0)) {
        state.consoleAfterSeq = data.next_seq;
      }
      const main = el("main-content");
      if (main && main.querySelector("#console-level")) {
        main.innerHTML = renderConsole();
        wireConsole();
        applyConsoleAutoscroll();
      }
    }
  } else if (eventName === "metric_batch") {
    const points = (data && data.points) || 0;
    state.counters.add("metric_frames", 1);
    state.counters.add("metric_points", points);
  } else if (eventName === "log_batch") {
    const records = (data && data.records) || [];
    state.counters.add("log_batches", 1);
    state.counters.add("log_records", records.length);
  } else if (eventName === "entity_delta") {
    state.counters.add("entity_deltas", 1);
    state.counters.add("status_events", 1);
  } else if (eventName === "event") {
    state.counters.add("status_events", 1);
  } else if (eventName === "app_phase") {
    state.counters.add("status_events", 1);
    state.counters.add("entity_deltas", 1);
  } else if (eventName === "gap") {
    state.counters.add("gaps", 1);
    if (state.route.page === "console") state.consoleGap = data;
    render();
  } else if (eventName === "resync_required") {
    state.counters.add("resyncs", 1);
    if (state.route.page === "console") state.consoleGap = data;
    render();
  }
  if (data && (data.mono_ns || data.generated_mono_ns)) {
    state.counters.markUpdate(data.mono_ns || data.generated_mono_ns);
  }
  renderHeader();
}

function connectStream() {
  if (stopStream) stopStream.abort();
  if (state.mode === "offline" || state.mode === "snapshot") {
    setStreamState("offline/snapshot", state.mode);
    return;
  }
  const controller = new AbortController();
  stopStream = controller;
  let finished = false;
  async function loop() {
    while (!finished && !controller.signal.aborted) {
      const headers = { Accept: "text/event-stream" };
      if (state.token) headers.Authorization = "Bearer " + state.token;
      if (state.lastEventId) headers["Last-Event-ID"] = String(state.lastEventId);
      if (state.mode === "offline" || state.mode === "snapshot") {
        setStreamState("offline/snapshot", state.mode);
        return;
      }
      if (state.streamState !== "offline/snapshot") {
        setStreamState(state.streamAttempt > 0 ? "reconnecting" : "connecting", "");
      }
      try {
        const response = await fetch("/api/v1/stream", {
          headers, signal: controller.signal, cache: "no-store",
        });
        if (response.status === 401) {
          setStreamState("unauthorized", "token required");
          writeToken(null);
          if (promptToken()) continue;
          return;
        }
        if (response.status === 503) {
          setStreamState("reconnecting", "server busy");
          throw new Error("server busy");
        }
        if (!response.ok) throw new Error("stream HTTP " + response.status);
        if (state.mode === "offline" || state.mode === "snapshot") {
          setStreamState("offline/snapshot", state.mode);
          return;
        }
        state.streamAttempt = 0;
        setStreamState("connected", "");
        const reader = response.body.getReader();
        const decoder = new TextDecoder();
        let buffer = "";
        let eventName = "message";
        let eventId = null;
        let dataLines = [];
        let lastHeartbeat = performance.now();
        let streamEnded = false;
        for (;;) {
          const chunk = await reader.read();
          if (chunk.done) {
            streamEnded = true;
            break;
          }
          buffer += decoder.decode(chunk.value, { stream: true });
          let index;
          while ((index = buffer.indexOf("\n")) >= 0) {
            let line = buffer.slice(0, index);
            buffer = buffer.slice(index + 1);
            if (line.endsWith("\r")) line = line.slice(0, -1);
            if (line === "") {
              if (dataLines.length) handleSseEvent(eventName, dataLines.join("\n"), eventId);
              eventName = "message";
              dataLines = [];
              lastHeartbeat = performance.now();
            } else if (line.startsWith(":")) {
              lastHeartbeat = performance.now();
            } else if (line.startsWith("event:")) {
              eventName = line.slice(6).trim();
            } else if (line.startsWith("id:")) {
              eventId = line.slice(3).trim();
            } else if (line.startsWith("data:")) {
              dataLines.push(line.slice(5).trimStart());
            }
          }
          if (performance.now() - lastHeartbeat > 20000) {
            setStreamState("disconnected", "heartbeat missing");
            streamEnded = true;
            break;
          }
        }
        if (streamEnded) {
          writeToken(null);
          setStreamState("disconnected", "stream ended");
        }
      } catch (error) {
        if (controller.signal.aborted) return;
        writeToken(null);
      }
      if (finished || controller.signal.aborted) return;
      state.streamAttempt += 1;
      state.counters.add("reconnects", 1);
      const delay = Math.min(8000, 500 * Math.pow(2, state.streamAttempt - 1));
      state.streamDelayMs = delay;
      setStreamState("reconnecting", "retry in " + delay + "ms");
      await new Promise((resolve) => setTimeout(resolve, delay));
    }
  }
  loop();
}

function wireGlobal() {
  const sidebarToggle = el("sidebar-toggle");
  if (sidebarToggle) {
    sidebarToggle.addEventListener("click", () => {
      prefsStore.update((p) => {
        p.sidebar.mode = p.sidebar.mode === "collapsed" ? "expanded" : "collapsed";
      });
    });
  }
  const dismiss = el("pref-notice-dismiss");
  if (dismiss) {
    dismiss.addEventListener("click", () => {
      const notice = el("pref-notice");
      if (notice) notice.hidden = true;
    });
  }
  const sourceSummary = el("source-summary");
  if (sourceSummary) {
    sourceSummary.addEventListener("click", (event) => {
      const button = event.target.closest("[data-source-id]");
      if (!button) return;
      const id = button.getAttribute("data-source-id");
      state.sourceExpanded = state.sourceExpanded === id ? null : id;
      renderHeader();
    });
  }
  window.addEventListener("hashchange", () => render());
  window.addEventListener("resize", () => applyPreferences());
  window.addEventListener("storage", (event) => {
    prefsStore.syncFromStorage(event);
    applyPreferences();
    renderHeader();
  });
}

function init() {
  state.token = readToken();
  let storage = null;
  try {
    storage = window.localStorage;
  } catch (error) {
    storage = null;
  }
  prefsStore = new PreferenceStore(storage, (blocked) => {
    const notice = el("pref-notice");
    if (notice && blocked) notice.hidden = false;
  });
  prefsStore.subscribe(() => {
    applyPreferences();
    if (state.route.page === "settings") {
      const main = el("main-content");
      if (main && main.querySelector("#settings-appearance")) {
        const scroll = window.scrollY;
        render().then(() => window.scrollTo(0, scroll));
      }
    }
  });
  applyPreferences();
  wireGlobal();
  if (typeof window.ResizeObserver === "function") {
    const ro = new ResizeObserver(() => applyPreferences());
    ro.observe(document.documentElement);
  }
  render().then(() => {
    if (state.mode === "offline" || state.mode === "snapshot") {
      setStreamState("offline/snapshot", state.mode);
    } else {
      connectStream();
    }
  });
}

init();
