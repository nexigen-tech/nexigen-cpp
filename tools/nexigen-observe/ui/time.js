// nexigen-observe — UTC-unresolved time rendering (never uses browser wall clock).
export function timeBaseResolved(timeBase) {
  return Boolean(timeBase && timeBase.resolved === true);
}

export function formatTimeValue(monoNs, utcNs, timeBase) {
  const mono = Number(monoNs || 0);
  if (!timeBaseResolved(timeBase) || utcNs === null || utcNs === undefined) {
    return {
      label: "UTC unresolved",
      text: "mono " + String(monoNs || 0) + " ns",
      rawMono: mono,
      tooltip: "mono_ns=" + String(monoNs || 0),
    };
  }
  const date = new Date(Math.floor(Number(utcNs) / 1000000));
  return {
    label: "UTC",
    text: date.toISOString(),
    rawMono: mono,
    tooltip: "mono_ns=" + String(monoNs || 0) + " utc_ns=" + String(utcNs),
  };
}

export function formatAge(ageNs, resolved) {
  if (ageNs === null || ageNs === undefined || !Number.isFinite(Number(ageNs))) return "—";
  const seconds = Number(ageNs) / 1e9;
  if (!resolved) return seconds.toFixed(1) + "s mono";
  if (seconds < 1) return seconds.toFixed(2) + "s";
  if (seconds < 60) return seconds.toFixed(1) + "s";
  return Math.floor(seconds / 60) + "m " + Math.floor(seconds % 60) + "s";
}

export function timeBaseLabel(timeBase) {
  if (!timeBaseResolved(timeBase)) return "time_base: UTC unresolved (" + ((timeBase && timeBase.status) || "unavailable") + ")";
  return "time_base: " + (timeBase.status || "ready") + " / " + (timeBase.sync_mode || "standalone");
}
