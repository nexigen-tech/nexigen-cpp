#!/usr/bin/env python3
"""Run the canonical eight-cell nexigen test matrix sequentially.

The manifest (`quality/test-matrix.tsv`) is the single definition of the
Debug/Release/TSan/ASan x COM/COM-free matrix. Every cell is configured,
built and tested with one blocking subprocess at a time; the runner never
launches background jobs, retries or filters tests.

Usage
-----
  run_test_matrix.py [--root DIR] [--manifest PATH] [--build-root DIR]
                     [-j N] [--summary PATH] [--dry-run] [--keep-going]
                     [--list] [--self-test] [--progress-interval SECONDS]
"""

from __future__ import annotations

import argparse
import math
import os
import re
import shlex
import subprocess
import sys
import tempfile
import time
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

HEADER = "# config\tcom\tbuild_type\tcmake_args\tctest_env"
SUMMARY_HEADER = (
    "# config\tcom\tbuild_type\tconfigure\tbuild\tctest\t"
    "tests_total\ttests_passed\ttests_failed\ttests_skipped\twall_s\tresult"
)
ASAN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:abort_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1:print_summary=1",
}
DEFAULT_PROGRESS_INTERVAL = 10.0

# (config, com, build_type, required cmake args, required ctest env)
REQUIRED_CELLS: list[tuple[str, str, str, tuple[str, ...], dict[str, str]]] = [
    ("debug-nocom", "OFF", "Debug", ("-DNEXIGEN_ENABLE_FAULT_INJECTION=ON",), {}),
    ("debug-com", "ON", "Debug", ("-DNEXIGEN_ENABLE_FAULT_INJECTION=ON",), {}),
    ("release-nocom", "OFF", "Release",
     ("-DNEXIGEN_NATIVE_ARCH=ON", "-DNEXIGEN_STRICT_LATENCY_TESTS=ON"), {}),
    ("release-com", "ON", "Release",
     ("-DNEXIGEN_NATIVE_ARCH=ON", "-DNEXIGEN_STRICT_LATENCY_TESTS=ON"), {}),
    ("tsan-nocom", "OFF", "RelWithDebInfo", ("-DNEXIGEN_ENABLE_TSAN=ON",), {}),
    ("tsan-com", "ON", "RelWithDebInfo", ("-DNEXIGEN_ENABLE_TSAN=ON",), {}),
    ("asan-nocom", "OFF", "Debug", ("-DNEXIGEN_ENABLE_ASAN=ON",), ASAN_ENV),
    ("asan-com", "ON", "Debug", ("-DNEXIGEN_ENABLE_ASAN=ON",), ASAN_ENV),
]


@dataclass(frozen=True)
class Cell:
    config: str
    com: str
    build_type: str
    cmake_args: tuple[str, ...]
    ctest_env: dict[str, str]

    def env_text(self) -> str:
        if not self.ctest_env:
            return "-"
        return ";".join(f"{key}={value}" for key, value in self.ctest_env.items())


class ManifestError(ValueError):
    """Raised when the matrix manifest is missing or violates the contract."""


def canonical_manifest_text() -> str:
    lines = [HEADER]
    for config, com, build_type, args, env in REQUIRED_CELLS:
        env_text = (
            "-" if not env
            else ";".join(f"{key}={value}" for key, value in env.items())
        )
        lines.append(
            "\t".join([config, com, build_type, " ".join(args), env_text]))
    return "\n".join(lines) + "\n"


def _parse_env(text: str, config: str) -> dict[str, str]:
    if text == "-":
        return {}
    if text == "":
        raise ManifestError(f"cell {config}: ctest_env is empty (use '-' for none)")
    env: dict[str, str] = {}
    for pair in text.split(";"):
        if not pair or "=" not in pair:
            raise ManifestError(
                f"cell {config}: malformed ctest_env entry {pair!r}")
        key, value = pair.split("=", 1)
        if not key or not value:
            raise ManifestError(
                f"cell {config}: malformed ctest_env entry {pair!r}")
        if key in env:
            raise ManifestError(
                f"cell {config}: duplicate ctest_env key {key!r}")
        env[key] = value
    return env


