#!/usr/bin/env python3
"""Keep the shared viewer layer the only home of a viewer-common file.

`tools/viewer-common/` owns the code every viewer shares (design D5 of the
`viewer-common` change). A viewer that carries a file with the same path
relative to its own root has re-forked that code, so the check fails unless the
pair is recorded in `cmake/viewer-duplication-exceptions.tsv` with a reason:

```
# viewer<TAB>path<TAB>reason
nexigen-canview<TAB>CMakeLists.txt<TAB>per-viewer build file
```

The rows are exact: a row for a pair that no longer collides fails as stale, so
the list only shrinks.

A viewer also must not reference a shared header that no longer exists: every
`nexigen/viewer/<file>` include is resolved against
`tools/viewer-common/include/`, and a miss is reported at the viewer line that
makes the reference.

Usage: check_viewer_duplication.py [--root DIR] [--exceptions PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_EXCEPTIONS = "cmake/viewer-duplication-exceptions.tsv"
HEADER = ["viewer", "path", "reason"]
COMMON = Path("tools") / "viewer-common"
SHARED_PREFIX = "nexigen/viewer/"
REFERENCE = re.compile(r"nexigen/viewer/([A-Za-z0-9_./-]+\.[A-Za-z0-9]+)")
TEXT_SUFFIXES = {".cpp", ".hpp", ".h", ".cc", ".txt", ".cmake", ".md"}
TEXT_NAMES = {"CMakeLists.txt"}


def viewer_roots(root: Path) -> list[Path]:
    return sorted(
        path
        for path in (root / "tools").glob("nexigen-*")
        if path.is_dir() and (path / "CMakeLists.txt").is_file()
    )


def relative_files(base: Path) -> set[str]:
    return {path.relative_to(base).as_posix() for path in base.rglob("*") if path.is_file()}


def is_text(path: Path) -> bool:
    return path.name in TEXT_NAMES or path.suffix in TEXT_SUFFIXES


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
            errors.append(f"viewer-duplication:{number}: expected viewer<TAB>path<TAB>reason")
            continue
        viewer, path, reason = (cell.strip() for cell in cells[:3])
        if not viewer or not path:
            errors.append(f"viewer-duplication:{number}: an exception needs a viewer and a path")
            continue
        if not reason:
            errors.append(f"viewer-duplication:{number}: exception for {path} needs a reason")
            continue
        if (viewer, path) in rows:
            errors.append(f"viewer-duplication:{number}: duplicate exception {viewer} {path}")
            continue
        rows[(viewer, path)] = reason
    if not header_seen:
        errors.append("viewer-duplication: missing the viewer/path/reason table header")
    return rows, errors


def scan(root: Path, exceptions: dict[tuple[str, str], str]) -> list[str]:
    errors: list[str] = []
    seen: set[tuple[str, str]] = set()
    common = root / COMMON
    if not common.is_dir():
        return [f"shared layer directory is missing: {COMMON.as_posix()}"]
    common_files = relative_files(common)
    include_root = common / "include"
    # The shared layer files its payload as include/nexigen/viewer/<name>.hpp
    # and src/<name>.cpp, while a viewer keeps helpers in ui/ or model/. The
    # canonical path therefore differs, so the same basename is the signal that
    # a viewer re-forked a shared file (spec scenario "A copied file fails the
    # check": a viewer's ui/theme.cpp against the layer's src/theme.cpp).
    payload: dict[str, str] = {}
    for relative in sorted(common_files):
        if relative.startswith("include/") or relative.startswith("src/"):
            payload.setdefault(Path(relative).name, relative)
    viewers = viewer_roots(root)
    if not viewers:
        return ["no viewer directory found under tools/ (expected tools/nexigen-*)"]
    known_viewers = {path.name for path in viewers}
    for viewer in viewers:
        for path in sorted(relative_files(viewer)):
            shared_path = path if path in common_files else payload.get(Path(path).name)
            if shared_path is None:
                continue
            key = (viewer.name, path)
            if key in exceptions:
                seen.add(key)
                continue
            errors.append(
                f"{viewer.relative_to(root).as_posix()}/{path}: duplicates "
                f"{COMMON.as_posix()}/{shared_path} "
                f"(move it to the shared layer or record a reason in {DEFAULT_EXCEPTIONS})")
        for source in sorted(viewer.rglob("*")):
            if not source.is_file() or not is_text(source):
                continue
            text = source.read_text(encoding="utf-8", errors="ignore")
            for number, line in enumerate(text.splitlines(), start=1):
                for match in REFERENCE.finditer(line):
                    relative = match.group(1)
                    if not (include_root / SHARED_PREFIX / relative).is_file():
                        errors.append(
                            f"{source.relative_to(root).as_posix()}:{number}: "
                            f"references missing shared header {SHARED_PREFIX}{relative}")
    for viewer, path in sorted(set(exceptions) - seen):
        if viewer not in known_viewers:
            errors.append(f"exception names an unknown viewer: {viewer}")
        else:
            errors.append(f"stale exception, no such collision: {viewer} {path}")
    return errors


def run(root: Path, exceptions_path: Path) -> int:
    if not exceptions_path.is_file():
        print(f"viewer-duplication: exceptions file not found: {exceptions_path}",
              file=sys.stderr)
        return 2
    exceptions, errors = parse_exceptions(exceptions_path.read_text(encoding="utf-8"))
    errors.extend(scan(root, exceptions))
    if errors:
        for message in errors:
            print(f"viewer-duplication: {message}")
        print(f"viewer-duplication: {len(errors)} violation(s)")
        return 1
    print(f"viewer-duplication: ok ({len(exceptions)} exception(s))")
    return 0


def write_tree(root: Path, files: dict[str, str]) -> None:
    for relative, content in files.items():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")


def self_test() -> int:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        exceptions = root / DEFAULT_EXCEPTIONS
        write_tree(
            root,
            {
                "tools/viewer-common/CMakeLists.txt": "add_library(common)\n",
                "tools/viewer-common/include/nexigen/viewer/theme.hpp": "#pragma once\n",
                "tools/viewer-common/src/theme.cpp": "void f() {}\n",
                "tools/nexigen-canview/CMakeLists.txt": "add_executable(a)\n",
                "tools/nexigen-canview/ui/window.cpp": '#include <nexigen/viewer/theme.hpp>\n',
                "tools/nexigen-logview/CMakeLists.txt": "add_executable(b)\n",
                "tools/nexigen-logview/ui/window.cpp": "int main() {}\n",
                DEFAULT_EXCEPTIONS: "# viewer\tpath\treason\n"
                "nexigen-canview\tCMakeLists.txt\tper-viewer build file\n"
                "nexigen-logview\tCMakeLists.txt\tper-viewer build file\n",
            },
        )
        if run(root, exceptions) != 0:
            print("viewer-duplication selftest: the migrated tree should pass")
            return 1

        copy = root / "tools/nexigen-logview/ui/theme.cpp"
        copy.parent.mkdir(parents=True, exist_ok=True)
        copy.write_text("void f() {}\n", encoding="utf-8")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: a copied file should fail")
            return 1
        copy.unlink()

        stale = exceptions.read_text(encoding="utf-8") + \
            "nexigen-logview\tui/theme.cpp\tcopy fixture\n"
        exceptions.write_text(stale, encoding="utf-8")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: a stale exception should fail")
            return 1

        copy.write_text("void f() {}\n", encoding="utf-8")
        if run(root, exceptions) != 0:
            print("viewer-duplication selftest: a recorded exception should pass")
            return 1
        copy.unlink()

        exceptions.write_text("# viewer\tpath\treason\n"
                              "nexigen-canview\tCMakeLists.txt\t\n"
                              "nexigen-logview\tCMakeLists.txt\tper-viewer build file\n",
                              encoding="utf-8")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: an exception without a reason should fail")
            return 1

        exceptions.write_text("# viewer\tpath\treason\n"
                              "nexigen-canview\tCMakeLists.txt\tper-viewer build file\n"
                              "nexigen-logview\tCMakeLists.txt\tper-viewer build file\n"
                              "nexigen-nosuch\tCMakeLists.txt\tunknown viewer\n",
                              encoding="utf-8")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: an unknown viewer should fail")
            return 1

        exceptions.write_text("# viewer\tpath\treason\n"
                              "nexigen-canview\tCMakeLists.txt\tper-viewer build file\n"
                              "nexigen-logview\tCMakeLists.txt\tper-viewer build file\n",
                              encoding="utf-8")
        reference = root / "tools/nexigen-canview/ui/window.cpp"
        reference.write_text('#include <nexigen/viewer/gone.hpp>\n', encoding="utf-8")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: a missing shared header should fail")
            return 1
        reference.write_text('#include <nexigen/viewer/theme.hpp>\n', encoding="utf-8")
        if run(root, exceptions) != 0:
            print("viewer-duplication selftest: a resolved shared header should pass")
            return 1

        (root / "tools/viewer-common").rename(root / "tools/viewer-gone")
        if run(root, exceptions) == 0:
            print("viewer-duplication selftest: a missing shared layer should fail")
            return 1
    print("viewer-duplication selftest: ok")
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
