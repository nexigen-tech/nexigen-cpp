# Tasks

Run builds, tests and coverage tiers sequentially with `-j 64`; never run heavy
jobs in parallel (AGENTS.md).

## 1. Close coverage debt

- [x] 1.1 Add deterministic behavior tests for application/supervision,
  exec edge helpers, PHM snapshot and supervised entity, SM publication/
  reporter/LSM/recovery, observe/metrics-bridge/host-facts/probe/recorder and
  contract edge paths; keep all tests within the 1500-line test-size budget.
- [x] 1.2 Fix `read_bounded_string` absent-field preservation and remove
  unreachable `get_ptr` null checks in contract status JSON; refactor the
  unreachable `SM/Status` derivation/listener branches out of
  `include/nexigen/phm/supervised_entity.hpp` into
  `src/phm/supervised_entity.cpp`; verify the header reaches 100.0 %.

## 2. Canonical coverage and ratchet

- [x] 2.1 Run `scripts/validate.sh --tier coverage --j 64` and confirm green:
  non-COM 31660/32756 = 96.6 % lines (branch 18687/21673 = 86.2 %), with all
  module/branch floors satisfied.
- [x] 2.2 Run `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier
  coverage-com --j 64` and confirm green: COM viewer-enabled 67750/71016 =
  95.3 % lines (branch 39112/47020 = 83.1 %), `supervised_entity.hpp` 100.0 %.
- [x] 2.3 Raise only measured ratchet rows upward to truncated canonical
  tenths with ADR 0108; run `python3 cmake/check_ratchet.py --root .` and
  `--self-test`.

## 3. ADR, docs and archive closeout

- [x] 3.1 Add ADR 0108 + ADR index row; update ADR 0107/CHANGELOG coverage
  wording, `quality/traceability.tsv` coverage note, README/project-overview/
  quality-gates coverage notes and generated facts; regenerate the Russian
  overview `.doc` if tooling is available.
- [x] 3.2 Refresh generated facts, archive the change with `skip_specs: true`,
  update `expected-facts.tsv` and append post-archive fact amendments; run
  OpenSpec static gates, architecture-doc facts check and quality gates.

## 4. Final verification

- [x] 4.1 Re-run both canonical coverage tiers sequentially, targeted suites,
  `scripts/run-quality-gates.sh`, `openspec validate --specs --strict` and
  `openspec validate --archived --strict`; report residual baseline issues
  explicitly if any.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