def parse_manifest(text: str) -> list[Cell]:
    """Parse and validate the strict five-column matrix manifest."""
    lines = text.splitlines()
    if not lines:
        raise ManifestError("manifest is empty; missing header")
    if lines[0] != HEADER:
        raise ManifestError(
            f"manifest header must be exactly {HEADER!r}, got {lines[0]!r}")
    cells: list[Cell] = []
    seen: set[str] = set()
    for number, raw in enumerate(lines[1:], start=2):
        if raw == "":
            continue
        if raw.startswith("#"):
            raise ManifestError(f"manifest line {number}: unexpected comment")
        fields = raw.split("\t")
        if len(fields) != 5:
            raise ManifestError(
                f"manifest line {number}: expected 5 tab-separated fields, "
                f"got {len(fields)}")
        config, com, build_type, cmake_args_text, ctest_env_text = fields
        if not config:
            raise ManifestError(f"manifest line {number}: empty config name")
        if config in seen:
            raise ManifestError(f"manifest line {number}: duplicate cell {config}")
        seen.add(config)
        if com not in ("ON", "OFF"):
            raise ManifestError(
                f"cell {config}: com must be ON or OFF, got {com!r}")
        if not build_type:
            raise ManifestError(f"cell {config}: build_type is empty")
        if cmake_args_text == "-" or not cmake_args_text.strip():
            cmake_args: tuple[str, ...] = ()
        else:
            cmake_args = tuple(cmake_args_text.split())
        ctest_env = _parse_env(ctest_env_text, config)
        cells.append(Cell(config, com, build_type, cmake_args, ctest_env))

    required_order = [row[0] for row in REQUIRED_CELLS]
    present = [cell.config for cell in cells]
    for cell in cells:
        if cell.config not in required_order:
            raise ManifestError(
                f"cell {cell.config}: unknown cell name (required: "
                f"{', '.join(required_order)})")
    for name in required_order:
        if name not in seen:
            raise ManifestError(f"cell {name}: missing required cell")
    if present != required_order:
        raise ManifestError(
            "manifest rows are not in the required order: "
            f"expected {required_order}, got {present}")

    by_name = {cell.config: cell for cell in cells}
    for name, com, build_type, args, env in REQUIRED_CELLS:
        cell = by_name[name]
        if cell.com != com:
            raise ManifestError(
                f"cell {name}: com must be {com}, got {cell.com}")
        if cell.build_type != build_type:
            raise ManifestError(
                f"cell {name}: build_type must be {build_type}, "
                f"got {cell.build_type}")
        if cell.cmake_args != args:
            raise ManifestError(
                f"cell {name}: cmake_args must be {' '.join(args)!r}, "
                f"got {' '.join(cell.cmake_args)!r}")
        if cell.ctest_env != env:
            expected = "-" if not env else ";".join(
                f"{key}={value}" for key, value in env.items())
            raise ManifestError(
                f"cell {name}: ctest_env must be {expected!r}, "
                f"got {cell.env_text()!r}")
    return cells


def load_manifest(path: Path) -> list[Cell]:
    if not path.is_file():
        raise ManifestError(f"manifest not found: {path}")
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise ManifestError(f"cannot read manifest {path}: {error}") from error
    return parse_manifest(text)


def configure_command(cell: Cell, root: Path, build_dir: Path,
                      iceoryx_source: str | None) -> list[str]:
    command = [
        "cmake", "-S", str(root), "-B", str(build_dir), "-G", "Ninja",
        f"-DCMAKE_BUILD_TYPE={cell.build_type}",
        f"-DNEXIGEN_ENABLE_COM={cell.com}",
        "-DNEXIGEN_BUILD_TESTS=ON",
        "-DNEXIGEN_BUILD_TOOLS=ON",
        "-DNEXIGEN_BUILD_EXAMPLES=ON",
        *cell.cmake_args,
    ]
    if iceoryx_source and cell.com == "ON":
        command.append(
            f"-DFETCHCONTENT_SOURCE_DIR_ICEORYX2={iceoryx_source}")
    return command


def build_command(build_dir: Path, jobs: int) -> list[str]:
    return ["cmake", "--build", str(build_dir), "-j", str(jobs)]


