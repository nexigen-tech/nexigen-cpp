#!/usr/bin/env python3
"""Validated CI evidence registry shared by the traceability gates.

`quality/ci-evidence.tsv` maps a `ci:<id>` identifier to one or more GitHub
Actions workflow jobs whose step runs a repository source file that carries
scenario annotations but is not registered as a CTest:

```
# id\tworkflow\tjob\tpath
packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh
```

The loader parses the registry, a deliberately small indentation-aware subset
of the workflow YAML (`jobs:` mapping, two-space job keys, their `steps:` list
with inline and block `run:` text) and verifies that the named job has a step
whose `run` command invokes the named path as a command token. No PyYAML or
GitHub Actions runtime is required.

Usage:
  ci_evidence.py [--root DIR] [--registry PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import shlex
import sys
from pathlib import Path

DEFAULT_REGISTRY = "quality/ci-evidence.tsv"
HEADER = ["id", "workflow", "job", "path"]
ID_PATTERN = re.compile(r"^[A-Za-z0-9_.-]+$")
WORKFLOW_DIR = ".github/workflows"


def is_annotation_path(rel_path: str) -> bool:
    """Return whether a repository-relative path is under an annotation root."""
    parts = [part for part in rel_path.replace("\\", "/").split("/") if part]
    if not parts or any(part == ".." for part in parts):
        return False
    if parts[0] == "tests":
        return True
    return len(parts) >= 3 and parts[0] == "tools" and parts[2] == "tests"


def _indent(line: str) -> int:
    return len(line) - len(line.lstrip(" "))


def _is_blank_or_comment(line: str) -> bool:
    stripped = line.strip()
    return not stripped or stripped.startswith("#")


def _strip_inline_comment(value: str) -> str:
    """Strip a YAML comment that is outside quotes."""
    quote: str | None = None
    escaped = False
    for index, char in enumerate(value):
        if escaped:
            escaped = False
            continue
        if char == "\\" and quote == '"':
            escaped = True
            continue
        if quote is not None:
            if char == quote:
                quote = None
            continue
        if char in ("'", '"'):
            quote = char
        elif char == "#" and (index == 0 or value[index - 1].isspace()):
            return value[:index].rstrip()
    return value.rstrip()


def _unquote_yaml(value: str) -> str:
    value = value.strip()
    if len(value) >= 2 and value[0] == value[-1] and value[0] in ("'", '"'):
        return value[1:-1]
    return value


def _parse_key_value(stripped: str) -> tuple[str, str] | None:
    if ":" not in stripped:
        return None
    key, value = stripped.split(":", 1)
    return key.strip(), value.strip()


def _collect_block(lines: list[str], start: int, key_indent: int) -> tuple[str, int]:
    """Collect a YAML block scalar body; return text and next line index."""
    collected: list[str] = []
    index = start
    while index < len(lines):
        line = lines[index]
        if _is_blank_or_comment(line):
            index += 1
            continue
        if _indent(line) <= key_indent:
            break
        collected.append(line.strip())
        index += 1
    return "\n".join(collected), index


def _parse_steps_run_texts(job_lines: list[str]) -> list[str]:
    """Return the `run` text of every step in one job's `steps:` block."""
    steps_start = None
    for index, line in enumerate(job_lines):
        if _is_blank_or_comment(line):
            continue
        if _indent(line) == 4 and line.strip().split(":", 1)[0].strip() == "steps":
            steps_start = index + 1
            break
    if steps_start is None:
        return []
    runs: list[str] = []
    index = steps_start
    while index < len(job_lines):
        line = job_lines[index]
        if _is_blank_or_comment(line):
            index += 1
            continue
        if _indent(line) <= 4:
            break
        index = _scan_step_lines(job_lines, index, runs)
    return runs


def _scan_step_lines(job_lines: list[str], index: int, runs: list[str]) -> int:
    """Scan one step (or a stray line) inside the steps block."""
    line = job_lines[index]
    indent = _indent(line)
    stripped = line.strip()
    if indent < 6:
        index += 1
        return index
    if indent == 6 and stripped.startswith("-"):
        rest = stripped[1:].lstrip()
        return _consume_step_entry(job_lines, index, rest, 8, runs)
    if indent >= 8:
        return _consume_step_entry(job_lines, index, stripped, indent, runs)
    index += 1
    return index


def _consume_step_entry(job_lines: list[str], index: int, first_text: str,
                        key_indent: int, runs: list[str]) -> int:
    """Consume a key line (and a possible run block) inside a step."""
    parsed = _parse_key_value(first_text)
    if parsed is not None and parsed[0] == "run":
        value = _strip_inline_comment(parsed[1])
        if re.fullmatch(r"[|>][+-]?", value):
            body, next_index = _collect_block(job_lines, index + 1, key_indent)
            runs.append(body)
            return next_index
        if value:
            runs.append(_unquote_yaml(value))
    return index + 1


