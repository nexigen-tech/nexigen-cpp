#!/usr/bin/env python3
"""Mechanize the objective reviewed rules of docs/agents/architecture-rules.md.

Three fail-closed rules, with no exception baseline:

* rule 2.5 -- library code under `include/` or `src/` defines an entry point
  (`int main(` in masked code, or a `main.cpp`/`main.cc` entry file);
* rule 2.8 -- a module under `include/nexigen/<module>/` or `src/<module>/`
  names a sibling daemon (`tools/nexigen-*` mapped to another module); the
  complete daemon table is cross-checked against `check_layering.TOOL_MODULES`
  for the shared entries, and an unknown or stale tool directory fails closed;
* rule 3.4 -- a `namespace detail` block is not nested under
  `nexigen::<module>` (module rows come from `cmake/layering.tsv`).

Comments and literals are masked with line numbers preserved. Rules 2.5 and 3.4
also mask string/char literals; rule 2.8 keeps string literals so a library
string naming a sibling daemon is caught.

Usage:
  check_layering_review_rules.py [--root DIR] [--layering PATH] [--self-test]

Exit codes: 0 clean, 1 violation, 2 missing or invalid input.
"""

from __future__ import annotations

import argparse
import contextlib
import io
import re
import sys
import tempfile
from pathlib import Path

_HERE = Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))

from check_layering import TOOL_MODULES, parse_table  # noqa: E402

DEFAULT_LAYERING = "cmake/layering.tsv"
INCLUDE_SUFFIXES = (".hpp", ".h")
SOURCE_SUFFIXES = (".cpp", ".hpp", ".h", ".cc")
ENTRY_NAMES = ("main.cpp", "main.cc")

# Complete reviewed daemon -> owning module table for all 21 tools/nexigen-*
# directories. The 11 entries shared with check_layering.TOOL_MODULES must
# agree; the extra entries do not widen detail-include permission.
DAEMON_MODULES = {
    "nexigen-canmon": "hw",
    "nexigen-canrx": "hw",
    "nexigen-canrx-hw": "hw",
    "nexigen-cantx": "hw",
    "nexigen-cantx-hw": "hw",
    "nexigen-canvbus": "hw",
    "nexigen-canview": "hw",
    "nexigen-chronod": "chrono",
    "nexigen-em": "exec",
    "nexigen-exec": "exec",
    "nexigen-hub": "hub",
    "nexigen-logd": "logging",
    "nexigen-logview": "logging",
    "nexigen-metricsd": "metrics",
    "nexigen-metrics-bridge": "metrics",
    "nexigen-observe": "hub",
    "nexigen-phmd": "phm",
    "nexigen-recd": "recorder",
    "nexigen-export": "recorder",
    "nexigen-videoview": "recorder",
    "nexigen-sm": "sm",
    "nexigen-traced": "tracing",
    "nexigen-probe": "runtime",
}

MAIN = re.compile(r"\bint\s+main\s*\(")
NAMESPACE = re.compile(
    r"(?<![\w:])(?:inline\s+)?namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)\s*(\{)?")


def mask_source(text: str, strip_literals: bool) -> str:
    """Blank comments (and literals when requested), preserving newlines/offsets."""
    out = list(text)
    i = 0
    size = len(text)
    while i < size:
        char = text[i]
        if char == "/" and i + 1 < size and text[i + 1] == "/":
            while i < size and text[i] != "\n":
                out[i] = " "
                i += 1
            continue
        if char == "/" and i + 1 < size and text[i + 1] == "*":
            out[i] = out[i + 1] = " "
            i += 2
            while i < size and not (text[i] == "*" and i + 1 < size and text[i + 1] == "/"):
                if text[i] != "\n":
                    out[i] = " "
                i += 1
            if i < size:
                out[i] = out[i + 1] = " "
                i += 2
            continue
        if char == "R" and i + 1 < size and text[i + 1] == '"':
            delimiter_end = text.find("(", i + 2)
            if delimiter_end != -1:
                delimiter = text[i + 2 : delimiter_end]
                closing = ")" + delimiter + '"'
                literal_end = text.find(closing, delimiter_end + 1)
                limit = size if literal_end == -1 else literal_end + len(closing)
                if strip_literals:
                    for j in range(i, limit):
                        if out[j] != "\n":
                            out[j] = " "
                i = limit
                continue
        if char == "'" and i > 0 and (text[i - 1].isalnum() or text[i - 1] == "_"):
            # A digit separator (`1'000`), not a character literal.
            i += 1
            continue
        if char in ('"', "'"):
            quote = char
            if strip_literals:
                out[i] = " "
            i += 1
            while i < size and text[i] != quote:
                if text[i] == "\\" and i + 1 < size:
                    if strip_literals:
                        out[i] = " "
                        if text[i + 1] != "\n":
                            out[i + 1] = " "
                    i += 2
                    continue
                if strip_literals and text[i] != "\n":
                    out[i] = " "
                i += 1
            if i < size:
                if strip_literals:
                    out[i] = " "
                i += 1
            continue
        i += 1
    return "".join(out)