def ctest_command(build_dir: Path, jobs: int) -> list[str]:
    return [
        "ctest", "--test-dir", str(build_dir), "-j", str(jobs),
        "--output-on-failure",
    ]


@dataclass
class CtestParse:
    valid: bool
    total: int | None = None
    passed: int | None = None
    failed: int | None = None
    skipped: int | None = None
    skipped_names: tuple[str, ...] = ()
    error: str = ""


def parse_ctest_output(text: str) -> CtestParse:
    """Parse CTest's summary and skipped section; a zero-test run is invalid."""
    summary = re.search(
        r"(\d+)%\s+tests\s+passed,\s*(\d+)\s+tests\s+failed\s+out\s+of\s+(\d+)",
        text,
    )
    if summary is None:
        return CtestParse(False, error="missing CTest summary line")
    failed = int(summary.group(2))
    total = int(summary.group(3))
    if total <= 0:
        return CtestParse(
            False, total=total, passed=0, failed=failed, skipped=0,
            error=f"zero tests ran (tests failed out of {total})",
        )
    skipped_names: set[str] = set()
    per_test = re.compile(
        r"Test\s+#\d+:\s+(\S+).*?\*\*\*(?:Skipped|Disabled|Not Run)")
    for match in per_test.finditer(text):
        skipped_names.add(match.group(1))
    listed = re.compile(
        r"^\s*\d+\s+-\s+(.+?)\s+\((?:Skipped|Disabled|Not Run)\)\s*$",
        re.MULTILINE,
    )
    for match in listed.finditer(text):
        skipped_names.add(match.group(1).strip())
    skipped = len(skipped_names)
    passed = total - failed - skipped
    if passed < 0:
        return CtestParse(
            False, total=total, passed=0, failed=failed,
            skipped=skipped, skipped_names=tuple(sorted(skipped_names)),
            error=(f"inconsistent CTest counts: total={total} "
                   f"failed={failed} skipped={skipped}"),
        )
    valid = failed == 0 and passed > 0
    error = ""
    if failed != 0:
        error = f"{failed} test(s) failed out of {total}"
    elif passed == 0:
        error = "no tests passed (all tests skipped)"
    return CtestParse(
        valid, total=total, passed=passed, failed=failed, skipped=skipped,
        skipped_names=tuple(sorted(skipped_names)), error=error,
    )


class MatrixProgress:
    """Flushed live console progress for a sequential matrix run."""

    def __init__(self, root: Path, interval: float) -> None:
        self._root = root
        self.interval = interval

    @staticmethod
    def _emit(text: str) -> None:
        print(text, flush=True)

    def matrix_started(self, count: int, jobs: int) -> None:
        self._emit(
            f"== test matrix: {count} cell(s), -j {jobs}, sequential ==")

    def cell_started(self, index: int, count: int, cell: Cell) -> None:
        self._emit(
            f"== [{index}/{count}] {cell.config} "
            f"(COM={cell.com}, {cell.build_type}) ==")

    def _log_label(self, log_path: Path) -> str:
        try:
            return str(log_path.relative_to(self._root))
        except ValueError:
            return str(log_path)

    def step_started(self, index: int, count: int, cell: Cell, step: str,
                     log_path: Path) -> None:
        self._emit(
            f"  [{index}/{count} {cell.config}] {step} started "
            f"(log: {self._log_label(log_path)})")

    def step_tick(self, index: int, count: int, cell: Cell, step: str,
                  elapsed: float) -> None:
        self._emit(
            f"  [{index}/{count} {cell.config}] {step} still running "
            f"({elapsed:.0f}s)")

    def step_finished(self, index: int, count: int, cell: Cell, step: str,
                      status: str, rc: int, elapsed: float) -> None:
        detail = (
            f"{step} PASS ({elapsed:.1f}s)" if status == "PASS"
            else f"{step} FAIL rc={rc} ({elapsed:.1f}s)")
        self._emit(f"  [{index}/{count} {cell.config}] {detail}")


