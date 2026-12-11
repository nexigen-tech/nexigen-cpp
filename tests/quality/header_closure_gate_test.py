#!/usr/bin/env python3
"""Self-test for `cmake/check_header_closure.py`."""

from __future__ import annotations

import io
import tempfile
from contextlib import redirect_stdout
from pathlib import Path

import importlib.util

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location(
    "nexigen_check_header_closure", HERE.parent.parent / "cmake" / "check_header_closure.py")
assert SPEC is not None and SPEC.loader is not None
closure = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(closure)


def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def run_case(root: Path, budget: Path) -> tuple[int, str]:
    buffer = io.StringIO()
    with redirect_stdout(buffer):
        code = closure.run(root, budget, report=False)
    return code, buffer.getvalue()


def main() -> int:
    failures: list[str] = []
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        base = root / "include" / "nexigen"
        write(base / "facade.hpp", "#pragma once\n#include <nexigen/a.hpp>\n")
        write(base / "a.hpp", "#pragma once\n#include <nexigen/b.hpp>\n")
        write(base / "b.hpp", "#pragma once\n")
        budget = root / "budget.tsv"
        write(budget, "# header\tbudget\tnote\nfacade.hpp\t2\tok\n")

        code, output = run_case(root, budget)
        if code != 0:
            failures.append(f"within budget should pass, got {code}: {output}")

        write(budget, "# header\tbudget\tnote\nfacade.hpp\t1\ttoo small\n")
        code, output = run_case(root, budget)
        if code == 0 or "exceeds budget" not in output:
            failures.append(f"over budget should fail, got {code}: {output}")

        write(budget, "# header\tbudget\tnote\nmissing.hpp\t2\tstale\n")
        code, output = run_case(root, budget)
        if code == 0 or "stale entry" not in output:
            failures.append(f"stale entry should fail, got {code}: {output}")

        write(budget, "facade.hpp\t2\tmissing header\n")
        code, output = run_case(root, budget)
        if code == 0 or "missing the header/budget/note header" not in output:
            failures.append(f"missing table header should fail, got {code}: {output}")

        write(budget, "# header\tbudget\tnote\nfacade.hpp\t2\tok\n")
        buffer = io.StringIO()
        with redirect_stdout(buffer):
            code = closure.run(root, budget, report=True)
        if code != 0 or "facade.hpp\t2\t2" not in buffer.getvalue():
            failures.append(f"report should print the count, got {code}: {buffer.getvalue()}")

    if failures:
        for failure in failures:
            print(f"header-closure selftest: {failure}")
        return 1
    print("header-closure selftest: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
