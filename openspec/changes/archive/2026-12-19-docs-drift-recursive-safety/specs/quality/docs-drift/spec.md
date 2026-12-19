# Spec Delta

## MODIFIED Requirements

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