def _run_step(
    command: list[str],
    log_path: Path,
    root: Path,
    env: dict[str, str] | None = None,
    heartbeat: Callable[[float], None] | None = None,
    progress_interval: float = DEFAULT_PROGRESS_INTERVAL,
) -> tuple[int, float]:
    start = time.monotonic()
    process_env = os.environ.copy()
    if env:
        process_env.update(env)
    with log_path.open("wb") as log:
        process = subprocess.Popen(
            command,
            cwd=str(root),
            env=process_env,
            stdout=log,
            stderr=subprocess.STDOUT,
        )
        try:
            while True:
                try:
                    returncode = process.wait(timeout=progress_interval)
                    break
                except subprocess.TimeoutExpired:
                    if heartbeat is not None:
                        heartbeat(time.monotonic() - start)
        except BaseException:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
            raise
    return returncode, time.monotonic() - start


def _cell_summary_prefix(cell: Cell, statuses: list[str]) -> list[str]:
    return [cell.config, cell.com, cell.build_type, *statuses]


def _summary_line(fields: list[str]) -> str:
    return "\t".join(fields)


def run_cell(cell: Cell, root: Path, build_root: Path, jobs: int,
             iceoryx_source: str | None,
             progress: MatrixProgress | None = None,
             index: int = 1, count: int = 1) -> dict[str, object]:
    build_dir = build_root / cell.config
    build_dir.mkdir(parents=True, exist_ok=True)
    configure_log = build_dir / "matrix-configure.log"
    build_log = build_dir / "matrix-build.log"
    ctest_log = build_dir / "matrix-ctest.log"
    for log in (configure_log, build_log, ctest_log):
        try:
            log.unlink()
        except FileNotFoundError:
            pass

    cell_start = time.monotonic()
    result: dict[str, object] = {
        "configure": "NOT RUN",
        "build": "NOT RUN",
        "ctest": "NOT RUN",
        "tests_total": None,
        "tests_passed": None,
        "tests_failed": None,
        "tests_skipped": None,
        "skipped_names": (),
        "error": "",
        "logs": {
            "configure": configure_log,
            "build": build_log,
            "ctest": ctest_log,
        },
        "step_wall_s": {},
    }

    def execute_step(step: str, command: list[str], log_path: Path,
                     env: dict[str, str] | None = None) -> tuple[int, float]:
        if progress is not None:
            progress.step_started(index, count, cell, step, log_path)
        heartbeat = (
            (lambda elapsed: progress.step_tick(
                index, count, cell, step, elapsed))
            if progress is not None else None
        )
        rc, seconds = _run_step(
            command,
            log_path,
            root,
            env=env,
            heartbeat=heartbeat,
            progress_interval=(
                progress.interval if progress is not None
                else DEFAULT_PROGRESS_INTERVAL),
        )
        if progress is not None:
            progress.step_finished(
                index, count, cell, step,
                "PASS" if rc == 0 else "FAIL", rc, seconds)
        return rc, seconds

    configure = configure_command(cell, root, build_dir, iceoryx_source)
    rc, seconds = execute_step("configure", configure, configure_log)
    result["step_wall_s"]["configure"] = seconds
    if rc == 0:
        result["configure"] = "PASS"
    else:
        result["configure"] = "FAIL"
        result["error"] = f"configure failed (rc={rc})"
        result["wall_s"] = int(round(time.monotonic() - cell_start))
        return result

    build = build_command(build_dir, jobs)
    rc, seconds = execute_step("build", build, build_log)
    result["step_wall_s"]["build"] = seconds
    if rc == 0:
        result["build"] = "PASS"
    else:
        result["build"] = "FAIL"
        result["error"] = f"build failed (rc={rc})"
        result["wall_s"] = int(round(time.monotonic() - cell_start))
        return result

    ctest = ctest_command(build_dir, jobs)
    rc, seconds = execute_step(
        "ctest", ctest, ctest_log, env=cell.ctest_env)
    result["step_wall_s"]["ctest"] = seconds
    if rc == 0:
        result["ctest"] = "PASS"
    else:
        result["ctest"] = "FAIL"
        result["error"] = f"ctest failed (rc={rc})"

    try:
        ctest_text = ctest_log.read_text(encoding="utf-8", errors="replace")
    except OSError as error:
        ctest_text = ""
        if not result["error"]:
            result["error"] = f"cannot read ctest log: {error}"
    parsed = parse_ctest_output(ctest_text) if ctest_text else CtestParse(
        False, error="missing CTest summary line")
    if parsed.total is not None:
        result["tests_total"] = parsed.total
    if parsed.passed is not None:
        result["tests_passed"] = parsed.passed
    if parsed.failed is not None:
        result["tests_failed"] = parsed.failed
    if parsed.skipped is not None:
        result["tests_skipped"] = parsed.skipped
    result["skipped_names"] = parsed.skipped_names
    if not parsed.valid and not result["error"]:
        result["error"] = parsed.error or "invalid CTest summary"
    result["wall_s"] = int(round(time.monotonic() - cell_start))
    return result


