#!/usr/bin/env python3
"""Require every public header to declare its names in its module's namespace.

A header under `include/nexigen/<module>/` may open top-level namespace blocks
only for

* `nexigen::<module>` or a sub-namespace of it;
* `std`, for the `std::formatter` specialisations mandate 11 requires;
* `nexigen::core`, and only when the block contains nothing but
  `EnumTraits<...>` specialisations (the vocabulary template lives in `core`,
  so its specialisations must too).

Anything else (a forward declaration of another module's type, the generic
`nexigen::to_string`) is an entry in `cmake/module-namespace-exceptions.tsv`
with a reason. The exceptions file is shrink-only: a stale entry fails the gate.

Only top-level namespace blocks are inspected. A nested `namespace detail {`
inside the module block is relative to it and needs no separate rule.

Usage: check_module_namespace.py [--root DIR] [--exceptions PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_EXCEPTIONS = "cmake/module-namespace-exceptions.tsv"
HEADER = ["header", "namespace", "reason"]
NAMESPACE = re.compile(
    r"(?<![\w:])(?:inline\s+)?namespace\s+([A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)\s*(\{)?")
IDENTIFIER = re.compile(r"[A-Za-z_]\w*")


def mask_literals(text: str) -> str:
    """Blank comments and string/character literals, keeping newlines and offsets."""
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
                closing = ')' + delimiter + '"'
                literal_end = text.find(closing, delimiter_end + 1)
                limit = size if literal_end == -1 else literal_end + len(closing)
                for j in range(i + 2, limit):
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
            i += 1
            while i < size and text[i] != quote:
                if text[i] == "\\" and i + 1 < size:
                    out[i] = " "
                    i += 1
                if text[i] != "\n":
                    out[i] = " "
                i += 1
            i += 1
            continue
        i += 1
    return "".join(out)


def brace_pairs(text: str) -> dict[int, int]:
    pairs: dict[int, int] = {}
    stack: list[int] = []
    for index, char in enumerate(text):
        if char == "{":
            stack.append(index)
        elif char == "}" and stack:
            opening = stack.pop()
            pairs[opening] = index
            pairs[index] = opening
    return pairs


def match_angle(text: str, start: int) -> int:
    depth = 0
    for index in range(start, len(text)):
        if text[index] == "<":
            depth += 1
        elif text[index] == ">":
            depth -= 1
            if depth == 0:
                return index
    return -1


def namespace_blocks(text: str) -> list[tuple[str, int, int]]:
    """Top-level `namespace NAME { ... }` blocks as (name, open brace, close brace)."""
    masked = mask_literals(text)
    pairs = brace_pairs(masked)
    blocks: list[tuple[str, int, int]] = []
    depth = 0
    position = 0
    for match in NAMESPACE.finditer(masked):
        depth += masked.count("{", position, match.start())
        depth -= masked.count("}", position, match.start())
        position = match.start()
        if depth != 0 or match.group(2) is None:
            continue
        opening = match.end() - 1
        closing = pairs.get(opening)
        if closing is not None:
            blocks.append((match.group(1), opening, closing))
    return blocks


def is_enum_traits_only(content: str) -> bool:
    """Whether a masked block body is a sequence of `EnumTraits` specialisations."""
    index = 0
    size = len(content)
    while True:
        while index < size and content[index].isspace():
            index += 1
        if index >= size:
            return True
        if not content.startswith("template", index):
            return False
        after = index + len("template")
        if after < size and IDENTIFIER.match(content[after]):
            return False
        angle = content.find("<", after)
        if angle == -1:
            return False
        angle_end = match_angle(content, angle)
        if angle_end == -1:
            return False
        index = angle_end + 1
        while index < size and content[index].isspace():
            index += 1
        for keyword in ("struct", "class"):
            if content.startswith(keyword, index):
                after = index + len(keyword)
                if after >= size or not IDENTIFIER.match(content[after]):
                    index = after
                    break
        else:
            return False
        while index < size and content[index].isspace():
            index += 1
        if not content.startswith("EnumTraits", index):
            return False
        after = index + len("EnumTraits")
        if after < size and IDENTIFIER.match(content[after]):
            return False
        angle = content.find("<", after)
        if angle == -1:
            return False
        angle_end = match_angle(content, angle)
        if angle_end == -1:
            return False
        index = angle_end + 1
        while index < size and content[index].isspace():
            index += 1
        if index >= size or content[index] != "{":
            return False
        pairs = brace_pairs(content)
        closing = pairs.get(index)
        if closing is None:
            return False
        index = closing + 1
        while index < size and content[index].isspace():
            index += 1
        if index < size and content[index] == ";":
            index += 1


def parse_exceptions(text: str) -> tuple[dict[tuple[str, str], str], list[str]]:
    rows: dict[tuple[str, str], str] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) < 3:
            errors.append(f"module-namespace:{number}: expected header<TAB>namespace<TAB>reason")
            continue
        header = cells[0].strip()
        namespace = cells[1].strip()
        reason = cells[2].strip()
        if not reason:
            errors.append(f"module-namespace:{number}: exception for {header} needs a reason")
            continue
        if (header, namespace) in rows:
            errors.append(f"module-namespace:{number}: duplicate exception {header} {namespace}")
            continue
        rows[(header, namespace)] = reason
    if not header_seen:
        errors.append("module-namespace: missing the header/namespace/reason table header")
    return rows, errors


def scan(root: Path, exceptions: dict[tuple[str, str], str]) -> list[str]:
    base = root / "include" / "nexigen"
    errors: list[str] = []
    seen: set[tuple[str, str]] = set()
    for path in sorted(base.rglob("*.hpp")):
        relative = path.relative_to(root).as_posix()
        parts = path.relative_to(base).parts
        if len(parts) < 2:
            continue
        module = parts[0]
        expected = f"nexigen::{module}"
        text = path.read_text(encoding="utf-8", errors="ignore")
        masked = mask_literals(text)
        for namespace, opening, closing in namespace_blocks(text):
            if namespace == expected or namespace.startswith(expected + "::"):
                continue
            if namespace == "std":
                continue
            if namespace == "nexigen::core" and module != "core":
                if is_enum_traits_only(masked[opening + 1 : closing]):
                    continue
            key = (path.relative_to(base).as_posix(), namespace)
            if key in exceptions:
                seen.add(key)
                continue
            line = text.count("\n", 0, opening) + 1
            errors.append(f"{relative}:{line}: namespace {namespace} is not {expected} "
                          f"(add a reason to {DEFAULT_EXCEPTIONS} if it is intentional)")
    for header, namespace in sorted(set(exceptions) - seen):
        errors.append(f"stale exception, no such declaration: {header} {namespace}")
    return errors


def run(root: Path, exceptions_path: Path) -> int:
    if not exceptions_path.is_file():
        print(f"module-namespace: exceptions file not found: {exceptions_path}",
              file=sys.stderr)
        return 2
    exceptions, errors = parse_exceptions(exceptions_path.read_text(encoding="utf-8"))
    errors.extend(scan(root, exceptions))
    if errors:
        for message in errors:
            print(f"module-namespace: {message}")
        print(f"module-namespace: {len(errors)} violation(s)")
        return 1
    print(f"module-namespace: ok ({len(exceptions)} exception(s))")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        module = root / "include" / "nexigen" / "demo"
        module.mkdir(parents=True)
        header = module / "thing.hpp"
        exceptions = root / DEFAULT_EXCEPTIONS
        exceptions.parent.mkdir(parents=True)
        exceptions.write_text("# header\tnamespace\treason\n")
        header.write_text("namespace nexigen::demo {\n}\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: the module namespace should pass")
            return 1
        header.write_text("namespace nexigen::demo::detail {\n}\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: a sub-namespace should pass")
            return 1
        header.write_text("struct S {};\ntemplate <> struct std::formatter<S> {};\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: a formatter-only header should pass")
            return 1
        header.write_text("namespace nexigen::demo {\nnamespace detail {\n}\n}\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: a nested namespace should pass")
            return 1
        header.write_text(
            "namespace nexigen::demo {\nenum class E { A };\n}\n"
            "namespace nexigen::core {\ntemplate <> struct EnumTraits<nexigen::demo::E> {\n"
            "    static constexpr int entries = 1;\n};\n}\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: an EnumTraits block should pass")
            return 1
        header.write_text("namespace nexigen::core {\nstruct Helper {};\n}\n")
        if run(root, exceptions) == 0:
            print("module-namespace selftest: a non-EnumTraits core block should fail")
            return 1
        header.write_text("namespace nexigen::demo {\n}\nnamespace nexigen::other {\n}\n")
        if run(root, exceptions) == 0:
            print("module-namespace selftest: a later foreign namespace should fail")
            return 1
        exceptions.write_text("# header\tnamespace\treason\n"
                              "demo/thing.hpp\tnexigen::other\tforward declaration fixture\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: a listed exception should pass")
            return 1
        header.write_text("namespace nexigen::demo {\n}\n")
        if run(root, exceptions) == 0:
            print("module-namespace selftest: a stale exception should fail")
            return 1
        exceptions.write_text("# header\tnamespace\treason\n")
        header.write_text("// namespace nexigen::other\n/*\nnamespace nexigen::other {\n*/\n")
        if run(root, exceptions) != 0:
            print("module-namespace selftest: a comment should not count")
            return 1
        header.write_text("namespace nexigen::demo {\nconstexpr int n = 1'000;\n}\n"
                          "namespace nexigen::other {\n}\n")
        if run(root, exceptions) == 0:
            print("module-namespace selftest: a digit separator should not hide a namespace")
            return 1
    print("module-namespace selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--exceptions", default=DEFAULT_EXCEPTIONS)
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    root = Path(arguments.root)
    exceptions = Path(arguments.exceptions)
    if not exceptions.is_absolute():
        exceptions = root / exceptions
    return run(root, exceptions)


if __name__ == "__main__":
    sys.exit(main())
