# Privileged tools

Privileged executables are the explicit, reviewed exceptions under `tools/`
that may request Linux capabilities. The authoritative rules are rule 12.1 in
`docs/agents/architecture-rules.md`, ADR 0102 and capability
`quality/privileged-tools`; the gate is `cmake/check_privileged_tools.py`.

## Policy

- A privileged tool is read-only by construction. It may observe host state
  through read-only `/proc`/`/sys` files, read-only ioctls or bounded eBPF
  accounting, and may write offline snapshot artifacts. It must not actuate
  the host or control workloads.
- Every privileged tool is an opt-in exception behind a CMake option whose
  default is `OFF`; COM-free builds still succeed with the option off.
- The tool requests only capabilities from the allowed set
  (`CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`, `CAP_SYS_PTRACE`,
  `CAP_NET_ADMIN`, `CAP_DAC_READ_SEARCH`) and requests exactly the row's set.
  Dropping capabilities after initialization keeps the least-privilege
  contract; ambient/diagnostic constants `CAP_AMBIENT*`, `CAP_LAST_CAP`,
  `CAP_IPC_LOCK` and `CAP_UNKNOWN` are not privilege requests.
- The tool installs only its executable `RUNTIME` target. It installs no
  headers, directories, files or `FILE_SET HEADERS`, and its CMake files do
  not reference repository `include/nexigen/` headers.
- The tool ships security tests under `tools/<tool>/tests` registered with
  `add_test`, and an accepted ADR under `docs/adr/` that mentions
  `privileged-tools` and the tool path.
- New privileged behavior requires an updated registry row and ADR; adding a
  capability, a control/actuation operation or a new privileged tool is a
  reviewed contract change, not an incidental code edit.

## Registry schema

`cmake/privileged-tools.tsv` is a strict five-column TSV:

```tsv
# tool	option	capabilities	read_only	adr
tools/nexigen-probe	NEXIGEN_BUILD_PROBE	CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE	true	0102-privileged-tool-boundary.md
```

- `tool`: relative POSIX `tools/<tool>` directory with a `CMakeLists.txt`,
  no `..` or empty segments; duplicates and stale rows fail.
- `option`: one CMake option identifier, declared in root `CMakeLists.txt`,
  `cmake/*.cmake` or `tools/**/CMakeLists.txt` with an explicit `OFF` default.
- `capabilities`: comma-separated, sorted, unique subset of the allowed set,
  or `none` for an empty set.
- `read_only`: exactly `true`; any other value fails.
- `adr`: file name under `docs/adr/`, accepted, mentions `privileged-tools`
  and the tool path.
- Blank lines and full-line `#` comments after the header are ignored; empty
  fields and surrounding whitespace are rejected.

`tools/nexigen-probe` is currently the only registered privileged tool
(`NEXIGEN_BUILD_PROBE=OFF` by default, read-only).

## Gate checks

`python3 cmake/check_privileged_tools.py --root . --report` runs without a
compiler or build tree and exits `0` clean, `1` violation, `2` usage or read
error.

1. **Registry and ADR:** strict five-column parsing, path/option/capability
   validation, sorted unique known capabilities, `read_only=true`, duplicate
   and stale row rejection, ADR existence/acceptance/mentions.
2. **Opt-in default:** each row's option is declared in CMake with `OFF`.
3. **Capability scan:** production sources (`.cpp`, `.hpp`, `.h`, `.cc`;
   `tests/` excluded) of all `tools/*` directories are scanned for
   `CAP_[A-Z0-9_]+` tokens ignoring `CAP_AMBIENT*`, `CAP_LAST_CAP`,
   `CAP_IPC_LOCK` and `CAP_UNKNOWN`. An unregistered tool fails; a registered
   tool's token set must equal its row (missing and extra tokens fail).
4. **Read-only tokens:** registered production sources reject `cgroup.procs`,
   `cgroup.subtree_control`, `cgroup.threads`, `kprobe_events`, `sysctl(`,
   `mount(`, `umount(`, `unmount(`, `reboot(`, `kexec_load`, `setns(`,
   `unshare(`, `sethostname(`, `init_module`, `finit_module` and
   `delete_module`, naming tool, token and file:line.
5. **Packaging:** registered tool CMake rejects `FILE_SET HEADERS`,
   `install(DIRECTORY`, `install(FILES`, repository `include/nexigen/`
   references and any `install()` other than `install(TARGETS <tool> RUNTIME
   ...)`. Repository header ownership under `include/nexigen/` is delegated to
   and enforced by `cmake/check_link_graph.py`; this gate checks the tool CMake
   declarations.
6. **Tests:** registered tool requires `tools/<tool>/tests` with at least one
   file and an `add_test(` registration in its CMake subtree.

The gate is registered in `cmake/quality_gate_runner.py`, CTest
(`nexigen_privileged_tools_gate` and `nexigen_privileged_tools_gate_selftest`
in both Python branches) and `quality/traceability.tsv` /
`quality/traceability-risk.tsv`. The fixture suite
`tests/quality/privileged_tools_gate_test.py` binds the eight scenarios.

## Capability and diagnostic rules

- Read-only collection: PMU/`perf_event_open`, resctrl, bounded eBPF
  accounting, NVMe SMART/admin read-only queries and GPU sysfs/hwmon. Offline
  snapshot file writes are allowed; they are not host actuation.
- Diagnostics name the exact capability (`CAP_PERFMON`, `CAP_BPF`,
  `CAP_SYS_ADMIN`, `CAP_SYS_PTRACE`) and source in capability-missing messages.
  `CAP_UNKNOWN` is only a fallback spelling, never a request.
- Drop unretained capabilities after initialization, set `no_new_privs` and
  keep only the capabilities an enabled source still needs.
- Never use control/actuation tokens or syscalls in production sources; a
  future control tool requires a new ADR and rule revision before the gate
  contract changes.

## Security-review checklist

- [ ] The tool directory has one registry row, an accepted ADR and an
      opt-in option defaulting to `OFF`.
- [ ] Requested capabilities are the minimal subset needed by enabled sources
      and match the registry row exactly.
- [ ] Production sources are read-only: no banned control/actuation token,
      no host mutation, no workload control; only read-only collection and
      offline snapshots.
- [ ] Packaging installs only the executable `RUNTIME` artifact; no headers,
      directories, files, `FILE_SET HEADERS` or `include/nexigen/` ownership.
- [ ] Security tests exist under `tools/<tool>/tests`, are registered with
      `add_test`, and cover capability assessment, denial/degradation and
      read-only boundaries.
- [ ] Capability-missing diagnostics are typed and tested; ambient/diagnostic
      constants do not hide new privilege requests.
- [ ] `python3 cmake/check_privileged_tools.py --root . --report`,
      `python3 tests/quality/privileged_tools_gate_test.py` and
      `scripts/run-quality-gates.sh` pass.

## Related records

- `docs/adr/0102-privileged-tool-boundary.md`
- `docs/agents/architecture-rules.md` section 12
- `docs/agents/quality-gates.md`
- capability `quality/privileged-tools`
