# Design

## Context

See `proposal.md` — Why. Baseline facts on the current working tree (includes
uncommitted `nexigen-probe`; active in-progress changes `nexigen-observe` and
`nexigen-metrics-bridge` are ignored): 19 modules, 632 headers (579 public +
53 detail), 272 `src/` `.cpp`, 21 CLI tools, 215 capabilities, 1 732
requirements, 5 092 scenarios, 100 ADRs, 390 archived changes.

Current privileged surface:

- `tools/nexigen-probe` (23 211 lines across 115 C++/HPP files with
  `tools/probe-protocol`), option `NEXIGEN_BUILD_PROBE` default `OFF` in
  `cmake/ProbeOptions.cmake`, Linux-only, and `install(TARGETS nexigen-probe
  RUNTIME ...)` only;
- production sources reference `CAP_BPF`, `CAP_PERFMON`, `CAP_SYS_ADMIN`,
  `CAP_SYS_PTRACE` (plus Linux ambient constants `CAP_AMBIENT*` used for
  capability drop, which are not privilege requests);
- no production source in `tools/nexigen-probe` or `tools/probe-protocol`
  contains the banned control/actuation tokens below; no other `tools/*`
  production source references `CAP_*` privilege tokens;
- `tools/nexigen-probe/tests` exists and registers `add_test` entries in its
  CMakeLists.

Prerequisite: `nexigen-probe` closeout must be completed (scenario-map
regeneration, traceability/risk rows, `--update-floors`, commit) before this
change can leave the quality gates green; its current missing traceability
rows and stale scenario map are not caused by this change.

## Goals / Non-Goals

**Goals:**

- Declare privileged tools explicitly in one registry and one deterministic
  gate, with least-privilege exact capability matching and read-only source
  constraints.
- Register `tools/nexigen-probe` as the first privileged tool without changing
  its behavior.
- Make the rule normative (architecture-rules section 12, AGENTS.md pointer,
  ADR 0102, `docs/agents/privileged-tools.md`).
- Add capability `quality/privileged-tools` with 8 testable scenarios, fixture
  test and CTest registration; add traceability/risk rows and update floors.

**Non-Goals:**

- No change to probe code, its protocol, CMake options, runtime behavior,
  public headers, module ranks, CLI count or existing gate thresholds.
- No new privileged tool and no change to `NEXIGEN_BUILD_PROBE`/`PROBE`
  default.
- No general syscall sandbox or seccomp checker; this is a source/CMake/registry
  policy gate, not a runtime confinement mechanism.
- No permission for `read_only=false`; control/actuation privileged tools
  would need a future ADR and rule revision.

## Decisions

### D1. Registry `cmake/privileged-tools.tsv`

Strict TSV header:

```tsv
# tool	option	capabilities	read_only	adr
tools/nexigen-probe	NEXIGEN_BUILD_PROBE	CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE	true	0102-privileged-tool-boundary.md
```

Validation:

- relative POSIX `tools/<dir>` path, no `..`, directory exists with
  `CMakeLists.txt`; duplicate rows, empty fields and surrounding whitespace
  fail;
- `option` is a single CMake option identifier; `capabilities` is a
  comma-separated sorted unique list drawn from the allowed set
  `CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`, `CAP_SYS_PTRACE`,
  `CAP_NET_ADMIN`, `CAP_DAC_READ_SEARCH` (empty list represented by `none`);
- `read_only` must be exactly `true` (a privileged tool with control/actuation
  capability fails and requires intentional contract extension later);
- `adr` is a file name under `docs/adr/`, exists, mentions
  `privileged-tools` and the tool path.

### D2. Gate `cmake/check_privileged_tools.py`

Deterministic, build-free Python check (`--root`, `--registry`, `--report`,
`--self-test` optional; exit 0 clean / 1 violation / 2 usage/read error):

1. **Option default OFF:** find `option(<option> "<help>" OFF)` across
   `CMakeLists.txt`, `cmake/*.cmake` and `tools/**/CMakeLists.txt`; missing or
   non-OFF default fails naming tool and option.
2. **Unregistered tool detection and capability matching:** scan all
   `tools/*/` production sources (`.cpp`, `.hpp`, `.h`, `.cc`; exclude any
   `/tests/` directory and `tools/probe-protocol/` only when it has no
   capabilities — its production sources currently have none and are scanned
   normally). Extract `CAP_[A-Z0-9_]+` tokens excluding `CAP_AMBIENT*`,
   `CAP_LAST_CAP`, `CAP_UNKNOWN` and the diagnostic-only `CAP_IPC_LOCK`
   warning text in unprivileged `tools/nexigen-sm/main.cpp` (`CAP_IPC_LOCK` is
   not a privileged-tool capability request). Any token in an unlisted tool
   fails naming tool/token; for a listed tool, the set must equal the registry
   set, and any missing/extra token fails naming both sets.
