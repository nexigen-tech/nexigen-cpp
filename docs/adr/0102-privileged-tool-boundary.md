# ADR 0102: Privileged-tool boundary — registered opt-in read-only tools

- **Status:** Accepted
- **Date:** 2026-12-25
- **Change:** `privileged-tools-contract`
- **Specs:** `quality/privileged-tools`
- **Decision:** Privileged executables are explicit, reviewed exceptions under
  `tools/`, declared in the strict five-column registry
  `cmake/privileged-tools.tsv` (`tool`, `option`, `capabilities`, `read_only`,
  `adr`) and enforced by the deterministic, compiler-free gate
  `cmake/check_privileged_tools.py` (rule 12.1, capability
  `privileged-tools`). The initial row registers `tools/nexigen-probe` with
  option `NEXIGEN_BUILD_PROBE` (default `OFF`), capabilities
  `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`, `read_only=true` and
  this ADR. Every privileged tool requests only the allowed capability subset
  (`CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`, `CAP_SYS_PTRACE`, `CAP_NET_ADMIN`,
  `CAP_DAC_READ_SEARCH`), exactly matches its registry row, contains no
  control/actuation tokens in production sources, installs only its executable
  `RUNTIME` artifact (no headers, directories, files or `FILE_SET HEADERS`),
  ships security tests with `add_test`, and names an accepted ADR mentioning
  `privileged-tools` and its tool path. No production code, API, header,
  target, threshold or floor changes.
- **Gates:** `openspec validate privileged-tools-contract --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_privileged_tools.py --root . --report`,
  `python3 tests/quality/privileged_tools_gate_test.py`,
  `python3 cmake/quality_gate_runner.py --root .`,
  `scripts/run-quality-gates.sh`.
- **Follows:** ADR 0015, ADR 0048, ADR 0091, ADR 0099

## Context

`tools/nexigen-probe` is the first privileged executable in the repository. It
runs as root or with `CAP_PERFMON`/`CAP_BPF`/`CAP_SYS_ADMIN`/`CAP_SYS_PTRACE`,
uses eBPF, reads host state, serves a versioned Unix-socket protocol and drops
capabilities after initialization. Its ~23 000 lines of tool-local code are
deliberately isolated, but the repository had no architectural contract for
privileged tools: no ADR recorded the boundary, no registry declared which tool
directories may request capabilities or which build option keeps them opt-in,
and no gate stopped a future tool from silently adding `CAP_*` usage,
installing headers, adding control/actuation syscalls, or shipping without
security tests and an accepted ADR. Introducing the contract while the probe is
the only privileged tool keeps the exception narrow before `nexigen-observe`
and `nexigen-metrics-bridge` grow.

## Decision

### D1. Registry schema

`cmake/privileged-tools.tsv` starts with the exact header:

```tsv
# tool	option	capabilities	read_only	adr
tools/nexigen-probe	NEXIGEN_BUILD_PROBE	CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE	true	0102-privileged-tool-boundary.md
```

Each row names a relative POSIX `tools/<tool>` directory containing a
`CMakeLists.txt`; a single CMake option identifier; a comma-separated sorted
unique capability list drawn from the allowed set (or `none`); `read_only`
exactly `true`; and a file name under `docs/adr/` whose accepted record mentions
`privileged-tools` and the tool path. Empty fields, surrounding whitespace,
duplicate rows, missing tool directories, unknown capabilities and non-`true`
`read_only` fail.

### D2. Capability allowlist and diagnostics

The allowed capability set is `CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`,
`CAP_SYS_PTRACE`, `CAP_NET_ADMIN` and `CAP_DAC_READ_SEARCH`. Production sources
(`.cpp`, `.hpp`, `.h`, `.cc`, excluding `tests/`) under every `tools/*`
directory are scanned for `CAP_[A-Z0-9_]+` tokens. Linux ambient and diagnostic
constants (`CAP_AMBIENT*`, `CAP_LAST_CAP`, `CAP_IPC_LOCK`, `CAP_UNKNOWN`) are
ignored. A capability token in an unregistered tool fails; a registered tool's
token set must equal its row exactly, reporting missing and unexpected
capabilities. The option must be declared in the root, `cmake/` or `tools/`
CMake files with an explicit `OFF` default.

### D3. Read-only token policy

