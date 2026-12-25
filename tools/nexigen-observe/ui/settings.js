// nexigen-observe — client-local localStorage preference profile (no credentials or secrets).
// QuotaExceededError and SecurityError degrade to in-memory preferences.
export const PREF_STORAGE_KEY = "nexigen.observe.ui.v1";
export const PREF_VERSION = 1;
export const PREF_MAX_BYTES = 16384;

export const DEFAULT_PREFS = Object.freeze({
  version: PREF_VERSION,
  theme: "auto",
  density: "comfortable",
  ui: Object.freeze({ scale: "auto" }),
  sidebar: Object.freeze({ mode: "auto" }),
  charts: Object.freeze({ columns: "auto" }),
  tables: Object.freeze({ page_size: 200 }),
  console: Object.freeze({ min_level: "info", autoscroll: true }),
});

const THEMES = new Set(["auto", "dark", "light"]);
const DENSITIES = new Set(["comfortable", "compact"]);
const SIDEBAR_MODES = new Set(["auto", "expanded", "collapsed"]);
const CHART_COLUMNS = new Set(["auto", "1", "2", "3"]);
const LEVELS = new Set(["verbose", "debug", "info", "warning", "error", "fatal"]);

export function isPlausibleScale(value) {
  if (value === "auto") return true;
  if (typeof value !== "number" || !Number.isFinite(value)) return false;
  if (value < 0.8 || value > 2.0) return false;
  const steps = Math.round((value - 0.8) / 0.05);
  return Math.abs(0.8 + steps * 0.05 - value) < 1e-6;
}

export function normalizePrefs(input) {
  const out = {
    version: PREF_VERSION,
    theme: DEFAULT_PREFS.theme,
    density: DEFAULT_PREFS.density,
    ui: { scale: DEFAULT_PREFS.ui.scale },
    sidebar: { mode: DEFAULT_PREFS.sidebar.mode },
    charts: { columns: DEFAULT_PREFS.charts.columns },
    tables: { page_size: DEFAULT_PREFS.tables.page_size },
    console: {
      min_level: DEFAULT_PREFS.console.min_level,
      autoscroll: DEFAULT_PREFS.console.autoscroll,
    },
  };
  if (!input || typeof input !== "object" || Array.isArray(input)) return out;
  if (input.version !== PREF_VERSION) return out;
  if (THEMES.has(input.theme)) out.theme = input.theme;
  if (DENSITIES.has(input.density)) out.density = input.density;
  if (input.ui && typeof input.ui === "object" && isPlausibleScale(input.ui.scale)) {
    out.ui.scale = input.ui.scale;
  }
  if (input.sidebar && typeof input.sidebar === "object" && SIDEBAR_MODES.has(input.sidebar.mode)) {
    out.sidebar.mode = input.sidebar.mode;
  }
  if (input.charts && typeof input.charts === "object") {
    const columns = String(input.charts.columns);
    if (CHART_COLUMNS.has(columns)) out.charts.columns = columns;
  }
  if (input.tables && typeof input.tables === "object") {
    const size = Number(input.tables.page_size);
    if (Number.isInteger(size) && size >= 50 && size <= 500) out.tables.page_size = size;
  }
  if (input.console && typeof input.console === "object") {
    if (LEVELS.has(input.console.min_level)) out.console.min_level = input.console.min_level;
    if (typeof input.console.autoscroll === "boolean") {
      out.console.autoscroll = input.console.autoscroll;
    }
  }
  return out;
}

export function computeAutoScale(width, dpr) {
  if (dpr > 1.0) return 1.0;
  if (width < 2560) return 1.0;
  return Math.min(1.5, Math.max(1.0, width / 2560));
}

export function resolveScale(pref, width, dpr) {
  if (typeof pref === "number") return pref;
  return computeAutoScale(width, dpr);
}

export function applyPrefsToDocument(prefs, scale) {
  document.documentElement.setAttribute("data-theme", prefs.theme);
  document.documentElement.setAttribute("data-density", prefs.density);
  document.documentElement.setAttribute("data-sidebar", prefs.sidebar.mode);
  document.documentElement.setAttribute("data-scale", String(scale));
  document.documentElement.style.fontSize = (16 * scale).toFixed(2) + "px";
  document.documentElement.style.setProperty("--ui-scale", String(scale));
}

export class PreferenceStore {
  constructor(storage = null, onNotice = null) {
    this.storage = storage;
    this.onNotice = onNotice;
    this.memory = normalizePrefs(null);
    this.blocked = !storage;
    this.timer = null;
    this.listeners = new Set();
    if (!storage && this.onNotice) this.onNotice(true);
    this.load();
  }

  load() {
    let raw = null;
    try {
      raw = this.storage ? this.storage.getItem(PREF_STORAGE_KEY) : null;
    } catch (error) {
      this.blocked = true;
      if (this.onNotice) this.onNotice(true);
    }
    if (!raw) {
      this.memory = normalizePrefs(null);
      return this.memory;
    }
    if (raw.length > PREF_MAX_BYTES) {
      this.memory = normalizePrefs(null);
      return this.memory;
    }
    try {
      this.memory = normalizePrefs(JSON.parse(raw));
    } catch (error) {
      this.memory = normalizePrefs(null);
    }
    return this.memory;
  }

  get() {
    return this.memory;
  }

  update(mutator) {
    const next = normalizePrefs(structuredClone(this.memory));
    mutator(next);
    this.memory = normalizePrefs(next);
    this.scheduleWrite();
    this.notify();
  }

  reset() {
    this.memory = normalizePrefs(null);
    try {
      if (this.storage) this.storage.removeItem(PREF_STORAGE_KEY);
    } catch (error) {
      this.blocked = true;
      if (this.onNotice) this.onNotice(true);
    }
    this.notify();
  }

  scheduleWrite() {
    if (this.timer !== null) clearTimeout(this.timer);
    this.timer = setTimeout(() => {
      this.timer = null;
      this.writeNow();
    }, 150);
  }

  writeNow() {
    if (!this.storage) return;
    const text = JSON.stringify(this.memory);
    if (text.length > PREF_MAX_BYTES) return;
    try {
      this.storage.setItem(PREF_STORAGE_KEY, text);
    } catch (error) {
      this.blocked = true;
      if (this.onNotice) this.onNotice(true);
    }
  }

  syncFromStorage(event) {
    if (event.key !== PREF_STORAGE_KEY) return;
    this.load();
    this.notify();
  }

  subscribe(listener) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }

  notify() {
    for (const listener of this.listeners) listener(this.memory);
  }
}
