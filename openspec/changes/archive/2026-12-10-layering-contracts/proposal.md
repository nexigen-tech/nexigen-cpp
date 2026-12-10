# Proposal

## Why

`docs/architecture.md` states that the platform is a layered system with no
back-edges, and that `phm`/`sm` talk to `exec` "through messages, not through
linking". The include graph says otherwise. A scan of `#include <nexigen/...>`
over `include/` and `src/` (2026-12-10) finds **19 upward or sideways includes
across 7 module pairs** (against the rank table in `design.md`), which close
one cycle through `app`, `exec`, `hub`, `metrics`, `phm`, `sm` and `tracing`:

| Edge | Count | Cause |
|---|---:|---|
| `sm` → `exec` | 11 | `state_ack`, `state_command`, `application_state`, `root_state_query` live in `exec` but are the vocabulary `sm` speaks |
| `phm` → `sm` | 2 | `recovery_notification`, `group_state_payload` |
| `sm` → `phm` | 1 | `recovery_ack` |
| `app` → `exec` | 1 | `application_state` |
| `tracing` → `exec`/`sm` | 3 | `trace_daemon_session.hpp` (daemon logic in the library module) |
| `metrics` → `hub` | 1 | `hub/detail/http_parse.hpp` |

Three further `hw` includes (`can_client` uses `Application`; CAN schemas use
`recorder/schema_layout.hpp`) are legitimate once `hw` is ranked above `app` and
`recorder`, so they are decided by the rank table, not moved.

The CMake link graph is acyclic (`nexigen_app` does not link `nexigen_exec`),
because every module shares one `include/` root, so the cycle compiles and goes
unnoticed. Nothing in the quality gates (complexity, naming, ratchet, build
budget with fan-in) looks at module direction, so it accumulated silently. Six
more includes in `include/` and `src/` reach into another module's `detail/`
(`app` → `chrono/detail`, `hub` → `exec/detail`, `metrics` → `hub/detail`,
`recorder` → `chrono/detail`), the `tools/` daemons include `detail/` of the
modules they wrap, and 863 references use `core/detail` for what are in fact
public utilities (`json_field`, `fault_injection`, `int128`).

Now is the right time: the coverage ratchet just reached 94 %, so structural
moves are protected by tests, and the `exec` / `sm` / `phm` surface is stable
enough to move shared message types without chasing in-flight features.

## What Changes

- Add a **module layering gate** (`cmake/check_layering.py`) that derives the
  module include graph, enforces a declared rank table, forbids includes of
  another module's `detail/`, and compares the result with a dated baseline
  (`cmake/layering-baseline.tsv`) that may only shrink. Wire it into
  `scripts/run-quality-gates.sh`, the git hooks and CI, like the ratchet gate.
- Introduce a **`contracts` module** (`include/nexigen/contracts/`, namespace
  `nexigen::contracts`, header-only, depends on `core` and the `com` payload
  concepts only) that owns the shared lifecycle and recovery vocabulary:
  state ack/command/result/query payloads, application and app state, recovery
  request/response/ack/notification/reason payloads, group state payload,
  trigger request/response. `exec`, `sm`, `phm`, `app` and `tracing` consume it
  downward.
- Leave **forwarding shim headers** at every old path (same `using` pattern as
  the `fixed_writer` / `settings_io` moves) so external consumers keep
  compiling; the gate ignores marked shims and a later change removes them.
- Move `hub/detail/http_parse.hpp` into `core` (header-only, stdlib only) so
  `metrics` stops depending on `hub`; `hub` keeps a shim.
- Move `tracing/detail/trace_daemon_session.hpp` out of the library module into
  the private sources of `nexigen-traced` (its only non-test consumer), removing
  the `tracing` → `exec`/`sm` edge.
- Rank `hw` above `app` and `recorder` in the declared table, which makes its
  existing includes legal without moving code.
- Replace foreign `detail/` includes with public headers where the content is
  genuinely shared (`chrono` time-base access for `app`/daemons,
  `exec` system helpers for `hub`, `core` utilities); remaining `core/detail`
  references are baselined, not rewritten here.
- Update `docs/architecture.md` (module list, rank diagram, rules that are now
  mechanically checked), `GLOSSARY.md` / `GLOSSARY_RUS.md` (contracts module,
  rank, shim header) and `docs/agents/quality-gates.md`.

Explicit non-goals, tracked as follow-up changes in `design.md`: splitting
`core` into vocabulary and runtime parts, decomposing `exec`/`application.hpp`,
per-module `CMakeLists.txt`, and promoting `core/detail` utilities to public
headers.

## Capabilities

### New Capabilities

- `quality/module-layering`: the declared module rank table, the include-graph
  gate, the foreign-`detail/` rule, the shrink-only baseline and the shim
  exemption.
- `contracts/shared-contracts`: the `contracts` module — which payloads it owns,
  that it depends only on `core` and `com` payload concepts, that old include
  paths keep working through shims, and that moving a payload does not change
  its layout, JSON form, `to_string` or formatter output.

### Modified Capabilities

None. Behavior of `exec`, `sm`, `phm`, `app`, `tracing`, `metrics` and `hub`
visible to users does not change; only header ownership does. Existing specs
refer to behavior, not file paths, so no delta is required.

## Impact

- **Performance / latency / memory:** none. Moved types are plain
  trivially-copyable payloads and enums; `using` aliases and forwarding headers
  generate no code. No change to any hot path, no allocation, no atomic, no
  change to ns-gates. Build time is expected to improve slightly or stay
  neutral (fewer transitive includes in `app` and `tracing`); the
  `check_build_budget` fan-in limit (150) and foundational-header list must still
  pass with the new headers.
- **Observability:** no new runtime event, metric or log. The new gate only
  reports on the source tree (decision recorded in `design.md`; no `OBS-*`
  scenario applies).
- **APIs:** new public namespace `nexigen::contracts`; old `exec::`, `sm::`,
  `phm::` names stay as aliases. Source-compatible; the transport type identity
  of moved payloads is an explicit risk handled in `design.md`.
- **Code:** about 45 files reference the moved headers
  (`include/`, `src/`, `tests/`, `tools/`, `examples/`); `CMakeLists.txt`,
  `scripts/run-quality-gates.sh`, `.githooks/`, `.github/workflows/ci.yml`.
- **Docs:** `docs/architecture.md`, `docs/agents/quality-gates.md`, GLOSSARY
  files; a new ADR (`docs/adr/0015-module-layering.md`).
