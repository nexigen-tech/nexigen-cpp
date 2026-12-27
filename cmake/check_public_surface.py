#!/usr/bin/env python3
"""Enforce the installed public surface: signature-backed or listed and dated.

A public header is installed (spec `quality/public-surface`). It is allowed only
when its declared type/function appears in a public declaration of another
public header, or when it has a row in `cmake/public-surface.tsv` with a module,
a reason and a deadline. The static check is a heuristic: it extracts the names
a header declares and looks for them in the declaration lines of the other
public headers. Inline function bodies, private member declarations, comments
and includes do not count. A header with no extractable name is treated as
unbacked and needs a row.

Rows are shrink-only: a row whose header is no longer public, whose header is
now signature-backed, or whose deadline passed, fails.

Usage:
  check_public_surface.py [--root DIR] [--list PATH] [--today YYYY-MM-DD]
                          [--report] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_LIST = "cmake/public-surface.tsv"
LIST_HEADER = "# header\tmodule\treason\tdeadline"
INCLUDE_ROOT = "include/nexigen"
HEADER_SUFFIX = ".hpp"
KEYWORDS = frozenset({
    "if", "for", "while", "switch", "return", "sizeof", "alignof", "decltype",
    "static_cast", "reinterpret_cast", "const_cast", "dynamic_cast", "operator",
    "requires", "noexcept", "static_assert", "template", "typename", "using",
    "namespace", "class", "struct", "enum", "concept", "void", "bool", "char",
    "int", "long", "short", "double", "float", "auto", "const", "constexpr",
    "inline", "explicit", "virtual", "override", "final", "public", "private",
    "protected", "std", "stdin", "stdout", "stderr", "main",
})
DECL = re.compile(r"\b(?:class|struct|enum\s+class|enum|concept)\s+([A-Za-z_]\w*)")
ALIAS = re.compile(r"\busing\s+([A-Za-z_]\w*)\s*=")
FUNCTION = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
DETAIL_NS = re.compile(r"namespace\s+(?:nexigen::\w+::detail|detail)\b")
DECLARATION_MARKERS = ("(", ": public", ": private", ": protected",
                       "requires ", "constexpr ", " = ", "= default")


def public_headers(root: Path) -> list[Path]:
    base = root / INCLUDE_ROOT
    return sorted(path for path in base.rglob("*" + HEADER_SUFFIX)
                  if "detail" not in path.relative_to(base).parts)


def strip_strings(code: str) -> str:
    code = re.sub(r'"(?:\\.|[^"\\])*"', '""', code)
    return re.sub(r"'(?:\\.|[^'\\])*'", "''", code)


def opens_function(code: str) -> bool:
    if any(word in code for word in ("class ", "struct ", "union ", "namespace ",
                                     "enum ", "using ", "template <")):
        return False
    return "(" in code and "=" not in code.split("(", 1)[0]


def declaration_like(code: str) -> bool:
    return any(marker in code for marker in DECLARATION_MARKERS)


def declaration_lines(path: Path) -> list[str]:
    """Code lines outside function bodies that look like declarations."""
    lines: list[str] = []
    stack: list[str] = []
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        stripped = raw.strip()
        if not stripped or stripped.startswith("//") or stripped.startswith("*") \
                or stripped.startswith("#"):
            continue
        code = strip_strings(stripped.split("//", 1)[0].strip())
        if not code:
            continue
        while code.startswith("}"):
            if stack:
                stack.pop()
            code = code[1:].strip()
        if not code:
            continue
        head = code.split("{", 1)[0].strip() if opens_function(code) else code
        if "function" not in stack and declaration_like(head):
            lines.append(head)
        opens = code.count("{")
        if opens:
            kind = "function" if opens_function(code) else "scope"
            stack.extend([kind] * opens)
        for _ in range(code.count("}")):
            if stack:
                stack.pop()
    return lines


def is_detail_header(path: Path) -> bool:
    return DETAIL_NS.search(path.read_text(encoding="utf-8", errors="ignore")) is not None


def declared_names(path: Path) -> set[str]:
    text = path.read_text(encoding="utf-8", errors="ignore")
    names = set(DECL.findall(text)) | set(ALIAS.findall(text))
    stem = path.stem
    names.add("".join(part.capitalize() for part in stem.split("_")))
    return {name for name in names if len(name) > 2 and name not in KEYWORDS}


def backed_names(headers: list[Path]) -> dict[Path, set[str]]:
    """Header -> declared names found in another public header's declarations.

    A detail-namespace helper is backed only by declarations in its own module:
    same-named types in another module's public namespace are distinct C++
    entities and do not make the helper part of the shared signature surface.
    """
    lines_by_header = {header: declaration_lines(header) for header in headers}
    module_by_header: dict[Path, str] = {}
    for header in headers:
        for ancestor in header.parents:
            if ancestor.name == "nexigen" and ancestor.parent.name == "include":
                module_by_header[header] = header.relative_to(ancestor).parts[0]
                break
        else:
            module_by_header[header] = header.parts[0]
    backed: dict[Path, set[str]] = {header: set() for header in headers}
    for header in headers:
        if not is_detail_header(header):
            backed[header].add("<public namespace>")
            continue
        for name in declared_names(header):
            pattern = re.compile(r"\b" + re.escape(name) + r"\b")
            for other, lines in lines_by_header.items():
                if other == header:
                    continue
                if module_by_header[other] != module_by_header[header]:
                    continue
                if any(pattern.search(line) for line in lines):
                    backed[header].add(name)
                    break
    return backed


def parse_list(path: Path) -> tuple[list[dict[str, str]], list[str]]:
    rows: list[dict[str, str]] = []
    errors: list[str] = []
    header_seen = False
    if not path.is_file():
        return [], [f"public-surface: list not found: {path}"]
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == LIST_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"public-surface:{number}: expected 4 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        header, module, reason, deadline = (cell.strip() for cell in cells)
        if not header or not module or not reason or not deadline:
            errors.append(f"public-surface:{number}: header, module, reason and deadline "
                          f"are required")
            continue
        if not header.startswith(f"nexigen/{module}/"):
            errors.append(f"public-surface:{number}: header '{header}' is not in module "
                          f"'{module}'")
            continue
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"public-surface:{number}: deadline '{deadline}' is not an ISO date")
            continue
        rows.append({"number": str(number), "header": header, "module": module,
                     "reason": reason, "deadline": deadline})
    if not header_seen:
        errors.append(f"public-surface: missing the '{LIST_HEADER}' header")
    return rows, errors


def run(root: Path, list_path: Path, today: _dt.date, report: bool) -> int:
    headers = public_headers(root)
    relative = {header: header.relative_to(root / "include").as_posix()
                for header in headers}
    rows, errors = parse_list(list_path)
    listed: dict[str, dict[str, str]] = {}
    for row in rows:
        if row["header"] in listed:
            errors.append(f"public-surface:{row['number']}: duplicate row for {row['header']}")
            continue
        listed[row["header"]] = row
    backed = backed_names(headers)

    for header, name in relative.items():
        row = listed.get(name)
        if row is not None:
            if _dt.date.fromisoformat(row["deadline"]) < today:
                errors.append(f"public-surface:{row['number']}: row expired on "
                              f"{row['deadline']}: {name}")
            elif backed[header]:
                errors.append(f"public-surface:{row['number']}: stale row, header is now "
                              f"signature-backed: {name}")
            continue
        if not backed[header]:
            errors.append(f"public-surface: {name} is not backed by a public declaration "
                          f"and has no row in {DEFAULT_LIST}")
        elif report:
            print(f"{name}: backed by {', '.join(sorted(backed[header]))}")

    for name, row in sorted(listed.items()):
        if name not in relative.values():
            errors.append(f"public-surface:{row['number']}: stale row, header is not public: "
                          f"{name}")

    if errors:
        for message in errors:
            print(message)
        print(f"public-surface: {len(errors)} violation(s)")
        return 1
    print(f"public-surface: ok ({len(headers)} public header(s), {len(listed)} listed)")
    return 0


def self_test() -> int:
    today = _dt.date(2026, 12, 12)
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        base = root / INCLUDE_ROOT
        (base / "demo").mkdir(parents=True)
        (base / "demo" / "shared.hpp").write_text(
            "namespace nexigen::demo { struct PublicType { int value; }; }\n")
        (base / "demo" / "signature.hpp").write_text(
            "namespace nexigen::demo::detail { struct SignatureType { int value; }; }\n")
        (base / "demo" / "user.hpp").write_text(
            "namespace nexigen::demo { SignatureType make_public(); }\n")
        (base / "demo" / "inline.hpp").write_text(
            "namespace nexigen::demo::detail { struct InlineHelper { int value; }; }\n")
        (base / "demo" / "body.hpp").write_text(
            "namespace nexigen::demo {\n"
            "inline int use() { InlineHelper value{}; return value.value; }\n"
            "}\n")
        listing = root / "public-surface.tsv"
        listing.write_text(LIST_HEADER + "\n")
        if run(root, listing, today, False) == 0:
            print("public-surface selftest: expected an unlisted inline-body helper violation")
            return 1
        listing.write_text(LIST_HEADER +
                           "\nnexigen/demo/inline.hpp\tdemo\taccepted helper\t2027-06-30\n")
        if run(root, listing, today, False) != 0:
            print("public-surface selftest: a listed helper should pass")
            return 1
        listing.write_text(LIST_HEADER +
                           "\nnexigen/demo/inline.hpp\tdemo\texpired\t2026-01-01\n")
        if run(root, listing, today, False) == 0:
            print("public-surface selftest: expected an expired-row violation")
            return 1
        listing.write_text(LIST_HEADER +
                           "\nnexigen/demo/signature.hpp\tdemo\tnow backed\t2027-06-30\n")
        if run(root, listing, today, False) == 0:
            print("public-surface selftest: expected a stale signature-backed row violation")
            return 1
        listing.write_text(LIST_HEADER +
                           "\nnexigen/demo/missing.hpp\tdemo\tnot public\t2027-06-30\n")
        if run(root, listing, today, False) == 0:
            print("public-surface selftest: expected a stale non-public row violation")
            return 1
        listing.write_text(LIST_HEADER +
                           "\nnexigen/demo/inline.hpp\tlogging\twrong module\t2027-06-30\n")
        if run(root, listing, today, False) == 0:
            print("public-surface selftest: expected a module-mismatch violation")
            return 1
    print("public-surface selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--list", default=DEFAULT_LIST)
    parser.add_argument("--today", default=None)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    root = Path(arguments.root).resolve()
    list_path = Path(arguments.list)
    if not list_path.is_absolute():
        list_path = root / list_path
    today = _dt.date.fromisoformat(arguments.today) if arguments.today else _dt.date.today()
    return run(root, list_path, today, arguments.report)


if __name__ == "__main__":
    sys.exit(main())