Registered privileged-tool production sources (tests excluded) must not contain
control or actuation tokens: `cgroup.procs`, `cgroup.subtree_control`,
`cgroup.threads`, `kprobe_events`, `sysctl(`, `mount(`, `umount(`, `unmount(`,
`reboot(`, `kexec_load`, `setns(`, `unshare(`, `sethostname(`, `init_module`,
`finit_module` or `delete_module`. Offline snapshot writes, read-only
`/proc`/`/sys` reads and capability-dropping calls remain allowed. Any match
fails naming tool, token and file:line.

### D4. Packaging, tests and ADR isolation

Tool CMake files under the registered directory may contain no
`FILE_SET HEADERS`, no `install(DIRECTORY`/`install(FILES)`, no reference to
repository `include/nexigen/` headers and no `install()` other than
`install(TARGETS <tool> RUNTIME ...)`. Repository header ownership under
`include/nexigen/` is delegated to and enforced by `cmake/check_link_graph.py`;
the privileged-tools gate checks the tool CMake declarations. Each registered
tool requires a `tests/`
directory with at least one test file and an `add_test(` registration in its
CMake subtree, plus the accepted ADR from D1. `nexigen-probe`'s existing
`install(TARGETS nexigen-probe RUNTIME ...)` and tool tests satisfy the
contract unchanged.

### D5. Gate, tests and normative rule

`cmake/check_privileged_tools.py` implements D1–D4 with `--root`, `--registry`,
`--report` and `--self-test`; exit 0 clean, 1 violation, 2 usage/read error; no
compiler or build tree. It is wired into `cmake/quality_gate_runner.py`, CTest
(`nexigen_privileged_tools_gate` and `nexigen_privileged_tools_gate_selftest`
in both Python branches), the fixture suite
`tests/quality/privileged_tools_gate_test.py` binding all eight scenarios, and
the `quality/privileged-tools` traceability/risk rows. Rule 12.1 in
`docs/agents/architecture-rules.md`, the `AGENTS.md` pointer and
`docs/agents/privileged-tools.md` carry the policy and security-review
checklist.

## Rejected alternatives

- **Per-tool ad hoc check scripts.** They duplicate registry parsing, drift
  checks and diagnostics, and each new tool can forget one; one deterministic
  gate over one declarative registry keeps the boundary auditable.
- **Review-only rule with no gate.** Capability creep, header installs and
  actuation tokens would rely on reviewer memory across a 23 000-line tool
  tree; rule 12.1 is mechanical instead.
- **Blanket ban on all writes/syscalls.** Offline snapshot writes and
  read-only host collection are part of the probe contract; only named
  control/actuation operations are forbidden.
- **Move privileged code into public library modules.** The probe stays a
  tool-local exception; privileged dependencies and installation would leak
  into the public API and every consumer.
- **Permit `read_only=false` rows now.** A control/actuation privileged tool
  needs a future ADR and explicit rule revision; silently accepting `false`
  would make the boundary unenforceable.

## Verification

- Static/spec gates: strict change and specs validation, archived validation,
  privileged-tools gate on the real tree (1 registered tool
  `tools/nexigen-probe`) and its fixture/self-test, quality-gate runner,
  ratchet, scenario map, traceability, architecture-docs and docs-link gates.
- Fixture failure modes: unregistered tool, capability drift, missing/ON
  option, installed headers/directory/`FILE_SET HEADERS`, banned read-only
  token, missing tests/ADR mention, stale/malformed/duplicate/`read_only=false`
  row, valid pass, and ignored `CAP_AMBIENT*` constants.
- Build/test checks: targeted quality CTests, both coverage tiers and the
  canonical sequential eight-cell test matrix with `-j 64`. Static gates and
  targeted quality CTests passed. The recorded heavy runs surfaced
  pre-existing baseline failures outside this tooling-only change: a TSan data
  race in `include/nexigen/metrics/iceoryx2_metric_sink.hpp` in `tsan-com`,
  existing coverage-floor debt in both tiers, and a flaky
  `nexigen_app_phase_tests` failure in `release-com` that passed on standalone
  rerun; these are tracked separately.
- Expected facts after archive: 19 modules, 632 headers (579 public + 53
  detail), 272 `src/` `.cpp`, 21 CLI tools, 216 capabilities, 1 733
  requirements, 5 100 scenarios, 101 ADRs, 391 archived changes.