def line_of(text: str, index: int) -> int:
    return text.count("\n", 0, index) + 1


def library_files(root: Path) -> list[Path]:
    """Every library header/source plus any main.cpp/main.cc entry candidate."""
    found: set[Path] = set()
    include_nexigen = root / "include" / "nexigen"
    if include_nexigen.is_dir():
        for suffix in INCLUDE_SUFFIXES:
            found.update(path for path in include_nexigen.rglob(f"*{suffix}") if path.is_file())
    src = root / "src"
    if src.is_dir():
        for suffix in SOURCE_SUFFIXES:
            found.update(path for path in src.rglob(f"*{suffix}") if path.is_file())
    for directory in ("include", "src"):
        base = root / directory
        if not base.is_dir():
            continue
        for entry in ENTRY_NAMES:
            found.update(path for path in base.rglob(entry) if path.is_file())
    return sorted(found, key=lambda path: path.relative_to(root).as_posix())


def module_of(relative: Path) -> str | None:
    parts = relative.parts
    if len(parts) >= 4 and parts[0] == "include" and parts[1] == "nexigen":
        return parts[2]
    if len(parts) >= 3 and parts[0] == "src":
        return parts[1]
    return None


def daemon_pattern(daemon_modules: dict[str, str]) -> re.Pattern[str]:
    names = sorted(daemon_modules, key=lambda name: (-len(name), name))
    body = "|".join(re.escape(name) for name in names)
    return re.compile(rf"(?<![\w-])(?:{body})(?![\w-])")


def check_entry_points(root: Path, files: list[Path]) -> list[tuple[str, int, str, str]]:
    violations: list[tuple[str, int, str, str]] = []
    for path in files:
        relative = path.relative_to(root)
        rel_posix = relative.as_posix()
        text = path.read_text(encoding="utf-8", errors="ignore")
        masked = mask_source(text, strip_literals=True)
        matches = list(MAIN.finditer(masked))
        if matches:
            for match in matches:
                violations.append((rel_posix, line_of(text, match.start()), "2.5",
                                   "library code defines an entry point"))
        elif relative.name in ENTRY_NAMES and relative.parts and relative.parts[0] in ("include", "src"):
            violations.append((rel_posix, 1, "2.5", "library code defines an entry point"))
    return violations


def check_daemon_names(root: Path, files: list[Path],
                       daemon_modules: dict[str, str]) -> list[tuple[str, int, str, str]]:
    violations: list[tuple[str, int, str, str]] = []
    pattern = daemon_pattern(daemon_modules)
    for path in files:
        relative = path.relative_to(root)
        module = module_of(relative)
        if module is None:
            continue
        rel_posix = relative.as_posix()
        text = path.read_text(encoding="utf-8", errors="ignore")
        masked = mask_source(text, strip_literals=False)
        for match in pattern.finditer(masked):
            daemon = match.group(0)
            if daemon_modules[daemon] == module:
                continue
            violations.append((rel_posix, line_of(text, match.start()), "2.8",
                               f"module {module} names sibling daemon {daemon}"))
    return violations


