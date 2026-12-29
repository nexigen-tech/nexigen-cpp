# Spec Delta

## MODIFIED Requirements

### Requirement: Stale active prose summaries and historical artifacts are synchronized

`TODO.md`'s parser summary SHALL match `quality/build-budget.tsv` (`6` direct
carriers, `1.5 %` reach, six current carrier paths), and
`docs/agents/quality-gates.md` SHALL state `42` header-closure rows. Historical
wave/audit prose stays frozen; `docs/project-analysis.md` and
`docs/code-analysis-2026-11-03.md` SHALL carry historical-status banners, and
`initial_spec/` SHALL be removed with active references updated.

#### Scenario: TODO parser summary matches the current build budget

- **WHEN** the `TODO.md` parser block is compared with `quality/build-budget.tsv` and ADR 0122
- **THEN** it states `6` direct carriers, `1.5 %` reach (`7 / 480`), lists the six current carrier paths, points to current ceilings, and no open item claims `17` direct carriers or a `10.9 %` floor; historical wave entries stay unchanged

#### Scenario: Quality-gates prose and duplicated active summaries match authorities

- **WHEN** active numeric prose in `docs/agents/quality-gates.md`, `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md` and `docs/project-overview-rus.md` is compared with `quality/ratchet.tsv`, `quality/scenario-map.tsv`, `quality/traceability-risk.tsv` and the gate manifest
- **THEN** stale `2 898 / 5 736`, `50.52 %`, `239` risk floors, `225` rows/`standard 71`, `42 budgeted`, `1 897 / 4 769`, `39.78 %`, `206/206`, `2 872` residual and `27 check_*.py (30 проверок)` claims are replaced by current authorities or a pointer to the canonical summary region, while ADR references remain intact

#### Scenario: Historical analysis snapshots are visibly marked

- **WHEN** the top of `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` is inspected
- **THEN** each carries an explicit historical-status banner naming its snapshot date and pointing to current authorities, while its dated body and the existing docs-drift historical allowlist entries remain intact

#### Scenario: initial_spec is removed and active references resolve

- **WHEN** `git ls-files initial_spec` and active documentation are inspected
- **THEN** no tracked `initial_spec/` path remains, active references in `docs/em-deferred.md` and `docs/platform-ideas/suite-platform-orchestration/` describe the removed historical input archive without broken paths, archived changes/ADRs stay frozen, and `check_docs_links.py` passes
