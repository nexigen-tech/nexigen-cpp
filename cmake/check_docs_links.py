#!/usr/bin/env python3
"""Reject link, path and legacy-token drift in active documentation.

Active prose documents are `README.md`, `TODO.md`, `GLOSSARY*.md`, top-level
`docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md` and
`docs/safety/**/*.md`. Normative specifications are `openspec/specs/**/*.md`.
Historical files are excluded
through the allowlist; closed `[x]` checklist entries in `TODO.md` are skipped,
and historical records under `docs/adr/` and `openspec/changes/archive/` are
outside the active scope.

Checks:

* local Markdown links outside fenced code blocks in active prose and
  normative specifications, resolved relative to the containing document
  (external schemes, fragment-only links, globs and placeholders are skipped);
* backticked source/documentation path tokens with a documented extension and
  a `/` in active prose documents only, resolved against the repository root,
  `include/`, `include/nexigen/` and the document directory (placeholders,
  globs, URLs and external dependencies are skipped through the allowlist where
  applicable). Normative specifications are intentionally exempt from path
  resolution because they legitimately quote retired or hypothetical paths and
  include-style header names;
* forbidden legacy identifiers left over from the documentation sync name
  mapping in active prose and normative specifications, outside historical
  records and narrow allowlisted contexts.

The allowlist is one reviewed TSV file (`# kind<TAB>pattern<TAB>reason`) with
kinds: `historical` (document path glob excluded from the active scope),
`runtime` (runtime-generated path target), `external` (externally installed
dependency path target), `example` (reviewed illustrative/historical path in
active prose) and `term` (regular-expression line-context for legitimate legacy
terms such as synchro runner terminology, manifest keys or an illustrative
specification scenario). A missing or malformed allowlist fails closed.
Findings are deterministic and printed as `path:line: kind: detail`.

The gate is read-only and uses only the Python standard library.

Usage:
  check_docs_links.py [--root DIR] [--allowlist PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import contextlib
import fnmatch
import io
import posixpath
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_ALLOWLIST = "cmake/docs-drift-allowlist.txt"
ALLOWLIST_HEADER = ["kind", "pattern", "reason"]
ALLOWLIST_KINDS = ("historical", "runtime", "external", "example", "term")
ACTIVE_DOCS = ("README.md", "TODO.md")

FENCE = re.compile(r"^\s*(`{3,}|~{3,})")
LINK = re.compile(r"!?\[[^\]]*\]\(([^)\n]+)\)")
TODO_CLOSED = re.compile(r"^\s*-\s*\[[xX]\]")
TODO_OPEN = re.compile(r"^\s*-\s*\[[ \t]\]")
URL_SCHEME = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")
LINE_SUFFIX = re.compile(r":\d+(?:[-:]\d+)?$")
PATH_EXTENSIONS = (
    ".hpp", ".cpp", ".h", ".sh", ".py", ".cmake",
    ".md", ".tsv", ".txt", ".yml", ".yaml",
)
PLACEHOLDER_CHARS = frozenset("*?{}<>[]$%#")

LEGACY_TOKEN_SPECS = (
    r"nexigen-run",
    r"nexigen::runner",
    r"nexigen_runner",
    r"include/nexigen/runner",
    r"runner\.jsonl",
    r"\.nexigen-run",
    r"runner-suite\.md",
    r"apply_runner_thread_spec",
    r"\bInfrastructure\b",
    r"\bApp_settings[A-Za-z0-9_]*\b",
    r"\bAppSettings\b",
    r"`App`",
    r"\bApp<[A-Za-z]",
    r"\bapp::App\b",
    r"\bApp::",
    r"\bLogging_settings\b",
    r"\bSettings_paths\b",
    r"\bSettings_diagnostic\b",
    r"\bRun_identity\b",
    r"\bTelemetry_paths\b",
    r"\bRun_root\b",
    r"\bStream_manager\b",
    r"\bStream_limits\b",
    r"\bShard_capacity\b",
    r"\bMessage_capacity\b",
    r"\bMax_threads\b",
    r"\bmake_infrastructure\b",
    r"\bMetricProvider_config\b",
    r"\bTracerProvider_config\b",
    r"\bChronoProvider_config\b",
    r"\bCounter_storage\b",
    r"\bGauge_storage\b",
    r"\bFileLogger_config\b",
    r"\bConsoleLogger_config\b",
    r"\bStamp_source\b",
    r"\bCivil_time\b",
    r"\bDropped_stats\b",
    r"\bRotation_schedule\b",
    r"logging_settings\.hpp",
    r"logging/log_level\.hpp",
    r"time_format\.hpp",
    r"app/infrastructure\.hpp",
    r"app/app\.hpp",
    r"phm/recovery_action\.hpp",
    r"metrics/detail/(?:welford|thread_slot|sharded_scalar)\.hpp",
    r"chrono/detail/(?:domain_map|time_base_seqlock)\.hpp",
    r"src/exec/(?:execution_manager|suite_supervisor|suite_manifest)\.cpp",
)
LEGACY_TOKEN = re.compile(
    "|".join(f"(?:{spec})" for spec in sorted(LEGACY_TOKEN_SPECS, key=len, reverse=True))
)


class Allowlist:
    """Parsed allowlist patterns grouped by kind."""

    __slots__ = ("historical", "runtime", "external", "example", "term")

    def __init__(self) -> None:
        self.historical: list[str] = []
        self.runtime: list[str] = []
        self.external: list[str] = []
        self.example: list[str] = []
        self.term: list[re.Pattern[str]] = []


def parse_allowlist(text: str) -> tuple[Allowlist, list[str]]:
    """Parse the TSV allowlist; return (entries, row-level errors)."""
    allow = Allowlist()
    errors: list[str] = []
    header_seen = False
    saw_comment = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not saw_comment:
                saw_comment = True
                cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
                header_seen = cells == ALLOWLIST_HEADER
                if not header_seen:
                    errors.append(
                        "allowlist: missing the '# kind<TAB>pattern<TAB>reason' header")
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(
                f"allowlist:{number}: expected 3 tab-separated fields, got {len(cells)}")
            continue
        kind, pattern, reason = (cell.strip() for cell in cells)
        if not kind or not pattern or not reason:
            errors.append(
                f"allowlist:{number}: kind, pattern and reason are required")
            continue
        if kind not in ALLOWLIST_KINDS:
            errors.append(
                f"allowlist:{number}: unknown kind '{kind}' "
                f"(expected {', '.join(ALLOWLIST_KINDS)})")
            continue
        if kind == "term":
            try:
                allow.term.append(re.compile(pattern))
            except re.error as error:
                errors.append(
                    f"allowlist:{number}: invalid term regex '{pattern}': {error}")
                continue
        else:
            getattr(allow, kind).append(pattern)
    if not saw_comment:
        errors.append(
            "allowlist: missing the '# kind<TAB>pattern<TAB>reason' header")
    return allow, errors


def iter_markdown_lines(text: str):
    """Yield (line_number, line, in_fenced_code) for Markdown text."""
    fence: str | None = None
    for number, line in enumerate(text.splitlines(), start=1):
        match = FENCE.match(line)
        if match:
            token = match.group(1)
            if fence is None:
                fence = token
                yield number, line, True
                continue
            if token[0] == fence[0] and len(token) >= len(fence):
                fence = None
                yield number, line, True
                continue
        yield number, line, fence is not None


def skipped_todo_lines(text: str) -> set[int]:
    """Line numbers belonging to closed `- [x]` checklist entries in TODO.md."""
    skipped: set[int] = set()
    in_closed = False
    for number, line in enumerate(text.splitlines(), start=1):
        if TODO_CLOSED.match(line):
            in_closed = True
            skipped.add(number)
            continue
        if TODO_OPEN.match(line):
            in_closed = False
            continue
        if in_closed:
            if line.strip() == "" or line[:1].isspace():
                skipped.add(number)
            else:
                in_closed = False
    return skipped


def inline_code_spans(line: str):
    """Yield the contents of inline Markdown code spans on one line."""
    index = 0
    length = len(line)
    while index < length:
        if line[index] != "`":
            index += 1
            continue
        start = index
        while index < length and line[index] == "`":
            index += 1
        ticks = index - start
        cursor = index
        closed = False
        while cursor < length:
            if line[cursor] != "`":
                cursor += 1
                continue
            run_start = cursor
            while cursor < length and line[cursor] == "`":
                cursor += 1
            if cursor - run_start == ticks:
                yield line[index:run_start]
                index = cursor
                closed = True
                break
        if not closed:
            return


def local_link_target(raw: str) -> str | None:
    """Return the checked path of a Markdown link target, or None to skip it."""
    target = raw.strip()
    if not target:
        return None
    if "<" in target or ">" in target:
        if target.startswith("<") and target.endswith(">"):
            target = target[1:-1].strip()
        else:
            return None
    else:
        parts = target.split()
        target = parts[0] if parts else ""
    if not target or target.startswith("#") or target.startswith("/"):
        return None
    if URL_SCHEME.match(target):
        return None
    path = target.split("#", 1)[0].split("?", 1)[0]
    if not path or any(char in path for char in "*?{}[]<>"):
        return None
    return path


def clean_path_token(raw: str) -> str:
    """Normalize punctuation around one backticked token."""
    token = raw.strip().strip("\"'")
    token = token.strip("(),;!?")
    token = token.rstrip(".,;:!?")
    token = LINE_SUFFIX.sub("", token)
    if token.startswith("<") and token.endswith(">") \
            and token.count("<") == 1 and token.count(">") == 1:
        token = token[1:-1]
    token = token.rstrip(".,;:!?")
    return token


def path_tokens(span: str) -> list[str]:
    """Return candidate path tokens from one inline code span."""
    tokens: list[str] = []
    for raw in span.split():
        token = clean_path_token(raw)
        if "/" not in token or not token.endswith(PATH_EXTENSIONS):
            continue
        if URL_SCHEME.match(token) or token.startswith(("-", "/")):
            continue
        if any(char in token for char in PLACEHOLDER_CHARS):
            continue
        if ":" in token or "\\" in token or "..." in token:
            continue
        tokens.append(token)
    return tokens


def active_documents(root: Path, historical: list[str]) -> list[Path]:
    """Discover active Markdown documents, minus historical allowlist rows."""
    candidates: list[Path] = [
        root / name for name in ACTIVE_DOCS if (root / name).is_file()
    ]
    candidates.extend(sorted(root.glob("GLOSSARY*.md")))
    docs = root / "docs"
    if docs.is_dir():
        candidates.extend(sorted(docs.glob("*.md")))
        agents = docs / "agents"
        if agents.is_dir():
            candidates.extend(sorted(agents.glob("*.md")))
        articles = docs / "articles"
        if articles.is_dir():
            candidates.extend(sorted(articles.rglob("*.md")))
        safety = docs / "safety"
        if safety.is_dir():
            candidates.extend(sorted(safety.rglob("*.md")))
    specs = root / "openspec" / "specs"
    if specs.is_dir():
        candidates.extend(sorted(specs.rglob("*.md")))
    unique = {path for path in candidates if path.is_file()}
    selected: list[Path] = []
    for path in sorted(unique, key=lambda item: item.relative_to(root).as_posix()):
        relative = path.relative_to(root).as_posix()
        if any(fnmatch.fnmatchcase(relative, pattern) for pattern in historical):
            continue
        selected.append(path)
    return selected


def resolves(root: Path, document: Path, normalized: str) -> bool:
    """Whether a path token resolves against any documented base."""
    for base in (root, root / "include", root / "include" / "nexigen", document.parent):
        if (base / normalized).exists():
            return True
    return False


def matches_pattern(patterns: list[str], token: str, normalized: str) -> bool:
    return any(
        fnmatch.fnmatchcase(token, pattern)
        or fnmatch.fnmatchcase(normalized, pattern)
        for pattern in patterns
    )


def scan(root: Path, allow: Allowlist) -> tuple[list[tuple[str, int, str, str]], int]:
    """Scan active documentation, returning sorted findings and doc count."""
    documents = active_documents(root, allow.historical)
    findings: set[tuple[str, int, str, str]] = set()
    for document in documents:
        relative = document.relative_to(root).as_posix()
        text = document.read_text(encoding="utf-8", errors="ignore")
        skipped = skipped_todo_lines(text) if relative == "TODO.md" else set()
        for number, line, in_fence in iter_markdown_lines(text):
            if number in skipped:
                continue
            for match in LEGACY_TOKEN.finditer(line):
                token = match.group(0)
                if any(pattern.search(line) for pattern in allow.term):
                    continue
                findings.add((relative, number, "token", token))
            if in_fence:
                continue
            for match in LINK.finditer(line):
                target = local_link_target(match.group(1))
                if target is None:
                    continue
                if not (document.parent / target).exists():
                    findings.add((relative, number, "link", target))
            if relative.startswith("openspec/specs/"):
                continue
            for span in inline_code_spans(line):
                for token in path_tokens(span):
                    normalized = posixpath.normpath(token)
                    if matches_pattern(allow.runtime, token, normalized):
                        continue
                    if matches_pattern(allow.external, token, normalized):
                        continue
                    if matches_pattern(allow.example, token, normalized):
                        continue
                    if resolves(root, document, normalized):
                        continue
                    findings.add((relative, number, "path", token))
    return sorted(findings), len(documents)


def run(root: Path, allowlist_path: Path) -> int:
    if not allowlist_path.is_file():
        print(f"docs-links: allowlist not found: {allowlist_path}", file=sys.stderr)
        return 2
    try:
        text = allowlist_path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"docs-links: cannot read allowlist {allowlist_path}: {error}",
              file=sys.stderr)
        return 2
    allow, errors = parse_allowlist(text)
    if errors:
        for error in errors:
            print(f"docs-links: {allowlist_path}: {error}", file=sys.stderr)
        return 2
    try:
        findings, document_count = scan(root.resolve(), allow)
    except OSError as error:
        print(f"docs-links: cannot read document: {error}", file=sys.stderr)
        return 2
    if findings:
        for path, line, kind, detail in findings:
            print(f"{path}:{line}: {kind}: {detail}")
        print(f"docs-links: {len(findings)} finding(s)")
        return 1
    print(f"docs-links: ok ({document_count} active document(s) checked)")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "docs").mkdir()
        (root / "src").mkdir()
        allowlist = root / "cmake" / "docs-drift-allowlist.txt"
        allowlist.parent.mkdir()
        allowlist.write_text(
            "# kind\tpattern\treason\n"
            "historical\tdocs/historical.md\tfrozen record\n"
            "runtime\tquality/latency.tsv\truntime artifact\n"
            "external\tnlohmann/json.hpp\tvendored parser\n"
            "example\tui/theme.cpp\trecipe-relative example\n"
            "term\t\\brunner_control_thread\\b\tmanifest key context\n"
            "term\tforbidden legacy identifier such as.*(?:Infrastructure|nexigen-run)"
            "\tquality/docs-drift spec scenario names forbidden tokens as examples\n",
            encoding="utf-8")
        (root / "README.md").write_text(
            "# Readme\n\n"
            "See [doc](docs/clean.md) and `src/clean.cpp`; glob `docs/*.md`,\n"
            "placeholder `docs/<name>.md`, URL `https://example.test/x.md`, anchor [here](#readme).\n"
            "External `nlohmann/json.hpp` and runtime `quality/latency.tsv` and example `ui/theme.cpp`.\n"
            "The synchro `SyncRunner` owns `runner_control_thread` canonical keys.\n",
            encoding="utf-8")
        (root / "docs" / "clean.md").write_text("# Clean\n", encoding="utf-8")
        (root / "docs" / "historical.md").write_text("Infrastructure legacy\n", encoding="utf-8")
        (root / "docs" / "articles").mkdir()
        (root / "docs" / "articles" / "clean.md").write_text(
            "# Article\n\n[Clean](../clean.md) and `src/clean.cpp`.\n", encoding="utf-8")
        (root / "docs" / "articles" / "hw").mkdir()
        (root / "docs" / "articles" / "hw" / "deep.md").write_text(
            "# Deep article\n\n[Clean](../../clean.md) and `src/clean.cpp`.\n",
            encoding="utf-8")
        (root / "docs" / "safety").mkdir()
        (root / "docs" / "safety" / "traceability.md").write_text(
            "# Safety traceability\n\n[Clean](../clean.md) and `src/clean.cpp`.\n",
            encoding="utf-8")
        (root / "openspec" / "specs" / "demo").mkdir(parents=True)
        (root / "openspec" / "specs" / "demo" / "spec.md").write_text(
            "# Spec\n\n[Clean](../../../docs/clean.md).\n"
            "Retired `src/old_removed.cpp` is quoted, not resolved.\n"
            "An active document contains a forbidden legacy identifier such as "
            "`Infrastructure` or `nexigen-run` as examples.\n",
            encoding="utf-8")
        (root / "TODO.md").write_text(
            "# TODO\n\n- [x] old Infrastructure item\n  continuation old `nexigen-run`\n"
            "- [ ] open item\n",
            encoding="utf-8")
        (root / "src" / "clean.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
        snapshot = {
            path.relative_to(root).as_posix(): path.read_bytes()
            for path in root.rglob("*") if path.is_file()
        }

        def call() -> tuple[int, str, str]:
            output = io.StringIO()
            error = io.StringIO()
            with contextlib.redirect_stdout(output), contextlib.redirect_stderr(error):
                code = run(root, allowlist)
            return code, output.getvalue(), error.getvalue()

        # Clean tree passes, including historical/closed-TODO/runtime/external/
        # example/term exemptions and URL/glob/placeholder/anchor skips.
        code, output, error = call()
        if code != 0:
            print(f"self-test FAILED: clean fixture was rejected: {output}{error}")
            return 1
        if "active document(s) checked" not in output:
            print("self-test FAILED: clean run did not print the document summary")
            return 1

        def expect_failure(document: str, text: str, needle: str) -> bool:
            path = root / document
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
            code, output, error = call()
            if code != 1:
                print(f"self-test FAILED: expected failure for {needle}, got {code}: "
                      f"{output}{error}")
                return False
            if needle not in output:
                print(f"self-test FAILED: missing diagnostic {needle!r} in {output!r}")
                return False
            return True

        cases = [
            ("docs/clean.md", "[broken](missing.md)\n", "docs/clean.md:1: link: missing.md"),
            ("docs/clean.md", "`src/missing.hpp`\n", "docs/clean.md:1: path: src/missing.hpp"),
            ("docs/clean.md", "Infrastructure\n", "docs/clean.md:1: token: Infrastructure"),
            ("docs/articles/clean.md", "[broken](missing.md)\n",
             "docs/articles/clean.md:1: link: missing.md"),
            ("docs/articles/clean.md", "`src/missing.hpp`\n",
             "docs/articles/clean.md:1: path: src/missing.hpp"),
            ("docs/articles/clean.md", "Infrastructure\n",
             "docs/articles/clean.md:1: token: Infrastructure"),
            ("docs/articles/clean.md", "`App` facade\n",
             "docs/articles/clean.md:1: token: `App`"),
            ("docs/articles/hw/deep.md", "[broken](missing.md)\n",
             "docs/articles/hw/deep.md:1: link: missing.md"),
            ("docs/articles/hw/deep.md", "`src/missing.hpp`\n",
             "docs/articles/hw/deep.md:1: path: src/missing.hpp"),
            ("docs/articles/hw/deep.md", "Infrastructure\n",
             "docs/articles/hw/deep.md:1: token: Infrastructure"),
            ("docs/safety/traceability.md", "[broken](missing.md)\n",
             "docs/safety/traceability.md:1: link: missing.md"),
            ("docs/safety/traceability.md", "`src/missing.hpp`\n",
             "docs/safety/traceability.md:1: path: src/missing.hpp"),
            ("docs/safety/traceability.md", "Infrastructure\n",
             "docs/safety/traceability.md:1: token: Infrastructure"),
            ("openspec/specs/demo/spec.md", "[broken](missing.md)\n",
             "openspec/specs/demo/spec.md:1: link: missing.md"),
            ("openspec/specs/demo/spec.md", "Infrastructure\n",
             "openspec/specs/demo/spec.md:1: token: Infrastructure"),
            ("openspec/specs/demo/spec.md", "App<Policy> and App::create\n",
             "openspec/specs/demo/spec.md:1: token: App<P"),
            ("openspec/specs/demo/spec.md",
             "an active document contains a forbidden legacy identifier such as "
             "`Infrastructure` or `nexigen-run`\nInfrastructure elsewhere\n",
             "openspec/specs/demo/spec.md:2: token: Infrastructure"),
        ]
        for document, body, needle in cases:
            if not expect_failure(document, body, needle):
                return 1
        (root / "docs" / "clean.md").write_text("# Clean\n", encoding="utf-8")
        (root / "docs" / "articles" / "clean.md").write_text(
            "# Article\n\n[Clean](../clean.md) and `src/clean.cpp`.\n", encoding="utf-8")
        (root / "docs" / "articles" / "hw" / "deep.md").write_text(
            "# Deep article\n\n[Clean](../../clean.md) and `src/clean.cpp`.\n",
            encoding="utf-8")
        (root / "docs" / "safety" / "traceability.md").write_text(
            "# Safety traceability\n\n[Clean](../clean.md) and `src/clean.cpp`.\n",
            encoding="utf-8")
        (root / "openspec" / "specs" / "demo" / "spec.md").write_text(
            "# Spec\n\n[Clean](../../../docs/clean.md).\n"
            "Retired `src/old_removed.cpp` is quoted, not resolved.\n"
            "An active document contains a forbidden legacy identifier such as "
            "`Infrastructure` or `nexigen-run` as examples.\n",
            encoding="utf-8")

        # Malformed row and missing allowlist fail closed with a path/row.
        good_allowlist = allowlist.read_text(encoding="utf-8")
        allowlist.write_text(good_allowlist + "runtime\tonly-two-fields\n", encoding="utf-8")
        code, _output, error = call()
        if code != 2 or str(allowlist) not in error or "expected 3 tab-separated fields" not in error:
            print(f"self-test FAILED: malformed allowlist row was accepted: {code} {error}")
            return 1
        allowlist.write_text(good_allowlist + "bogus\tpattern\treason\n", encoding="utf-8")
        if call()[0] != 2:
            print("self-test FAILED: unknown allowlist kind was accepted")
            return 1
        allowlist.write_text(good_allowlist + "term\t[\tinvalid regex\n", encoding="utf-8")
        if call()[0] != 2:
            print("self-test FAILED: invalid term regex was accepted")
            return 1
        allowlist.unlink()
        code, _output, error = call()
        if code != 2 or str(allowlist) not in error:
            print("self-test FAILED: missing allowlist did not name its path")
            return 1
        allowlist.write_text(good_allowlist, encoding="utf-8")

        # Read-only: no file in the fixture tree changed or was added.
        after = {
            path.relative_to(root).as_posix(): path.read_bytes()
            for path in root.rglob("*") if path.is_file()
        }
        if after != snapshot:
            print("self-test FAILED: gate modified the fixture tree")
            return 1

    print("docs-links selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--allowlist", default=DEFAULT_ALLOWLIST)
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    root = Path(arguments.root).resolve()
    allowlist_path = Path(arguments.allowlist)
    if not allowlist_path.is_absolute():
        allowlist_path = root / allowlist_path
    return run(root, allowlist_path)


if __name__ == "__main__":
    sys.exit(main())
