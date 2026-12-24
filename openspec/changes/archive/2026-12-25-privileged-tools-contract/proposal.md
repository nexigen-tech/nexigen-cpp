# Proposal

## Why

`nexigen-probe` is the first privileged executable in the repository: root or
`CAP_PERFMON`/`CAP_BPF`/`CAP_SYS_ADMIN`/`CAP_SYS_PTRACE`, eBPF, read-only
host collection, Unix-socket IPC, capability dropping, and about 23 000 lines
of tool-local code. Its design is deliberately isolated, but the repository
has no architectural contract for privileged tools:

- no ADR records the privileged boundary, ownership, capability allowlist or
  read-only/no-actuation promise;
- no registry declares which tool directories are allowed to request
  capabilities and which build option makes them opt-in;
- no gate stops a future tool from silently adding `CAP_*` usage, installing
  headers, adding control/actuation syscalls, or shipping without security
  tests and an accepted ADR;
- `tools/nexigen-probe` is currently the only privileged tool, so introducing
  the contract now is cheap and prevents privilege creep as `nexigen-observe`
  and `nexigen-metrics-bridge` grow.

This change adds the privileged-tool registry, the deterministic
`check_privileged_tools.py` gate, a new capability `quality/privileged-tools`,
rule 12.1 in the architecture rules, ADR 0102, and a security-test fixture. It
does not change probe behavior; it registers and verifies the existing tool.

Baseline on the current working tree (includes uncommitted `nexigen-probe`
implementation and specs; active `nexigen-observe`/`nexigen-metrics-bridge`
artifacts are ignored): 19 modules, 632 headers (579 public + 53 detail), 272
`src/` `.cpp`, 21 CLI tools, 215 capabilities, 1 732 requirements, 5 092
scenarios, 100 ADRs, 390 archived changes. Note: current traceability gates
are red because the uncommitted probe closeout has not yet regenerated
`quality/scenario-map.tsv` and added probe traceability/risk rows; that
closeout is a prerequisite for implementing this change's gates green.

## What Changes

- **Add the privileged-tools registry** `cmake/privileged-tools.tsv` with
  header `# tool<TAB>option<TAB>capabilities<TAB>read_only<TAB>adr`. The single
  initial row registers `tools/nexigen-probe`, option `NEXIGEN_BUILD_PROBE`,
  capabilities `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`,
  `read_only=true`, ADR `0102-privileged-tool-boundary.md`.
- **Add the deterministic gate `cmake/check_privileged_tools.py`** (no
  compiler/build tree):
  - validates the strict 5-column registry (existing `tools/<tool>`,
    duplicate/malformed/unknown-capability checks, `read_only` must be `true`,
    ADR exists and mentions `privileged-tools` and the tool path);
  - requires each tool's option to be declared in CMake with default `OFF`
    and requires tests under `tools/<tool>/tests` with `add_test`;
  - scans production sources of all tools (excluding `tests/`) for `CAP_*`
    tokens (ignoring Linux ambient-capability constants), failing for
    unregistered tools and for any token outside the row's exact capability
    set;
  - rejects banned control/actuation tokens in privileged-tool production
    sources (`cgroup.procs`, `cgroup.subtree_control`, `cgroup.threads`,
    `kprobe_events`, `sysctl(`, `mount(`, `umount(`, `reboot(`, `kexec_load`,
    `setns(`, `unshare(`, `sethostname(`, `init_module`, `finit_module`,
    `delete_module`);
  - rejects header/directory installation in privileged tool CMake (only
    `install(TARGETS ... RUNTIME ...)` is allowed; no `FILE_SET HEADERS`, no
    `install(DIRECTORY`/`install(FILES)`); stale rows fail;
  - supports `--root`, `--registry`, `--report`; exit 0 clean / 1 violation /
    2 usage or read error.