def namespace_detail_violations(text: str, ranks: dict[str, int]) -> list[tuple[int, str]]:
    masked = mask_source(text, strip_literals=True)
    stack: list[tuple[str, ...] | None] = []
    violations: list[tuple[int, str]] = []
    position = 0
    for match in NAMESPACE.finditer(masked):
        for index in range(position, match.start()):
            char = masked[index]
            if char == "{":
                stack.append(None)
            elif char == "}" and stack:
                stack.pop()
        segments = tuple(match.group(1).split("::"))
        chain: list[str] = []
        for entry in stack:
            if entry is not None:
                chain.extend(entry)
        if match.group(2) == "{":
            full = chain + list(segments)
            for offset, segment in enumerate(segments):
                if segment != "detail":
                    continue
                detail_index = len(chain) + offset
                allowed = detail_index >= 2 and full[0] == "nexigen" and full[1] in ranks
                if not allowed:
                    violations.append((line_of(text, match.start()),
                                       "bare top-level namespace detail"))
                    break
            stack.append(segments)
            position = match.end()
        else:
            # Namespace alias or forward declaration; not a block.
            position = match.end()
    return violations


def check_detail_namespaces(root: Path, files: list[Path],
                            ranks: dict[str, int]) -> list[tuple[str, int, str, str]]:
    violations: list[tuple[str, int, str, str]] = []
    for path in files:
        relative = path.relative_to(root)
        rel_posix = relative.as_posix()
        text = path.read_text(encoding="utf-8", errors="ignore")
        for line, detail in namespace_detail_violations(text, ranks):
            violations.append((rel_posix, line, "3.4", detail))
    return violations


def validate_daemon_map(root: Path, daemon_modules: dict[str, str]) -> list[str]:
    errors: list[str] = []
    for name, expected in sorted(TOOL_MODULES.items()):
        actual = daemon_modules.get(name)
        if actual != expected:
            errors.append(f"daemon map entry {name} maps to {actual!r}, "
                          f"check_layering.TOOL_MODULES maps to {expected!r}")
    tools = root / "tools"
    if not tools.is_dir():
        errors.append(f"tools directory not found: {tools}")
        return errors
    present = {
        path.name for path in tools.iterdir()
        if path.is_dir() and path.name.startswith("nexigen-")
    }
    for name in sorted(present - set(daemon_modules)):
        errors.append(f"unknown daemon directory tools/{name} "
                      f"(add it to DAEMON_MODULES)")
    for name in sorted(set(daemon_modules) - present):
        errors.append(f"stale DAEMON_MODULES entry {name}: tools/{name} not found")
    return errors


def run(root: Path, layering_path: Path,
        daemon_modules: dict[str, str] | None = None) -> int:
    table_map = DAEMON_MODULES if daemon_modules is None else daemon_modules
    errors: list[str] = []
    if not root.is_dir():
        errors.append(f"root directory not found: {root}")
    if not layering_path.is_file():
        errors.append(f"layering table not found: {layering_path}")
    if errors:
        for message in errors:
            print(f"layering-review-rules: {message}", file=sys.stderr)
        return 2
    ranks, table_errors = parse_table(layering_path.read_text(encoding="utf-8"))
    if table_errors:
        for message in table_errors:
            print(f"layering-review-rules: {message}", file=sys.stderr)
        return 2
    map_errors = validate_daemon_map(root, table_map)
    if map_errors:
        for message in map_errors:
            print(f"layering-review-rules: {message}", file=sys.stderr)
        return 2

    files = library_files(root)
    violations: list[tuple[str, int, str, str]] = []
    violations.extend(check_entry_points(root, files))
    violations.extend(check_daemon_names(root, files, table_map))
    violations.extend(check_detail_namespaces(root, files, ranks))
    unique = sorted(set(violations))
    if unique:
        for rel_posix, line, rule, detail in unique:
            print(f"{rel_posix}:{line}: rule {rule}: {detail}")
        print(f"layering-review-rules: {len(unique)} violation(s)")
        return 1
    print(f"layering-review-rules: ok ({len(files)} file(s), 3 rule(s) checked)")
    return 0


def _capture(root: Path, layering: Path) -> tuple[int, str, str]:
    out = io.StringIO()
    err = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = run(root, layering)
    return code, out.getvalue(), err.getvalue()


def _clean_fixture(root: Path) -> tuple[Path, Path, Path]:
    layering = root / "cmake" / "layering.tsv"
    layering.parent.mkdir(parents=True, exist_ok=True)
    layering.write_text(
        "# module\trank\tnote\n"
        "core\t0\tvocabulary\n"
        "demo\t1\tfixture module\n"
        "exec\t2\texecution\n",
        encoding="utf-8")
    for daemon in DAEMON_MODULES:
        (root / "tools" / daemon).mkdir(parents=True)
    demo = root / "include" / "nexigen" / "demo"
    demo.mkdir(parents=True)
    (root / "include" / "nexigen" / "exec").mkdir(parents=True)
    (root / "src" / "demo").mkdir(parents=True)
    (root / "src" / "exec").mkdir(parents=True)
    header = demo / "thing.hpp"
    header.write_text(
        "#pragma once\n"
        "namespace nexigen::demo {\n"
        "namespace detail {\n"
        "struct Impl {};\n"
        "}\n"
        "}\n",
        encoding="utf-8")
    return layering, header, root / "src" / "demo" / "thing.cpp"