def _format_value(value: object) -> str:
    return "-" if value is None else str(value)


def summary_fields(cell: Cell, statuses: tuple[str, str, str],
                   result: dict[str, object] | None) -> list[str]:
    if result is None:
        return _cell_summary_prefix(cell, list(statuses)) + [
            "-", "-", "-", "-", "-", "NOT RUN",
        ]
    steps = [
        str(result["configure"]),
        str(result["build"]),
        str(result["ctest"]),
    ]
    passed_cell = (
        steps == ["PASS", "PASS", "PASS"]
        and result["tests_total"] is not None
        and result["tests_failed"] == 0
        and result["tests_passed"] not in (None, 0)
        and not result.get("error")
    )
    return _cell_summary_prefix(cell, steps) + [
        _format_value(result["tests_total"]),
        _format_value(result["tests_passed"]),
        _format_value(result["tests_failed"]),
        _format_value(result["tests_skipped"]),
        _format_value(result["wall_s"]),
        "PASS" if passed_cell else "FAIL",
    ]


def _print_cell_result(cell: Cell, fields: list[str],
                       result: dict[str, object] | None,
                       root: Path) -> None:
    if result is None:
        print(f"  NOT RUN {cell.config}", flush=True)
        return
    print(f"  configure={fields[3]} build={fields[4]} ctest={fields[5]} "
          f"total={fields[6]} passed={fields[7]} failed={fields[8]} "
          f"skipped={fields[9]} wall_s={fields[10]} result={fields[11]}")
    step_wall = result.get("step_wall_s") or {}
    if step_wall:
        print("  step wall_s: " + " ".join(
            f"{step}={step_wall[step]:.1f}" for step in
            ("configure", "build", "ctest") if step in step_wall))
    skipped_names = result.get("skipped_names") or ()
    if skipped_names:
        print(f"  skipped tests: {', '.join(skipped_names)}")
    if fields[11] == "PASS":
        print(f"  PASS {cell.config}")
    else:
        error = result.get("error") or "matrix contract failed"
        print(f"  FAIL {cell.config}: {error}")
        logs = result["logs"]
        for step in ("configure", "build", "ctest"):
            log = logs[step]
            print(f"  log {step}: {Path(log).relative_to(root) if Path(log).is_relative_to(root) else log}")


def execute_matrix(cells: list[Cell], root: Path, build_root: Path,
                   summary_path: Path, jobs: int, keep_going: bool,
                   iceoryx_source: str | None,
                   progress_interval: float = DEFAULT_PROGRESS_INTERVAL) -> int:
    progress = MatrixProgress(root, progress_interval)
    progress.matrix_started(len(cells), jobs)
    summary_rows: list[list[str]] = []
    any_failure = False
    stop = False
    for index, cell in enumerate(cells, start=1):
        progress.cell_started(index, len(cells), cell)
        if stop:
            fields = summary_fields(cell, ("NOT RUN", "NOT RUN", "NOT RUN"), None)
            summary_rows.append(fields)
            _print_cell_result(cell, fields, None, root)
            continue
        result = run_cell(
            cell, root, build_root, jobs, iceoryx_source,
            progress=progress, index=index, count=len(cells))
        fields = summary_fields(
            cell,
            (str(result["configure"]), str(result["build"]),
             str(result["ctest"])),
            result,
        )
        summary_rows.append(fields)
        _print_cell_result(cell, fields, result, root)
        if fields[11] != "PASS":
            any_failure = True
            if not keep_going:
                stop = True

    summary_lines = [SUMMARY_HEADER, *(_summary_line(row) for row in summary_rows)]
    summary_text = "\n".join(summary_lines) + "\n"
    summary_path.parent.mkdir(parents=True, exist_ok=True)
    summary_path.write_text(summary_text, encoding="utf-8")
    print("== summary ==")
    print(summary_text, end="")
    return 1 if any_failure else 0


