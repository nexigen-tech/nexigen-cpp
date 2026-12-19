# Design

## Context

The repository tracks fifteen `docs/*-rus.doc` files paired one-to-one with `docs/*-rus.md`. The `.doc` files are Word 97-2003 Compound Document binaries made by the manual procedure in `.opencode/skills/component-docs/SKILL.md`: Markdown converted to HTML, then LibreOffice headless with the explicit `doc:MS Word 97` filter and a fresh `UserInstallation` profile, writing to a temporary directory before moving into `docs/`. The documentation sync updated Russian Markdown without touching binary exports, and no committed script performs the conversion.

## Goals / Non-Goals

**Goals:**

- Add a committed, reproducible export helper (`scripts/regenerate-rus-docs.py`) using Python stdlib and the installed `soffice` binary.
- Regenerate all fifteen paired `.doc` files atomically from the current `*-rus.md` sources.
- Validate every output as Word 97-2003 `Composite Document File V2` and leave Markdown sources unchanged.
- Point the `component-docs` skill at the committed helper.

**Non-Goals:**

- Editing Russian Markdown content or retiring tracked `.doc` files.
- Running LibreOffice in CI or adding a binary freshness gate.
- Converting non-Russian articles or non-Word formats.

## Decisions

1. **Committed helper script.** `scripts/regenerate-rus-docs.py` discovers paired `docs/*-rus.md`/`docs/*-rus.doc` files (or accepts explicit base names), renders Markdown to HTML with a small deterministic stdlib converter (headings, fenced code blocks, inline bold/italic/code with escaping, pipe tables, paragraphs), and invokes `soffice --headless -env:UserInstallation=file://<fresh-temp-profile> --convert-to "doc:MS Word 97" --outdir <temp-dir> <html>`. It checks the OLE2 magic (`D0 CF 11 E0 A1 B1 1A E1`) and/or `file` signature before atomically replacing the target.
2. **Temporary output and atomic move.** Use a fresh temporary profile/output directory per invocation and copy into a uniquely named temp file created with `tempfile.mkstemp` in `docs/` before `os.replace`, avoiding the documented LibreOffice overwrite/profile corruption gotcha. The script never writes Markdown and never writes through a directory where `soffice` must replace an existing `.doc`.
3. **Deterministic CLI.** Support default all-pairs mode, explicit names (`time-base-rus`), and `--self-test` for the Markdown/HTML helper and fixture validation. Missing `soffice` fails with a clear message before touching targets.
4. **Verification is binary-aware.** `file docs/*-rus.doc` must report `Composite Document File V2 Document` for all fifteen outputs; `git diff --name-only` must show only the `.doc` copies, the new helper, the updated skill file, and the generated `graphify-out/` refresh required by repository policy; Russian Markdown checksums remain unchanged.
5. **Skill update.** Replace the manual command recipe in `.opencode/skills/component-docs/SKILL.md` with the helper invocation while retaining the LibreOffice gotcha notes and the `file` verification check.

Memory/concurrency: no runtime, concurrent, atomic C++ or memory-layout behavior is involved; the helper is an offline cold tool with zero impact on compiled artifacts, latency or hot paths. (The Python temp-directory handling is single-process only.)

## Risks / Trade-offs

- **LibreOffice rendering differences** → pin the explicit `doc:MS Word 97` filter, use a fresh profile, and keep the conversion HTML minimal and tested for tables/code/inline markup.
- **Binary diff churn** → only the fifteen paired `.doc` files change, and the Markdown sources are verified untouched.
- **Missing `soffice` on some machines** → fail with a clear prerequisite diagnostic; CI remains free of LibreOffice.
- **Markdown constructs not covered by the minimal converter** → cover the source corpus constructs in `--self-test` and spot-check rendered tables/code blocks.
