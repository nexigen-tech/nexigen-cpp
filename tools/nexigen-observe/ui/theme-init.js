// nexigen-observe — early CSP-compatible theme/scale bootstrap (no inline script).
(function () {
  "use strict";
  var KEY = "nexigen.observe.ui.v1";
  var prefs = null;
  try {
    var raw = window.localStorage.getItem(KEY);
    if (raw) prefs = JSON.parse(raw);
  } catch (error) {
    prefs = null;
  }
  var theme = prefs && (prefs.theme === "dark" || prefs.theme === "light" || prefs.theme === "auto")
    ? prefs.theme
    : "auto";
  var scalePref = prefs && prefs.ui && prefs.ui.scale !== undefined ? prefs.ui.scale : "auto";
  function clamp(value, min, max) {
    return Math.min(max, Math.max(min, value));
  }
  function computeScale(pref) {
    if (typeof pref === "number" && pref >= 0.8 && pref <= 2.0) return pref;
    var width = window.innerWidth || 0;
    var dpr = window.devicePixelRatio || 1;
    if (dpr <= 1.0 && width >= 2560) return clamp(width / 2560, 1.0, 1.5);
    return 1.0;
  }
  var scale = computeScale(scalePref);
  document.documentElement.setAttribute("data-theme", theme);
  document.documentElement.setAttribute("data-scale", String(scale));
  document.documentElement.style.fontSize = (16 * scale).toFixed(2) + "px";
  document.documentElement.style.setProperty("--ui-scale", String(scale));
})();