def print_dry_run(cells: list[Cell], root: Path, build_root: Path, jobs: int,
                  iceoryx_source: str | None) -> int:
    for cell in cells:
        build_dir = build_root / cell.config
        configure = configure_command(cell, root, build_dir, iceoryx_source)
        build = build_command(build_dir, jobs)
        ctest = ctest_command(build_dir, jobs)
        env_text = cell.env_text()
        print(f"[{cell.config}] com={cell.com} build_type={cell.build_type}")
        print(f"  cwd: {root}")
        print(f"  env: {env_text}")
        print(f"  configure: {shlex.join(configure)}")
        print(f"  build: {shlex.join(build)}")
        print(f"  ctest: {shlex.join(ctest)}")
    return 0


def print_list(cells: list[Cell]) -> int:
    for cell in cells:
        print("\t".join([
            cell.config, cell.com, cell.build_type,
            " ".join(cell.cmake_args) if cell.cmake_args else "-",
            cell.env_text(),
        ]))
    return 0


def self_test() -> int:
    failures: list[str] = []

    def expect_error(label: str, text: str, needle: str) -> None:
        try:
            parse_manifest(text)
        except ManifestError as error:
            if needle not in str(error):
                failures.append(
                    f"{label}: expected error containing {needle!r}, "
                    f"got {error}")
        else:
            failures.append(f"{label}: expected a manifest error")

    try:
        canonical = canonical_manifest_text()
        cells = parse_manifest(canonical)
        if [cell.config for cell in cells] != [row[0] for row in REQUIRED_CELLS]:
            failures.append("canonical manifest did not parse into eight cells")

        expect_error("bad header", canonical.replace(HEADER, "# config\tcom", 1),
                     "header")
        wrong_fields = canonical.replace(
            "debug-nocom\tOFF\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON\t-",
            "debug-nocom\tOFF\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON",
            1,
        )
        expect_error("bad field count", wrong_fields, "5 tab-separated")
        duplicate = canonical + canonical.splitlines()[1] + "\n"
        expect_error("duplicate cell", duplicate, "duplicate")
        missing = "\n".join(
            line for line in canonical.splitlines()
            if not line.startswith("asan-com\t")
        ) + "\n"
        expect_error("missing cell", missing, "missing required cell")
        unknown = canonical.replace("debug-nocom\t", "debug-unknown\t", 1)
        expect_error("unknown cell", unknown, "unknown cell")
        wrong_order = "\n".join(
            [canonical.splitlines()[0], canonical.splitlines()[2],
             canonical.splitlines()[1], *canonical.splitlines()[3:]]
        ) + "\n"
        expect_error("wrong order", wrong_order, "order")
        bad_com = canonical.replace("debug-nocom\tOFF\t", "debug-nocom\tON\t", 1)
        expect_error("wrong com", bad_com, "com must be OFF")
        bad_type = canonical.replace(
            "debug-nocom\tOFF\tDebug\t", "debug-nocom\tOFF\tRelease\t", 1)
        expect_error("wrong build type", bad_type, "build_type")
        bad_args = canonical.replace(
            "debug-com\tON\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON\t-",
            "debug-com\tON\tDebug\t-DNEXIGEN_ENABLE_ASAN=ON\t-", 1)
        expect_error("wrong cmake args", bad_args, "cmake_args")
        bad_env = canonical.replace(
            "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;"
            "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1",
            "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1", 1)
        expect_error("wrong env", bad_env, "ctest_env")
        bad_env_syntax = canonical.replace(
            "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;"
            "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1",
            "ASAN_OPTIONS", 1)
        expect_error("malformed env", bad_env_syntax, "ctest_env")
        extra_row = canonical + (
            "extra\tOFF\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON\t-\n")
        expect_error("extra cell", extra_row, "unknown cell")

        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "test-matrix.tsv"
            path.write_text(canonical, encoding="utf-8")
            if load_manifest(path) != cells:
                failures.append("load_manifest did not round-trip")

        good = parse_ctest_output(
            "100% tests passed, 0 tests failed out of 3\n"
            " 1/3 Test #1: a ... Passed 0.01 sec\n"
            " 3/3 Test #3: c ...***Skipped 0.01 sec\n")
        if not (good.valid and good.total == 3 and good.passed == 2
                and good.failed == 0 and good.skipped == 1
                and good.skipped_names == ("c",)):
            failures.append(f"ctest parse success mismatch: {good}")
        zero = parse_ctest_output("100% tests passed, 0 tests failed out of 0\n")
        if zero.valid:
            failures.append("zero-test ctest output must be invalid")
        missing_summary = parse_ctest_output("1/1 Test #1: a ... Passed\n")
        if missing_summary.valid:
            failures.append("missing ctest summary must be invalid")
        failed = parse_ctest_output(
            "66% tests passed, 1 tests failed out of 3\n")
        if failed.valid or failed.failed != 1:
            failures.append("failed ctest output must be invalid")
    except Exception as error:  # pragma: no cover - defensive self-test guard
        failures.append(f"self-test raised: {error}")

    if failures:
        for failure in failures:
            print(f"self-test FAIL: {failure}")
        return 1
    print("self-test: OK")
    return 0


