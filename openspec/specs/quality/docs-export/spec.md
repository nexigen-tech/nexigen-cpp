# quality/docs-export Specification

## Purpose
Defines the manual Russian Word export pipeline: the reproducible helper that
converts paired Russian Markdown articles to Word 97 `.doc` binaries, its
self-test registered in the quality CTest set, and the release-checklist policy
that the binaries are refreshed manually rather than by fast gates.

## Requirements

### Requirement: Word export helper is reproducible and self-tested

`scripts/regenerate-rus-docs.py` SHALL convert paired `docs/*-rus.md` sources to
Word 97 `.doc` outputs offline via stdlib Markdown-to-HTML, LibreOffice
`doc:MS Word 97` with a fresh profile, OLE2 validation and atomic replacement
only after all selected conversions succeed. It SHALL expose `--self-test`,
registered as CTest `nexigen_regenerate_rus_docs_selftest` in the `quality`
set, which checks rendering, pair discovery, command construction and OLE2
validation without LibreOffice.

#### Scenario: Self-test runs without LibreOffice

- **WHEN** `python3 scripts/regenerate-rus-docs.py --self-test` runs without `soffice` in `PATH`
- **THEN** converter, pair discovery, command construction and OLE2 validation checks pass and the command exits 0 without writing `docs/*.doc`

#### Scenario: Self-test is a registered quality test

- **WHEN** `tests/CMakeLists.txt` registers quality tests
- **THEN** `nexigen_regenerate_rus_docs_selftest` runs `scripts/regenerate-rus-docs.py --self-test` with the `quality` label and the Python-absent skip fallback

### Requirement: Word binaries are manual release-checklist artifacts

Fast quality gates and CI SHALL NOT regenerate `docs/*-rus.doc` or invoke
LibreOffice. Documentation SHALL state that `.doc` binaries are refreshed
manually as a release-checklist step after changing `docs/*-rus.md`, using
`scripts/regenerate-rus-docs.py`, and that missing LibreOffice fails before
modifying any target.

#### Scenario: Missing LibreOffice modifies no target

- **WHEN** full regeneration runs while `soffice` is unavailable
- **THEN** the helper exits non-zero with a diagnostic naming LibreOffice and no `docs/*.doc` target is modified

#### Scenario: Release documentation identifies the manual step

- **WHEN** `docs/agents/quality-gates.md` and the component-docs skill are inspected
- **THEN** they state that `.doc` binaries are refreshed manually as a release-checklist step with `scripts/regenerate-rus-docs.py`, not by gates or CI