3. **Read-only mutation tokens:** in production sources of each registered
   privileged tool, reject `cgroup.procs`, `cgroup.subtree_control`,
   `cgroup.threads`, `kprobe_events`, `sysctl(`, `mount(`, `umount(`,
   `reboot(`, `kexec_load`, `setns(`, `unshare(`, `sethostname(`,
   `init_module`, `finit_module`, `delete_module` (tests excluded; offline
   snapshot file writes and capability-drop calls remain allowed). Failure
   names tool/token/file:line.
4. **Packaging/header isolation:** inspect CMake files under the registered
   tool directory; reject `FILE_SET HEADERS`, `install(DIRECTORY`,
   `install(FILES`, repository `include/nexigen/` references and any install
   of headers; only `install(TARGETS <tool> RUNTIME ...)` is allowed.
   Repository header ownership under `include/nexigen/` is delegated to and
   enforced by `cmake/check_link_graph.py`; the privileged gate checks the
   tool CMake declarations.
5. **Security tests and ADR:** require `tools/<tool>/tests` directory with at
   least one test source and an `add_test(` in the tool's CMake subtree; ADR
   checks per D1.
6. **Stale/registry errors:** missing tool directory, missing ADR, duplicate,
   malformed row, unknown capability or `read_only != true` fail naming row and
   problem. `--report` prints registered tools and counts.

Self-test fixtures cover each failure and a valid pass; no compiler, build
tree or PyYAML.

### D3. Capability, traceability and floors

- New capability `quality/privileged-tools` in
  `openspec/specs/quality/privileged-tools/spec.md` (ADDED via change): one
  requirement body 475 chars with 8 scenarios (unregistered, capability drift,
  option default, installed headers, read-only mutation, ADR/tests, stale row,
  valid tool).
- Add fixture test `tests/quality/privileged_tools_gate_test.py` with one
  `@scenario quality/privileged-tools#<heading>` annotation beside each of 8
  assertions, using temporary fixture trees and invoking
  `cmake/check_privileged_tools.py --root ...`.
- Register `nexigen_privileged_tools_gate` (runs gate on real root) and
  `nexigen_privileged_tools_gate_selftest` (runs fixture test) in both
  Python-present and Python-absent branches of `tests/CMakeLists.txt`; add
  `check_privileged_tools` to `QUALITY_GATE` runner `GATE_NAMES` near
  `check_public_surface`.
- Add `quality/privileged-tools` row to `quality/traceability.tsv` with
  `nexigen_privileged_tools_gate,nexigen_privileged_tools_gate_selftest` and
  to `quality/traceability-risk.tsv` as `standard`, floor `100.0` (8/8 bound
  at baseline; reason "security boundary gate"). Regenerate
  `quality/scenario-map.tsv` after archive and run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` per ADR 0099 to
  raise floors to truncated measured shares; existing probe closeout rows
  must already be present.

### D4. Rule 12.1, ADR 0102, docs and archive

- Add `## 12. Privileged tools` to `docs/agents/architecture-rules.md` with
  rule **12.1** (`[now]`, `cmake/check_privileged_tools.py`, ADR 0102):
  privileged tools are the registered exceptions under `tools/`; one row in
  `cmake/privileged-tools.tsv` names tool dir, opt-in option default OFF,
  exact capability set, `read_only=true` and ADR; production sources contain
  no control/actuation syscalls/strings; tool CMake installs only the
  executable, no headers; tests and security ADR are required; new privileged
  behavior requires registry/ADR update. Add AGENTS.md Architecture pointer.
- Add `docs/agents/privileged-tools.md` documenting policy, registry schema,
  gate checks, capability/diagnostic rules and security-review checklist.
- Add ADR **0102** (Accepted, 2026-12-25) recording the boundary, initial
  probe row, capability allowlist, read-only token policy, rejected
  alternatives (per-tool scripts, review-only rule, blanket syscall ban
  including offline file writes, moving privileged code into public modules,
  permitting `read_only=false` now) and verification.
- Update `docs/agents/quality-gates.md` gate table and privileged-tools
  section, `docs/architecture.md` privileged-tool section, `CHANGELOG.md`,
  generated facts (`check_architecture_docs.py --root . --write` twice),
  `docs/project-overview-rus.doc`, and append-only `amendment.md` entries.
  While active, `expected-facts.tsv` `before` must match computed facts; if
  ADR 0102 is added before archive, rebase `before` `adrs` 100 -> 101 (after
  stays 101).
- Expected facts after archive: 19 modules, 632 headers (579 public + 53
  detail), 272 `source_cpp`, 21 CLI tools, capabilities 215 -> **216**,
  requirements 1 732 -> **1 733**, scenarios 5 092 -> **5 100**, ADRs
  100 -> **101**, archived changes 390 -> **391**.