- **Wire the gate and tests.** Add `check_privileged_tools` to
  `cmake/quality_gate_runner.py`; add CTest entries
  `nexigen_privileged_tools_gate` and
  `nexigen_privileged_tools_gate_selftest` in both Python-present and
  Python-absent branches of `tests/CMakeLists.txt`; add fixture test
  `tests/quality/privileged_tools_gate_test.py` with one `@scenario
  quality/privileged-tools#<heading>` annotation beside each of the 8 spec
  scenarios. Register `quality/privileged-tools` in `quality/traceability.tsv`
  (owners `nexigen_privileged_tools_gate`,
  `nexigen_privileged_tools_gate_selftest`) and
  `quality/traceability-risk.tsv` (`standard`, floor `100.0`, reason
  security-boundary gate with 8/8 bound scenarios); regenerate
  `quality/scenario-map.tsv` and run `gen_scenario_map.py --update-floors` in
  archive closeout per ADR 0099.
- **Add the architectural rule and ADR.** Add section 12 / rule **12.1** to
  `docs/agents/architecture-rules.md` and a pointer in `AGENTS.md`:
  privileged tools are registered exceptions under `tools/`, opt-in OFF,
  read-only, exact-capability, no installed headers, tests + ADR; new
  privileged behavior requires registry/ADR update. Add `docs/agents/privileged-tools.md`
  with the policy, registry contract and security-review checklist; add ADR
  **0102** (Accepted, 2026-12-25) covering the boundary, initial `nexigen-probe`
  row, capability/read-only guarantees, rejected alternatives (per-tool
  scripts, review-only rule, blanket syscall bans that block offline snapshot
  writes, moving privileged code into public modules), and verification.
- **Spec delta and records.** Add new capability `quality/privileged-tools` with
  one requirement `Privileged tools are registered, opt-in, read-only and
  capability-matched` (body 475 characters, 8 scenarios; capabilities
  215 -> **216**, requirements 1 732 -> **1 733**, scenarios 5 092 -> **5 100**).
  Add ADR 0102 (`adrs` 100 -> **101**), archived changes 390 -> **391**.
  Update `docs/agents/quality-gates.md` gate table/current state,
  `docs/architecture.md` privileged-tool section, `CHANGELOG.md`, generated
  facts/overviews and append-only archive amendments. No production behavior,
  API, header, target, threshold or floor lowering.

## Capabilities

### New Capabilities

- `quality/privileged-tools`: registry and gate contract for privileged tools
  under `tools/`: opt-in OFF build, exact declared capability set, read-only
  production sources, no installed headers, tests and ADR, stale/unregistered
  failures (8 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** tooling/governance only; zero runtime
  effect (0 ns, 0 bytes), no production binary/header/API change. The gate is
  a cold Python text/TSV scan with no compiler or build tree.
- **Tooling/tests:** new `cmake/privileged-tools.tsv`,
  `cmake/check_privileged_tools.py`, new
  `tests/quality/privileged_tools_gate_test.py` + two Python CTests in
  `tests/CMakeLists.txt`; `cmake/quality_gate_runner.py`; `quality/traceability.tsv`,
  `quality/traceability-risk.tsv`, regenerated `quality/scenario-map.tsv` and
  raised floors via `--update-floors`; no new compiled target.
- **Specs/docs/records:** new `quality/privileged-tools` spec; ADR 0102 +
  `docs/adr/README.md`; rule 12.1 in `docs/agents/architecture-rules.md` +
  `AGENTS.md`; new `docs/agents/privileged-tools.md`; `docs/agents/quality-gates.md`;
  `docs/architecture.md`; `CHANGELOG.md`; generated facts and Russian overview
  `.doc`; append-only `amendment.md` entries.
- **Gates:** `openspec validate privileged-tools-contract --strict`;
  `openspec validate --specs --strict` (216/0 after archive);
  `python3 cmake/check_privileged_tools.py --root . --report` (1 registered
  tool: `tools/nexigen-probe`) and its self-test/fixture test;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (after archive 5 100 scenarios, floors updated);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/privileged_tools_gate_test.py`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64`.
- **Expected facts after archive:** modules 19; headers 632 (579 public + 53
  detail); `source_cpp` 272; CLI tools 21; capabilities **215 -> 216**;
  requirements **1 732 -> 1 733**; scenarios **5 092 -> 5 100**; ADRs
  **100 -> 101**; archived changes **390 -> 391**.
