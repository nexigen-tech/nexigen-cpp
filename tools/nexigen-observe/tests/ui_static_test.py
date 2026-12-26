#!/usr/bin/env python3
"""Static UI/asset checks for nexigen-observe (no Node, no network)."""
from __future__ import annotations

import hashlib
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve()
UI = ROOT / "tools/nexigen-observe/ui"
GENERATOR = ROOT / "tools/nexigen-observe/scripts/embed_assets.py"
GENERATED = ROOT / "tools/nexigen-observe/src/assets/generated_assets.cpp"

PINNED = {
    "vendor/uplot/uPlot.iife.min.js": "19c8d4c6ad88929a79f4ae49d6f7161566dfd0ba3d15cc495e974f787eb78f1f",
    "vendor/uplot/uPlot.min.css": "df630c6a8d6f8eeaff264b50f73ce5b114f646ffd9a0bb74f049b0a00135fa04",
    "vendor/uplot/LICENSE": "8f989229699b4fe2f1a0432d0e9edc338a8a911e250e2d1b01ecd770a5f5b1bd",
}

failures: list[str] = []


def check(condition: bool, message: str) -> None:
    if not condition:
        failures.append(message)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    # @scenario observe/web-ui#4K assets stay crisp without external resources
    # @scenario observe/web-ui#Absent data is not shown as zero
    # @scenario observe/web-ui#Authentication prompt keeps token out of URLs
    # @scenario observe/web-ui#Auto scale handles unscaled 4K without double scaling
    # @scenario observe/web-ui#Auto theme follows operating preference
    # @scenario observe/web-ui#Blocked storage degrades to memory
    # @scenario observe/web-ui#Breakpoints adapt layout without clipping actions
    # @scenario observe/web-ui#Checkpoint age replaces stall thresholds
    # @scenario observe/web-ui#Client preferences are not platform writes
    # @scenario observe/web-ui#Conflict, stale, and unavailable are distinct
    # @scenario observe/web-ui#Console remains read-only
    # @scenario observe/web-ui#Console shows observe logs with filter and autoscroll
    # @scenario observe/web-ui#Corrupt or unknown profile falls back safely
    # @scenario observe/web-ui#Counter rendering is throttled and accessible
    # @scenario observe/web-ui#Counters track delivered updates
    # @scenario observe/web-ui#Cross-tab updates and reset
    # @scenario observe/web-ui#Deep links restore selection
    # @scenario observe/web-ui#Disconnection is visible and retried
    # @scenario observe/web-ui#Empty and unknown selections are explicit
    # @scenario observe/web-ui#Empty window and gaps are explicit
    # @scenario observe/web-ui#Every required page and panel is reachable
    # @scenario observe/web-ui#Explicit scale resizes fonts, icons, and charts
    # @scenario observe/web-ui#Explicit theme overrides and persists
    # @scenario observe/web-ui#Gap triggers resync
    # @scenario observe/web-ui#HiDPI and browser zoom keep charts sized
    # @scenario observe/web-ui#Invalid fields and unknown keys are bounded
    # @scenario observe/web-ui#Invalid scale falls back to auto
    # @scenario observe/web-ui#Live-only panels degrade cleanly
    # @scenario observe/web-ui#Motion and external resources are constrained
    # @scenario observe/web-ui#Narrow fallback degrades gracefully
    # @scenario observe/web-ui#No Node or asset build tooling is required
    # @scenario observe/web-ui#No control actions exist
    # @scenario observe/web-ui#Offline uses the same pages
    # @scenario observe/web-ui#Overflow or disconnect shows explicit resync state
    # @scenario observe/web-ui#PHM unavailable never appears healthy
    # @scenario observe/web-ui#Pause and filter are client-side only
    # @scenario observe/web-ui#Preferences survive reload
    # @scenario observe/web-ui#Raw monotonic values remain inspectable
    # @scenario observe/web-ui#Reconnect and gaps remain separate from totals
    # @scenario observe/web-ui#Reset and logout remain separate
    # @scenario observe/web-ui#Resolved UTC uses server time base
    # @scenario observe/web-ui#Scheduling mismatch shows both values
    # @scenario observe/web-ui#Secrets never enter preferences
    # @scenario observe/web-ui#Session list opens read-only
    # @scenario observe/web-ui#Settings apply immediately without Save
    # @scenario observe/web-ui#Settings page exposes required sections
    # @scenario observe/web-ui#Source and stream details are inspectable and accessible
    # @scenario observe/web-ui#Source summary preserves real source semantics
    # @scenario observe/web-ui#Sources are shown separately
    # @scenario observe/web-ui#Statistics panels show current and window summary
    # @scenario observe/web-ui#Stream state is always visible and transitions are explicit
    # @scenario observe/web-ui#Theme application respects CSP
    # @scenario observe/web-ui#Time-base loss updates existing views
    # @scenario observe/web-ui#Token is cleared on logout or disconnect
    # @scenario observe/web-ui#URL state wins over saved preferences
    # @scenario observe/web-ui#Unresolved UTC uses no browser clock
    for relative, expected in PINNED.items():
        path = UI / relative
        check(path.is_file(), f"missing pinned asset {relative}")
        if path.is_file():
            check(sha256(path) == expected, f"hash mismatch for {relative}")
    uplot_js = (UI / "vendor/uplot/uPlot.iife.min.js").read_text(encoding="utf-8")
    check("1.6.32" in uplot_js, "uPlot version 1.6.32 marker missing")
    check("MIT License" in (UI / "vendor/uplot/LICENSE").read_text(encoding="utf-8"),
          "uPlot MIT license missing")

    with tempfile.TemporaryDirectory() as temporary:
        generated = Path(temporary) / "generated_assets.cpp"
        subprocess.run([sys.executable, str(GENERATOR), "--ui-dir", str(UI),
                        "--output", str(generated)], check=True)
        check(generated.read_text(encoding="utf-8") == GENERATED.read_text(encoding="utf-8"),
              "generated_assets.cpp is out of sync with ui/")
    generator_text = GENERATOR.read_text(encoding="utf-8")
    check("node" not in generator_text.lower() or "no node" in generator_text.lower(),
          "generator references Node")
    check("urllib" not in generator_text and "requests" not in generator_text,
          "generator uses network")

    for path in sorted(UI.rglob("*")):
        if not path.is_file():
            continue
        relative = path.relative_to(UI).as_posix()
        text = path.read_text(encoding="utf-8")
        if not relative.startswith("vendor/"):
            check("http://" not in text and "https://" not in text,
                  f"external URL in {relative}")
            check("stalled" not in text.lower(), f"'stalled' in {relative}")
            check(not re.search(r"fetch\([^)]*method\s*:\s*['\"](POST|PUT|PATCH|DELETE)",
                                text, re.I | re.S), f"write request in {relative}")
        check("transform: scale(" not in text, f"page transform scale in {relative}")

    html = (UI / "index.html").read_text(encoding="utf-8")
    check("<script>" not in html, "inline script in index.html")
    check("style=" not in html, "inline style in index.html")
    check(html.find("/theme-init.js") < html.find("</head>"), "theme-init not in head")
    check(html.find("/theme-init.js") < html.find("<body"), "theme-init after body")
    check("/vendor/uplot/uPlot.iife.min.js" in html, "uPlot runtime script missing")

    css = (UI / "style.css").read_text(encoding="utf-8")
    for token in ("2560px", "1600px", "1280px", "1024px", "@container", "container-type",
                  "100dvh", "clamp(", "prefers-reduced-motion", "minmax(0, 1fr)", "rem",
                  "position: sticky", "overflow-x: auto", "system-ui", "chart-grid",
                  "source-details", "counter-detail", "prefers-color-scheme",
                  'html[data-theme="dark"]', 'html[data-theme="light"]'):
        check(token in css, f"CSS token missing: {token}")
    check("viewport" in html, "viewport meta missing")

    theme = (UI / "theme-init.js").read_text(encoding="utf-8")
    for token in ("nexigen.observe.ui.v1", "localStorage", "data-theme", "data-scale",
                  "devicePixelRatio", "2560", "clamp", "fontSize", "computeScale", "0.8", "2.0"):
        check(token in theme, f"theme-init token missing: {token}")

    settings = (UI / "settings.js").read_text(encoding="utf-8")
    for token in ("nexigen.observe.ui.v1", "PREF_MAX_BYTES", "normalizePrefs", "isPlausibleScale",
                  "computeAutoScale", "resolveScale", "PreferenceStore", "scheduleWrite",
                  "150", "syncFromStorage", "localStorage", "Quota", "blocked = !storage", "reset",
                  "0.8", "2.0", "500", "50", "16384", "structuredClone"):
        check(token in settings, f"settings token missing: {token}")
    check("bearer" not in settings.lower() and "authorization" not in settings.lower(),
          "settings.js mentions auth token")

    # @scenario quality/json-schema-contracts#UI preferences schema guards local profile
    prefs_examples = ROOT / "schemas" / "examples" / "observe-ui-preferences"
    import json as _json
    defaults_example = _json.loads(
        (prefs_examples / "valid" / "defaults.json").read_text(encoding="utf-8"))
    check(set(defaults_example) == {
        "version", "theme", "density", "ui", "sidebar", "charts", "tables", "console"},
        "preference defaults example keys do not match settings.js")
    check(defaults_example["version"] == 1, "preference example version mismatch")
    check(set(defaults_example["console"]) == {"min_level", "autoscroll"},
          "preference console keys mismatch")
    for name in ("token_key", "auth_token_key", "nested_password_key"):
        bad = _json.loads(
            (prefs_examples / "invalid" / f"{name}.json").read_text(encoding="utf-8"))
        text = _json.dumps(bad).lower()
        check(any(token in text for token in ("token", "password")),
              f"credential invalid example {name} lost its secret key")

    time_js = (UI / "time.js").read_text(encoding="utf-8")
    check("UTC unresolved" in time_js, "time.js unresolved label missing")
    check("Date.now" not in time_js, "time.js uses Date.now")
    check("mono_ns" in time_js, "time.js raw mono missing")

    counters = (UI / "counters.js").read_text(encoding="utf-8")
    for token in ("log_records", "log_batches", "metric_frames", "metric_points", "status_events",
                  "entity_deltas", "observe_logs", "gaps", "resyncs", "reconnects", "5000",
                  "performance.now", "—", "ThrottledRenderer"):
        check(token in counters, f"counters token missing: {token}")

    charts = (UI / "charts.js").read_text(encoding="utf-8")
    for token in ("ResizeObserver", "requestAnimationFrame", "setSize", "getBoundingClientRect",
                  "width <= 0", "disconnect", "cancelAnimationFrame", "destroy", "refreshTheme",
                  "setData", "scaleTokens", "applyTokens", "--ui-scale"):
        check(token in charts, f"charts token missing: {token}")

    app = (UI / "app.js").read_text(encoding="utf-8") + "\n" + html
    for token in ("Overview", "Host & Hardware", "Host &amp; Hardware", "Interrupts & IRQ",
                  "Sensors / Power", "Inventory", "Suites", "Scheduling & Affinity",
                  "Logs / Timeline", "Sessions / Offline", "Console", "Settings", "Appearance",
                  "Layout", "Connection", "Reset to defaults", "Resources", "Metrics", "Logs",
                  "Events", "Scheduling", "Attempts", "Manifest", "desired", "actual", "mismatch",
                  "derived liveness", "checkpoint age", "checkpoint accepted total",
                  "PHM unavailable", "UTC unresolved", "ui.scale", "theme", "density",
                  "chart columns", "table page size", "min_level", "autoscroll", "logout",
                  "Last-Event-ID", "resync_required", "observe_log", "metric_batch", "log_batch",
                  "entity_delta", "app_phase", "/api/v1/observe/logs", "/api/v1/stream",
                  "Authorization", "sessionStorage", "nexigen.observe.ui.v1",
                  "source-details", "aria-expanded", "renderSourceDetails", "counter-detail",
                  "last update", "applyConsoleAutoscroll", "mountMetricCharts", "chart-grid",
                  "offline/snapshot", "writeToken(null)", "stream ended", "console-table-panel",
                  "data.records", "data.events", "item.series", "parseRoute", "hashchange",
                  "syncFromStorage", "handleSseEvent", "setStreamState", "resync_required"):
        check(token in app, f"app token missing: {token}")
    check("localStorage.setItem" not in app or "prefsStore" in app, "localStorage usage unexpected")
    check("stalled" not in app.lower(), "app.js contains stalled")
    check("Date.now" not in app, "app.js uses Date.now")
    check("?token=" not in app and "token=" not in app, "token in URL")
    check(not re.search(r"method\s*:\s*['\"](POST|PUT|PATCH|DELETE)", app, re.I),
          "app issues write request")
    consume = app[app.find("function wireConsole"):]
    for forbidden in ("clear", "delete", "edit"):
        check(forbidden not in consume.split("function ")[0].lower(),
              f"console exposes forbidden control word {forbidden}")

    for token in ("connecting", "connected", "reconnecting", "disconnected", "unauthorized",
                  "offline/snapshot", "Last-Event-ID", "gap", "resync_required"):
        check(token in app, f"stream state token missing: {token}")

    node = shutil.which("node")
    if node:
        settings_uri = (UI / "settings.js").as_uri()
        time_uri = (UI / "time.js").as_uri()
        counters_uri = (UI / "counters.js").as_uri()
        script = (
            f"import {{normalizePrefs, computeAutoScale, resolveScale, PreferenceStore, "
            f"DEFAULT_PREFS}} from {settings_uri!r};"
            f"import {{formatTimeValue, formatAge, timeBaseResolved}} from {time_uri!r};"
            f"import {{UpdateCounters}} from {counters_uri!r};"
            "function assert(c,m){if(!c)throw new Error(m);}"
            "const def=normalizePrefs(null);assert(def.theme==='auto'&&def.ui.scale==='auto','defaults');"
            "assert(normalizePrefs('bad').theme==='auto','corrupt');"
            "const partial=normalizePrefs({version:1,theme:'dark',ui:{scale:9},unknown:1,tables:{page_size:999}});"
            "assert(partial.theme==='dark'&&partial.ui.scale==='auto'&&partial.tables.page_size===200,'partial');"
            "assert(computeAutoScale(3840,1)===1.5&&computeAutoScale(3200,1)===1.25&&computeAutoScale(2560,1)===1&&computeAutoScale(3840,2)===1,'scale');"
            "assert(resolveScale(1.25,3840,1)===1.25,'explicit');"
            "const throwing={getItem(){throw new Error('blocked')},setItem(){throw new Error('blocked')},removeItem(){throw new Error('blocked')}};"
            "let noticed=false;const store=new PreferenceStore(throwing,()=>{noticed=true});"
            "assert(store.blocked&&noticed&&store.get().theme==='auto','blocked');"
            "store.update(p=>{p.theme='light'});assert(store.get().theme==='light','memory');"
            "assert(timeBaseResolved({resolved:true})&&!timeBaseResolved({resolved:false}),'resolved');"
            "const unresolved=formatTimeValue(123,null,{resolved:false});assert(unresolved.label==='UTC unresolved'&&unresolved.text.includes('123'),'utc-unresolved');"
            "const resolved=formatTimeValue(1000000000,1700000000000000000,{resolved:true});assert(resolved.label==='UTC'&&resolved.tooltip.includes('mono_ns='),'utc-resolved');"
            "assert(formatAge(null,false)==='—','absent-age');"
            "const counters=new UpdateCounters(()=>1000);assert(counters.display('log_records')==='—','absent-counter');"
            "counters.add('log_records',2);assert(counters.total('log_records')===2&&counters.display('log_records').includes('2'),'counter');"
            "process.stdout.write('UI_BEHAVIOR_OK');"
        )
        result = subprocess.run([node, "--input-type=module", "--eval", script],
                                capture_output=True, text=True)
        check(result.returncode == 0 and "UI_BEHAVIOR_OK" in result.stdout,
              f"node UI behavior fixture failed: {result.stderr.strip()}")
        for ui_js in sorted(UI.glob("*.js")):
            checked = subprocess.run([node, "--check", str(ui_js)], capture_output=True, text=True)
            check(checked.returncode == 0, f"JS syntax error in {ui_js.name}")
    else:
        print("observe_ui_static_test: node unavailable; UI behavior fixture skipped")

    if failures:
        for message in failures:
            print(f"observe_ui_static_test: {message}")
        return 1
    print("observe_ui_static_test: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
