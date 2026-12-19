# quality/docs-drift Specification

## Purpose

Defines the mechanical active-documentation drift gate: it verifies local
Markdown links, referenced source and documentation paths, and forbidden legacy
tokens against a narrow allowlist so hand-written documentation cannot silently
drift from the tree again.

## Requirements

### Requirement: Active prose documentation is checked for link and path drift

The repository SHALL provide a documentation drift gate that audits active
prose Markdown files (`README.md`, `TODO.md`, `GLOSSARY*.md`, active
`docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md` and
`docs/safety/**/*.md`) for local Markdown link targets and backticked
source/header/script/CMake/doc paths. Every finding SHALL name the file, line
and offending target; the gate SHALL exit non-zero on any non-allowlisted
finding and zero on a clean tree.

#### Scenario: Broken local Markdown link fails

- **WHEN** an active document links to a relative `.md` or source target that does not exist
- **THEN** the gate exits non-zero and reports the document, line and missing target

#### Scenario: Missing backticked source path fails

- **WHEN** an active prose document names a backticked `.hpp`, `.cpp`, `.sh`, `.py`, `.cmake` or `.md` path that does not exist and is not allowlisted
- **THEN** the gate exits non-zero and reports the document, line and path

#### Scenario: Clean active documentation passes

- **WHEN** every active link and referenced path resolves or is allowlisted
- **THEN** the gate exits zero and prints a concise checked-document summary

#### Scenario: Article drift is in scope

- **WHEN** a document under `docs/articles/` contains a broken local link, a missing backticked path or a forbidden legacy identifier
- **THEN** the gate exits non-zero and reports the article path, line and offending finding

#### Scenario: Nested article and safety drift are in scope

- **WHEN** a document under `docs/articles/**` or `docs/safety/**` contains a broken local link, a missing backticked path or a forbidden legacy identifier
- **THEN** the gate exits non-zero and reports the document path, line and offending finding

### Requirement: Normative specifications are checked for link drift

The gate SHALL audit normative specifications (`openspec/specs/**/*.md`) for
local Markdown link targets. Backticked path tokens in normative specifications
SHALL NOT be resolved as missing paths, because specifications legitimately
quote retired or hypothetical paths and include-style header names.

#### Scenario: Normative specification links are checked but path tokens are not

- **WHEN** a normative specification under `openspec/specs/` contains a broken local Markdown link and a backticked retired path token
- **THEN** the gate reports the broken link and does not report the backticked path token as a missing file

### Requirement: Forbidden legacy tokens fail in active prose and specifications

The gate SHALL reject forbidden legacy identifiers from the documentation sync
name mapping in active prose documents and normative specifications.

#### Scenario: Legacy token outside history fails

- **WHEN** an active document contains a forbidden legacy identifier such as `Infrastructure` or `nexigen-run`
- **THEN** the gate exits non-zero and reports the document, line and token

#### Scenario: Normative specification legacy token fails

- **WHEN** a specification under `openspec/specs/` contains a forbidden legacy identifier that is not allowlisted
- **THEN** the gate exits non-zero and reports the specification path, line and token

### Requirement: Legacy token exemptions are narrow allowlist entries

Historical records, synchro `runner` terminology, canonical/legacy
execution-manager manifest keys, runtime-generated artifact names and reviewed
illustrative mentions in a normative specification SHALL be exempt only through
the allowlist data file, never through broad whole-document suppression.

#### Scenario: Historical record is exempt

- **WHEN** a historical file under `docs/adr/` or an archived change contains a forbidden token
- **THEN** the gate does not report it

#### Scenario: Runtime artifact name is exempt

- **WHEN** an active document names a runtime-generated artifact such as `execution_manager.jsonl` or `suite-state.json`
- **THEN** the gate does not report it as a missing source path

### Requirement: The drift allowlist is explicit and fails closed

The allowlist SHALL be stored in one reviewed data file under `cmake/` with
documented categories for historical files, runtime-generated artifacts,
external dependencies and legitimate term exceptions. A missing or malformed
allowlist file SHALL fail the gate with a diagnostic instead of silently
disabling checks.

#### Scenario: Missing allowlist fails closed

- **WHEN** the configured allowlist file is absent
- **THEN** the gate exits non-zero and names the missing allowlist path

#### Scenario: Allowlist entry suppresses only its documented target

- **WHEN** a finding matches a reviewed allowlist entry
- **THEN** only that target is suppressed while unrelated findings still fail

### Requirement: The gate integrates with static quality checks and fixtures

The drift gate SHALL run offline using the Python standard library, SHALL NOT
modify tracked files, and SHALL be invoked by `scripts/run-quality-gates.sh`
and registered with CTest together with a fixture scenario test. The gate
documentation SHALL list it among the static quality gates.

#### Scenario: Shared static runner invokes the gate

- **WHEN** `scripts/run-quality-gates.sh` runs on a clean tree
- **THEN** it executes the documentation drift gate and reaches a green verdict

#### Scenario: Fixture tests cover failure and success paths

- **WHEN** the fixture test suite runs against temporary documentation trees
- **THEN** it verifies broken links, missing paths, forbidden tokens, article and specification scope, allowlist exemptions, historical exclusions and clean-tree success

#### Scenario: Local and CI verdicts agree

- **WHEN** the gate runs locally and in the CI static checks with the same root and allowlist
- **THEN** both report the same findings and exit code