def parse_workflow_jobs(text: str) -> dict[str, list[str]]:
    """Parse top-level `jobs` -> job -> list of step `run` texts."""
    lines = text.splitlines()
    jobs_start = None
    for index, line in enumerate(lines):
        if re.match(r"^jobs:\s*(?:#.*)?$", line):
            jobs_start = index + 1
            break
    if jobs_start is None:
        return {}
    jobs: dict[str, list[str]] = {}
    current_job: str | None = None
    current_lines: list[str] = []

    def finish_job() -> None:
        if current_job is not None:
            jobs[current_job] = _parse_steps_run_texts(current_lines)

    for line in lines[jobs_start:]:
        if _is_blank_or_comment(line):
            if current_job is not None:
                current_lines.append(line)
            continue
        if _indent(line) == 0:
            break
        if _indent(line) == 2:
            match = re.match(r"^  ([A-Za-z0-9_.-]+):\s*(?:#.*)?$", line)
            if match is not None:
                finish_job()
                current_job = match.group(1)
                current_lines = [line]
                continue
        if current_job is not None:
            current_lines.append(line)
    finish_job()
    return jobs


def _run_tokens(run_text: str) -> list[str]:
    tokens: list[str] = []
    for line in run_text.splitlines():
        if not line.strip():
            continue
        try:
            lexer = shlex.shlex(line, posix=True, punctuation_chars=";&|()")
            lexer.whitespace_split = True
            lexer.commenters = "#"
            tokens.extend(list(lexer))
        except ValueError:
            tokens.extend(line.split())
    return tokens


SHELL_WRAPPERS = {"bash", "sh", "env", "python", "python3", "command", "exec",
                  "nohup", "time", "xargs"}


def run_invokes_path(run_text: str, rel_path: str) -> bool:
    """Return whether shell run text invokes `rel_path` in command position."""
    target = rel_path[:-2] if rel_path.startswith("./") else rel_path
    for line in run_text.splitlines():
        expect_command = True
        for token in _run_tokens(line):
            if token in (";", "&&", "||", "|", "&", "(", ")"):
                expect_command = True
                continue
            if not expect_command:
                continue
            candidate = token[2:] if token.startswith("./") else token
            if candidate == target:
                return True
            if token.rsplit("/", 1)[-1] in SHELL_WRAPPERS:
                continue
            if token.startswith("-") or ("=" in token and "/" not in token):
                continue
            expect_command = False
    return False


def _parse_workflow_file(root: Path, workflow: str) -> tuple[dict[str, list[str]], str | None]:
    candidate = root / WORKFLOW_DIR / workflow
    try:
        resolved = candidate.resolve()
        resolved.relative_to((root / WORKFLOW_DIR).resolve())
    except (OSError, ValueError):
        return {}, f"workflow path '{workflow}' escapes {WORKFLOW_DIR}"
    if not candidate.is_file():
        return {}, f"workflow file {WORKFLOW_DIR}/{workflow} does not exist"
    return parse_workflow_jobs(candidate.read_text(encoding="utf-8")), None


def _validate_row(root: Path, identifier: str, workflow: str, job: str,
                  rel_path: str, workflow_cache: dict[str, tuple[dict[str, list[str]], str | None]]
                  ) -> str | None:
    prefix = (f"ci-evidence: id '{identifier}' workflow '{workflow}' job '{job}': ")
    if not is_annotation_path(rel_path):
        return prefix + f"path '{rel_path}' is outside the annotation roots"
    if not (root / rel_path).is_file():
        return prefix + f"path '{rel_path}' does not exist"
    if workflow not in workflow_cache:
        workflow_cache[workflow] = _parse_workflow_file(root, workflow)
    jobs, workflow_error = workflow_cache[workflow]
    if workflow_error is not None:
        return prefix + workflow_error
    if job not in jobs:
        return prefix + f"job '{job}' is absent from {WORKFLOW_DIR}/{workflow}"
    if not any(run_invokes_path(run_text, rel_path) for run_text in jobs[job]):
        return prefix + f"no step in job '{job}' runs '{rel_path}'"
    return None


