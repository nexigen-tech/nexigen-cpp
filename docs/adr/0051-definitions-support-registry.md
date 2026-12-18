# ADR 0051 — Single definitions-support registry

- **Status:** Accepted
- **Date:** 2026-12-18
- **Scope:** `cmake/definitions-support.tsv`,
  `cmake/check_definitions_support.py`, `cmake/DefinitionsSupport.cmake`,
  `CMakeLists.txt`, `cmake/check_layering.py`,
  `cmake/check_detail_privacy.py` (docstring),
  `tests/quality/{definitions_support_test.py,layering_gate_test.py,
  install_surface_test.py}`, `tests/packaging/{smoke_test.sh,
  public_headers/CMakeLists.txt}`, `tests/CMakeLists.txt`,
  `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`,
  `quality/traceability.tsv`, `docs/agents/{architecture-rules.md,
  quality-gates.md}`, `docs/architecture.md`, `docs/project-brief.md`,
  `openspec/specs/{packaging,quality/definition-of-done}/spec.md`,
  `CHANGELOG.md`
- **Change:** `openspec/changes/definitions-support-registry`
- **Specs:** `packaging`, `quality/definition-of-done`
- **Gates:** `nexigen_definitions_support_gate`,
  `nexigen_definitions_support_gate_selftest`, `nexigen_layering_gate`,
  `nexigen_layering_gate_selftest`, `nexigen_install_surface_test`,
  `nexigen_configure_equivalence`, `nexigen_build_budget_gate`,
  `tests/packaging/smoke_test.sh`, `scripts/run-quality-gates.sh`
- **Follows:** ADR 0022, ADR 0046, ADR 0047, ADR 0049, ADR 0050

## Context

After ADR 0050 the definitions-support set had nine headers (three installed in
both COM modes, six only with COM), but the same list was duplicated in four
places:

- `cmake/check_layering.py` held a `DEFINITIONS_SUPPORT` frozenset for the
  cross-module `detail/` include exception;
- `tests/quality/install_surface_test.py` repeated the nine paths for the
  installed-header expectation;
- `tests/packaging/smoke_test.sh` repeated them in a `find ! -path` chain and
  separate COM/both loops, still referring to earlier wave counts in comments;
- root `CMakeLists.txt` held the install calls and grew to 399 lines against
  the `check_build_budget.py` root ceiling of 400 — one line of headroom.

The ninth header (`metrics/detail/meter_impl.hpp`, ADR 0050) required editing
every copy, and stale "two"/"eight headers" comments remained in
`cmake/check_detail_privacy.py` and `tests/packaging/public_headers/CMakeLists.txt`.
A missing or malformed allowlist also risked silently disabling the exception.

## Decision

### D1. A strict five-column TSV is the single declaration

`cmake/definitions-support.tsv` starts with the exact header
`# header<TAB>com_mode<TAB>owner<TAB>adr<TAB>reason` and lists one row per
installed definitions-support header (nine rows at introduction: three `both`,
six `com_only`). Header paths are relative to `include/` (`nexigen/...`);
blank lines and full-line `#` comments are ignored; inline comments, wrong
field counts, duplicate headers, unknown modes, paths outside
`nexigen/<owner>/detail/...hpp`, missing files, owner mismatches, malformed or
unresolved four-digit ADR tokens and empty reasons are rejected.

`cmake/check_definitions_support.py` (stdlib only) owns validation and mode
selection: `load_manifest(root, path=None)` returns `(rows, errors)`,
`allowed_for_com(rows, com_enabled)` selects `both` always and `com_only` only
with COM, and the CLI exposes `[--root DIR] [--manifest PATH] [--self-test]`.
Missing/unreadable manifests exit 2, validation errors exit 1, and success
prints `definitions-support: ok (N headers: B both, C com_only)`.

### D2. CMake installs from the registry; root CMake keeps headroom

`cmake/DefinitionsSupport.cmake` reads the manifest at configure time with
`file(STRINGS ...)`, validates the same row contract and fails configure with
`message(FATAL_ERROR "definitions-support: ...")` on malformed data. It exposes
`nexigen_definitions_support_headers(<out_var> [COM|NOCOM])` and
`nexigen_install_definitions_support()`, which installs exactly the rows
allowed for `NEXIGEN_ENABLE_COM` under
`${CMAKE_INSTALL_INCLUDEDIR}/<header directory>`, registers the TSV in
`CMAKE_CONFIGURE_DEPENDS`, and guards duplicate inclusion/calls. Root
`CMakeLists.txt` includes the helper and calls it once, dropping from 399 to
394 lines with the 400-line ceiling unchanged. `src/app/CMakeLists.txt` and
`src/metrics/CMakeLists.txt` keep explicit private-source ownership lists; target
properties and configure-baseline fixtures do not change.