def self_test() -> int:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        layering, header, source = _clean_fixture(root)

        def fail(message: str) -> int:
            print(f"layering-review-rules selftest: {message}")
            return 1

        code, out, _ = _capture(root, layering)
        if code != 0 or "3 rule(s) checked" not in out:
            return fail("clean tree should pass")

        header.write_text("#pragma once\n"
                          "// int main( namespace detail nexigen-chronod\n"
                          'constexpr const char* k = "int main( namespace detail";\n',
                          encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 0:
            return fail("comments and string literals should be masked for 2.5/3.4")

        own = root / "include" / "nexigen" / "exec" / "thing.hpp"
        own.write_text('#pragma once\nconstexpr const char* k = "nexigen-exec";\n',
                       encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 0:
            return fail("a module naming its own daemon should pass")

        header.write_text("#pragma once\nint main() { return 0; }\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "include/nexigen/demo/thing.hpp:2: rule 2.5: library code defines an entry point" not in out:
            return fail("int main in an include header should fail rule 2.5")

        header.write_text("#pragma once\n", encoding="utf-8")
        source.write_text("int main(int argc, char**) { return argc; }\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "src/demo/thing.cpp:1: rule 2.5: library code defines an entry point" not in out:
            return fail("int main in a source should fail rule 2.5")
        source.unlink()

        entry = root / "src" / "demo" / "main.cpp"
        entry.write_text("int helper() { return 0; }\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "src/demo/main.cpp:1: rule 2.5: library code defines an entry point" not in out:
            return fail("main.cpp under src should fail rule 2.5")
        entry.unlink()

        header.write_text('#pragma once\nconstexpr const char* k = "nexigen-chronod";\n',
                          encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "include/nexigen/demo/thing.hpp:2: rule 2.8: module demo names sibling daemon nexigen-chronod" not in out:
            return fail("foreign daemon name in a header should fail rule 2.8")

        header.write_text("#pragma once\n", encoding="utf-8")
        source.write_text('const char* k = "nexigen-exec";\n', encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "src/demo/thing.cpp:1: rule 2.8: module demo names sibling daemon nexigen-exec" not in out:
            return fail("foreign daemon name in a source should fail rule 2.8")
        source.unlink()

        header.write_text("namespace detail {\n}\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "include/nexigen/demo/thing.hpp:1: rule 3.4: bare top-level namespace detail" not in out:
            return fail("top-level namespace detail should fail rule 3.4")

        header.write_text("namespace nexigen::detail {\n}\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 1 or "include/nexigen/demo/thing.hpp:1: rule 3.4: bare top-level namespace detail" not in out:
            return fail("nexigen::detail should fail rule 3.4")

        header.write_text("namespace nexigen::demo::detail {\n}\n", encoding="utf-8")
        code, out, _ = _capture(root, layering)
        if code != 0:
            return fail("module-nested namespace detail should pass")

        unknown = root / "tools" / "nexigen-unknown"
        unknown.mkdir()
        code, _, err = _capture(root, layering)
        if code != 2 or "unknown daemon directory" not in err:
            return fail("an unknown daemon directory should fail closed")
        unknown.rmdir()

        stale = root / "tools" / "nexigen-sm"
        stale.rmdir()
        code, _, err = _capture(root, layering)
        if code != 2 or "stale DAEMON_MODULES entry nexigen-sm" not in err:
            return fail("a stale daemon map entry should fail closed")
        stale.mkdir()

        code, _, err = _capture(root, root / "cmake" / "missing.tsv")
        if code != 2 or "layering table not found" not in err:
            return fail("a missing layering table should exit 2")

    print("layering-review-rules selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--layering", default=DEFAULT_LAYERING)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    layering = Path(args.layering)
    if not layering.is_absolute():
        layering = root / layering
    return run(root, layering)


if __name__ == "__main__":
    sys.exit(main())