def load_registry(root: Path, registry_path: Path | None = None
                  ) -> tuple[dict[str, set[str]], list[str]]:
    """Load and validate `quality/ci-evidence.tsv`.

    Returns `id -> set(source paths)` for valid rows and deterministic error
    diagnostics. A missing registry file is valid and yields an empty map.
    """
    path = registry_path if registry_path is not None else root / DEFAULT_REGISTRY
    if not path.is_file():
        return {}, []
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        return {}, [f"ci-evidence: cannot read {path}: {error}"]
    registry: dict[str, set[str]] = {}
    errors: list[str] = []
    header_seen = False
    seen: set[tuple[str, str, str, str]] = set()
    workflow_cache: dict[str, tuple[dict[str, list[str]], str | None]] = {}
    for number, raw in enumerate(text.splitlines(), start=1):
        if not raw.strip():
            continue
        if raw.startswith("#"):
            if not header_seen:
                cells = [cell.strip() for cell in raw.split("\t")]
                header_seen = bool(cells) and [cells[0].lstrip("#").strip(), *cells[1:]] == HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(
                f"ci-evidence:{number}: malformed row (expected 4 tab-separated fields, "
                f"got {len(cells)})")
            continue
        identifier, workflow, job, rel_path = [cell.strip() for cell in cells]
        if not identifier or not workflow or not job or not rel_path:
            errors.append(
                f"ci-evidence:{number}: empty field in id '{identifier}' workflow "
                f"'{workflow}' job '{job}' path '{rel_path}'")
            continue
        if ID_PATTERN.fullmatch(identifier) is None:
            errors.append(
                f"ci-evidence:{number}: malformed id '{identifier}' workflow "
                f"'{workflow}' job '{job}'")
            continue
        key = (identifier, workflow, job, rel_path)
        if key in seen:
            errors.append(
                f"ci-evidence:{number}: duplicate row for id '{identifier}' workflow "
                f"'{workflow}' job '{job}' path '{rel_path}'")
            continue
        seen.add(key)
        error = _validate_row(root, identifier, workflow, job, rel_path, workflow_cache)
        if error is not None:
            errors.append(error)
            continue
        registry.setdefault(identifier, set()).add(rel_path)
    if not header_seen:
        errors.append(
            f"ci-evidence: {DEFAULT_REGISTRY} is missing the '# id\\tworkflow\\tjob\\tpath' header")
    return registry, errors


def self_test() -> int:
    import tempfile

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / "tests/packaging").mkdir(parents=True)
        smoke = root / "tests/packaging/smoke_test.sh"
        smoke.write_text("#!/bin/sh\n", encoding="utf-8")
        workflows = root / WORKFLOW_DIR
        workflows.mkdir(parents=True)
        (workflows / "ci.yml").write_text(
            "name: CI\n\njobs:\n"
            "  clang:\n"
            "    runs-on: ubuntu-latest\n"
            "    steps:\n"
            "      - uses: actions/checkout@v4\n"
            "      - name: Smoke\n"
            "        run: ./tests/packaging/smoke_test.sh build/clang\n"
            "  com:\n"
            "    steps:\n"
            "      - name: Smoke block\n"
            "        run: |\n"
            "          echo prepare\n"
            "          ./tests/packaging/smoke_test.sh build/com\n",
            encoding="utf-8")
        registry = root / DEFAULT_REGISTRY
        registry.parent.mkdir(parents=True)
        registry.write_text(
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh\n"
            "packaging-smoke\tci.yml\tcom\ttests/packaging/smoke_test.sh\n",
            encoding="utf-8")
        loaded, errors = load_registry(root)
        if errors or loaded != {"packaging-smoke": {"tests/packaging/smoke_test.sh"}}:
            print(f"ci-evidence self-test FAILED: valid registry rejected: errors={errors} "
                  f"loaded={loaded}")
            return 1
        if run_invokes_path("# ./tests/packaging/smoke_test.sh", "tests/packaging/smoke_test.sh"):
            print("ci-evidence self-test FAILED: comment mention accepted")
            return 1
        if run_invokes_path("echo ./tests/packaging/smoke_test.sh", "tests/packaging/smoke_test.sh"):
            print("ci-evidence self-test FAILED: substring mention accepted")
            return 1
        registry.write_text(
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tmissing\ttests/packaging/smoke_test.sh\n",
            encoding="utf-8")
        _loaded, errors = load_registry(root)
        if not errors or "missing" not in errors[0] or "ci.yml" not in errors[0] or \
                "packaging-smoke" not in errors[0]:
            print(f"ci-evidence self-test FAILED: missing job not rejected: {errors}")
            return 1
        print("ci-evidence self-test: registry, workflow jobs and run-token matching checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--registry", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    registry_path = Path(args.registry).resolve() if args.registry else None
    registry, errors = load_registry(root, registry_path)
    if errors:
        for message in errors:
            print(message)
        print(f"ci-evidence: {len(errors)} violation(s)")
        return 1
    print(f"ci-evidence: {len(registry)} identifier(s) validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