### D3. Every consumer reads the registry and fails closed

- `cmake/check_layering.py` imports the shared parser, loads
  `root/cmake/definitions-support.tsv` per run (optional `--definitions-support`
  path) and passes the allowed set into `scan`. Manifest errors fail the gate;
  layering allows both `both` and `com_only` rows because mode selection is an
  install/package concern.
- `tests/quality/install_surface_test.py` loads the shared parser from
  `source_dir/cmake/`, reports manifest errors before install checks, and
  expects the public ownership set plus `allowed_for_com(rows, True)`.
- `tests/packaging/smoke_test.sh` parses the TSV in Bash/awk without Python,
  validates five fields and `both`/`com_only`, requires `both` rows in both
  modes, requires `com_only` rows only when `COM_BUILD=ON`, and rejects any
  installed `detail/` file not allowed for the mode.
- `cmake/check_detail_privacy.py` and `tests/packaging/public_headers/CMakeLists.txt`
  point comments to the registry/current nine headers; detail privacy keeps its
  ownership and same-module logic without loading the manifest.

### D4. Tests, wiring and documentation

`tests/quality/definitions_support_test.py` covers the committed nine-row
manifest, mode selection, synthetic-row extension, every rejection class,
CLI exit codes and consumer consistency; the parser's `--self-test` covers the
same contract without a build tree. CTest registers
`nexigen_definitions_support_gate` and `nexigen_definitions_support_gate_selftest`
with the Python-absent `SKIP_RETURN_CODE 77` fallback; the gate also joins
`scripts/run-quality-gates.sh` and the CI static checks, and traceability binds
it to `quality/definition-of-done` and `packaging`. Layering scenario tests
create a fixture manifest and cover documented allow, non-listed denial, missing,
malformed and duplicate manifests, and both COM modes. Rules 3.6/7.2, the
quality-gates table/notes, architecture/brief wording and the changelog point
to the registry; the `packaging` and `quality/definition-of-done` specs define
the registry as authority and the fail-fast/COM-mode contract.

## Rejected alternatives

- **Per-gate copies of the list:** the status quo; each new support header or
  mode change would require synchronized edits in Python, CMake, Bash, docs and
  specs, and drift is silent until a gate fails.
- **CMake-only list without Python/packaging validation:** keeps CMake as a
  second authority and leaves layering/install-surface/smoke unable to validate
  mode selection, duplicates or ADR ownership without duplicating parsing.
- **Generated code or headers from the manifest:** adds a build step and stale
  generated inputs without any runtime benefit; this governance change keeps
  explicit source ownership and only centralizes validation, selection and
  installation.
- **A Python dependency in packaging smoke:** packaging contexts may not have
  Python; the smoke parser uses POSIX Bash/awk over the same TSV.

## Consequences

- Adding or changing a definitions-support header edits
  `cmake/definitions-support.tsv` plus the header/ownership source list and ADR;
  CMake install, layering allowlist, install-surface and packaging smoke follow
  automatically.
- Missing, malformed or duplicate registry data fails configure and the gates
  closed, naming the offending row or field instead of running with an empty
  allowlist.
- Installed paths, destinations and COM modes for the nine current headers are
  byte-for-byte unchanged; no `include/`, `src/`, compiled test or target
  property changes, so no product test-matrix rebuild is required.
- Root `CMakeLists.txt` gains five lines of headroom (394/400) without raising
  the budget.

## Verification

- `python3 cmake/check_definitions_support.py --root .` reports
  `definitions-support: ok (9 headers: 3 both, 6 com_only)`; `--self-test` and
  `tests/quality/definitions_support_test.py` pass; a synthetic malformed
  manifest fails both the Python gate and CMake configure with
  `definitions-support:` errors.
- `cmake/check_layering.py --root .` passes with the registry and zero baseline
  rows; layering scenario tests cover allow/deny/malformed/missing/duplicate and
  both COM modes. `install_surface_test.py` and packaging smoke pass in COM and
  COM-free installations for the same nine/three paths; configure-equivalence
  fixtures stay unchanged; `check_build_budget.py` reports 394/400 root lines.
- `scripts/run-quality-gates.sh`, architecture-docs/traceability/vocabulary/
  ratchet gates and strict OpenSpec validation pass; after archive the generated
  facts show only the expected requirements/scenarios/ADRs/archived-change
  deltas.
