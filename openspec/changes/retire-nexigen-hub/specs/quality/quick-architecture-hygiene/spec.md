# Spec Delta

## MODIFIED Requirements

### Requirement: ADR and TODO factual text reflects the current tree

ADR 0128 SHALL accurately describe production header/src/tool changes instead
of claiming none, ADR 0127/CHANGELOG SHALL state the actual 368
ownership-test lines, and `TODO.md` SHALL replace stale 2026-12-25
baseline-failure claims with a historical/current status note while retiring
the obsolete hub dashboard item and keeping later sections intact.

#### Scenario: ADR 0128 summary no longer contradicts the closure audit

- **WHEN** `docs/adr/0128-critical-traceability-closure.md` is inspected
- **THEN** the summary states no new public API signatures/header files/schemas/platform contracts/build-budget rows were added while accurately referencing the listed production header/src/tool fixes and test-only chrono fault-injection path, retains all original closure-audit evidence and carries a dated correction note

#### Scenario: Ownership test line references match the file

- **WHEN** `docs/adr/0127-tooling-closeout-efficiency.md`, `CHANGELOG.md` and `wc -l tests/quality/json_schema_compiled_data_ownership_test.py` are compared
- **THEN** the documented line count is `368` (never `372`), with a dated correction note in ADR 0127 if the accepted historical body is preserved, and ADR 0129 records this hygiene change

#### Scenario: TODO top block no longer claims current baseline failures

- **WHEN** the top of `TODO.md` is inspected
- **THEN** the 2026-12-25 coverage/TSan/flake notes are marked historical/superseded with a pointer to the current all-PASS sequential matrix/coverage validation, no active TODO sentence claims those failures currently exist or that hub remains planned, the retired `nexigen-hub` dashboard item is absent, and all later TODO sections remain intact

#### Scenario: Documentation gates accept the corrections

- **WHEN** `check_docs_links.py`, `check_architecture_docs.py`, spec consistency and ADR index gates run
- **THEN** docs links (including the new ADR 0129 index entry), spec hygiene, ADR completeness and facts regions pass with no historical archive or old facts rewritten