def _positive_jobs(text: str) -> int:
    try:
        value = int(text)
    except ValueError as error:
        raise argparse.ArgumentTypeError(
            f"jobs must be a positive integer, got {text!r}") from error
    if value <= 0:
        raise argparse.ArgumentTypeError(
            f"jobs must be a positive integer, got {text!r}")
    return value


def _positive_seconds(text: str) -> float:
    try:
        value = float(text)
    except ValueError as error:
        raise argparse.ArgumentTypeError(
            "progress interval must be a positive number, "
            f"got {text!r}") from error
    if not math.isfinite(value) or value <= 0:
        raise argparse.ArgumentTypeError(
            f"progress interval must be a positive number, got {text!r}")
    return value


def build_parser() -> argparse.ArgumentParser:
    default_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(
        description="Run the canonical nexigen test matrix sequentially.")
    parser.add_argument("--root", type=Path, default=default_root,
                        help="repository root (default: %(default)s)")
    parser.add_argument("--manifest", type=Path, default=None,
                        help="matrix manifest (default: <root>/quality/test-matrix.tsv)")
    parser.add_argument("--build-root", type=Path, default=None,
                        help="build tree root (default: <root>/build-matrix)")
    parser.add_argument("-j", "--jobs", type=_positive_jobs, default=64,
                        help="parallel jobs per cell (default: 64)")
    parser.add_argument("--summary", type=Path, default=None,
                        help="summary TSV (default: <build-root>/test-matrix-summary.tsv)")
    parser.add_argument("--progress-interval", type=_positive_seconds,
                        default=DEFAULT_PROGRESS_INTERVAL, metavar="SECONDS",
                        help="seconds between live progress updates "
                             "(default: %(default)s)")
    parser.add_argument("--dry-run", action="store_true",
                        help="print commands without running or creating files")
    parser.add_argument("--keep-going", action="store_true",
                        help="run remaining cells after a failing cell")
    parser.add_argument("--list", action="store_true",
                        help="print manifest rows and exit")
    parser.add_argument("--self-test", action="store_true",
                        help="run manifest/parser self-tests and exit")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.self_test:
        return self_test()
    root = args.root.resolve()
    manifest = args.manifest if args.manifest is not None else (
        root / "quality" / "test-matrix.tsv")
    build_root = args.build_root if args.build_root is not None else (
        root / "build-matrix")
    summary = args.summary if args.summary is not None else (
        build_root / "test-matrix-summary.tsv")
    try:
        cells = load_manifest(manifest)
    except ManifestError as error:
        print(f"test-matrix: {error}", file=sys.stderr)
        return 2
    if args.list:
        return print_list(cells)
    iceoryx_source = os.environ.get("NEXIGEN_ICEORYX2_SOURCE_DIR") or None
    if args.dry_run:
        return print_dry_run(cells, root, build_root, args.jobs, iceoryx_source)
    return execute_matrix(
        cells, root, build_root, summary, args.jobs, args.keep_going,
        iceoryx_source, args.progress_interval)


if __name__ == "__main__":
    sys.exit(main())
