// nexigen-observe — client-side update counters (since page open, not persisted).
export const COUNTER_KEYS = [
  "log_records", "log_batches", "metric_frames", "metric_points",
  "status_events", "entity_deltas", "observe_logs", "gaps", "resyncs", "reconnects",
];

export class UpdateCounters {
  constructor(nowFn = () => performance.now()) {
    this.now = nowFn;
    this.totals = {};
    this.lastUpdateMono = null;
    this.samples = [];
    for (const key of COUNTER_KEYS) this.totals[key] = null;
    this.startedAt = this.now();
  }

  add(key, amount = 1) {
    if (!COUNTER_KEYS.includes(key)) return;
    this.totals[key] = (this.totals[key] || 0) + amount;
    const now = this.now();
    this.samples.push({ t: now, key, amount });
    this.samples = this.samples.filter((sample) => now - sample.t <= 5000);
  }

  markUpdate(monoNs) {
    this.lastUpdateMono = monoNs;
  }

  total(key) {
    return this.totals[key] === null ? null : this.totals[key];
  }

  rate(key) {
    if (this.totals[key] === null) return null;
    const now = this.now();
    let sum = 0;
    for (const sample of this.samples) {
      if (sample.key === key && now - sample.t <= 5000) sum += sample.amount;
    }
    const elapsed = Math.min(5, (now - this.startedAt) / 1000);
    if (elapsed <= 0) return null;
    return sum / Math.max(elapsed, 0.25);
  }

  display(key) {
    const total = this.total(key);
    if (total === null) return "—";
    const rate = this.rate(key);
    return String(total) + (rate === null ? "" : " (" + rate.toFixed(1) + "/s)");
  }
}

export class ThrottledRenderer {
  constructor(renderFn, intervalMs = 700) {
    this.renderFn = renderFn;
    this.intervalMs = intervalMs;
    this.pending = false;
    this.last = 0;
    this.timer = null;
  }

  request() {
    if (this.timer !== null) return;
    const now = performance.now();
    const wait = Math.max(0, this.intervalMs - (now - this.last));
    this.timer = setTimeout(() => {
      this.timer = null;
      this.last = performance.now();
      this.renderFn();
    }, wait);
  }

  cancel() {
    if (this.timer !== null) clearTimeout(this.timer);
    this.timer = null;
  }
}
