# Proposal

## Why

The packaging spec says "every **public** header" is installed, but the implementation is
`install(DIRECTORY include/nexigen ...)`: it installs the directory, so **95 `detail/`
headers** ship with the package, and `detail/` is exactly what the architecture rules call
private.

The package cannot even be fixed by excluding `detail/` today, because **54 public headers
include their own module's `detail/`** and would stop compiling for consumers:

| Module | Public headers including own `detail/` |
|---|---:|
| `com` | 15 |
| `metrics` | 9 |
| `logging` | 8 |
| `tracing` | 8 |
| `chrono` | 4 |
| `hw` | 3 |
| `synchro` | 3 |
| `app` | 2 |
| `core` | 1 |
| `exec` | 1 |
| **total** | **54** |

`metrics/meter.hpp` is the clearest case: the public metering API includes
`metrics/detail/layout.hpp`. The layering gate cannot see this, because it only forbids
*another* module's `detail/`; the rule "`detail/` is private" is therefore true inside the
repository and false for the package.

The practical cost: an installed consumer can (and will) depend on internals, so any
detail refactor is a breaking change in disguise, and the header set a release promises is
larger than the set the project actually supports.

## What Changes

- Add a **detail-privacy gate** (`cmake/check_detail_privacy.py`,
  `cmake/detail-api-baseline.tsv`): a public header under `include/nexigen/<module>/`
  (not under `detail/`) SHALL NOT include `nexigen/<module>/detail/...`. Existing cases
  are recorded with a deadline and a reason and may only shrink.
- Migrate the 54 headers, module by module, with a rule per case:
  - a `detail/` type used only inside inline bodies → move the definition to a compiled
    unit (cold path) or promote the type;
  - a `detail/` type held as a member → opaque member or a promoted public type;
  - a `detail/` type returned by value in a signature → promote it (it is already API).
  `metrics` first (9), then `com` (15) and `logging`/`tracing` (8 each), then the rest.
- Stop installing internals: `install(TARGETS ... FILE_SET HEADERS)` (from
  `module-surface`) or, before that lands, `install(DIRECTORY ... PATTERN "detail"
  EXCLUDE)`. Exclusion is the **last** step per module, after that module's public headers
  no longer depend on its `detail/`.
- Add a **public-header self-containment test**: compile one translation unit per public
  header against the installed tree (`tests/packaging/public_headers`), so a missing
  include is a packaging failure, not a consumer's discovery.
- Update the packaging spec (install requirement), `docs/agents/architecture-rules.md`
  (`detail/` is private to the module *and to the package*) and add an ADR.

Non-goals: renaming `detail/` to `private/`, moving any public header between modules,
changing the C++ API (promotions keep the type and its name; only its header path may
change, with a shim), and touching the archives or the exported targets.

## Capabilities

### New Capabilities

- `quality/detail-privacy`: a public header does not include its module's `detail/`
  headers, the gate and dated baseline that enforce it, and the migration rule.

### Modified Capabilities

- `packaging`: the install requirement currently says "every public header" while the
  implementation installs every header. The requirement is restated so that a public header
  is defined as one not under `detail/`, `detail/` headers are not installed, and every
  installed public header is self-contained and compiles on its own.

## Impact

- **Performance / latency / memory:** none at run time. Cold-path definitions moving to
  compiled units do not affect hot paths; no allocation, atomic or ns-gate changes. Compile
  time moves in the direction the closure budget measures (fewer transitive includes for
  public headers; the budget gate from `split-application` reports it).
- **Observability:** none. No runtime event, metric or log; the gate reports on the tree only.
- **APIs / package:** the installed header set shrinks to the public set. A consumer that
  included a `detail/` header directly breaks **by design**; the ADR lists a deprecation
  window and the release note. Promoted types keep their names; a promoted `detail/` header
  is deleted rather than shimmed, while a public header moved between public paths leaves a
  shim inside `include/` (ADR 0019).
- **Code:** 54 public headers across 10 modules, `install(...)` rule,
  `cmake/check_detail_privacy.py` + baseline, `tests/packaging/public_headers`,
  `cmake/check_link_graph.py` (reuse the ownership map from `module-surface` when present).
- **Docs:** packaging spec delta, ADR (next free number; 0020 unless the earlier changes
  keep their numbers), `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, GLOSSARY.
