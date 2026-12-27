#!/usr/bin/env python3
"""Bounded-parallel static quality gate runner (ADR 0080).

Runs the same independent static gates, in the same commands and thresholds,
with a bounded worker pool. Output is reported in fixed manifest order so the
first failing gate in manifest order decides the verdict. A cheap high-signal
gate (`check_architecture_docs`) is first so stale active-change facts fail
fast; later gates that can no longer affect the verdict are cancelled.

Usage:
    quality_gate_runner.py [--root DIR] [--jobs N]
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

# Keep the existing gate set/commands from scripts/run-quality-gates.sh and add
# the compiler-free scheduling policy gate (ADR 0080).
GATE_NAMES = (
    "check_complexity",
    "check_naming",
    "check_result_value",
    "check_safety_traceability",
    "check_ratchet",
    "check_flake_policy",
    "check_traceability",
    "check_vocabulary",
    "check_build_budget",
    "check_definitions_support",
    "check_layering",
    "check_layering_review_rules",
    "check_architecture_docs",
    "check_quality_gates_docs",
    "check_docs_links",
    "check_detail_privacy",
    "check_link_graph",
    "check_json_free",
    "check_header_closure",
    "check_header_size",
    "check_test_size",
    "check_com_dependencies",
    "check_header_prints",
    "check_public_surface",
    "check_contract_compatibility",
    "check_host_metrics_catalog",
    "check_host_facts",
    "check_config_api",
    "check_json_schema_compatibility",
    "check_json_contract_generated",
    "check_json_schema_field_coverage",
    "check_json_schema_enforcement",
    "check_privileged_tools",
    "check_module_namespace",
    "check_viewer_duplication",
    "check_rtti_policy",
)


def build_manifest() -> list[tuple[str, list[str]]]:
    """Exact ordered manifest: cheap fail-first gate, gates, extra checks."""
    ordered = ["check_architecture_docs", "check_test_scheduling"]
    ordered.extend(name for name in GATE_NAMES if name != "check_architecture_docs")
    manifest: list[tuple[str, list[str]]] = [
        (name, [sys.executable, "cmake/" + name + ".py"]) for name in ordered
    ]
    manifest.extend([
        ("json_free_cycles",
         [sys.executable, "cmake/json_free_candidates.py", "--cycles"]),
        ("scenario_map",
         [sys.executable, "cmake/gen_scenario_map.py", "--check"]),
        ("check_json_field_vocabulary",
         [sys.executable, "cmake/check_json_field_vocabulary.py", "--root", "."]),
    ])
    return manifest


MANIFEST = build_manifest()


def default_jobs() -> int:
    env = os.environ.get("NEXIGEN_GATE_JOBS")
    if env is not None and env != "":
        return parse_jobs(env)
    return min(4, max(1, os.cpu_count() or 1))


def parse_jobs(text: str) -> int:
    try:
        value = int(text)
    except ValueError as error:
        raise argparse.ArgumentTypeError(f"jobs must be a positive integer, got {text!r}") from error
    if value < 1:
        raise argparse.ArgumentTypeError(f"jobs must be >= 1, got {text!r}")
    return value


def _start(root: Path, argv: list[str]) -> tuple[subprocess.Popen[bytes], object]:
    output = tempfile.TemporaryFile(mode="w+b")
    process = subprocess.Popen(
        argv, cwd=root, stdout=output, stderr=subprocess.STDOUT)
    return process, output


def _finish(process: subprocess.Popen[bytes],
            output: object) -> tuple[int, str]:
    code = process.wait()
    output.seek(0)
    data = output.read()
    output.close()
    return code, data.decode("utf-8", errors="replace")


def _stop(process: subprocess.Popen[bytes]) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=2)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def run_manifest(root: Path, jobs: int,
                 manifest: list[tuple[str, list[str]]] | None = None) -> int:
    entries = manifest if manifest is not None else MANIFEST
    total = len(entries)
    running: dict[int, tuple[subprocess.Popen[bytes], object]] = {}
    results: dict[int, tuple[int, str]] = {}
    cancelled: set[int] = set()
    next_index = 0
    first_failure: int | None = None

    while True:
        cutoff = first_failure if first_failure is not None else total
        while len(running) < jobs and next_index < cutoff:
            label, argv = entries[next_index]
            running[next_index] = _start(root, argv)
            next_index += 1
        if not running:
            break
        progressed = False
        for index in sorted(list(running)):
            if index not in running:
                continue
            process, output = running[index]
            if process.poll() is None:
                continue
            progressed = True
            code, text = _finish(process, output)
            del running[index]
            results[index] = (code, text)
            if code != 0:
                if first_failure is None or index < first_failure:
                    first_failure = index
                    for other in sorted(list(running)):
                        if other > first_failure:
                            child, child_output = running.pop(other)
                            _stop(child)
                            child_output.close()
                            cancelled.add(other)
        if first_failure is not None:
            for index in sorted(list(running)):
                if index > first_failure:
                    child, child_output = running.pop(index)
                    _stop(child)
                    child_output.close()
                    cancelled.add(index)
            # No need to wait for cancelled entries; expose them as skipped.
            for index in cancelled:
                results.setdefault(index, (-1, ""))
            if not any(index < first_failure for index in running):
                break
        if not progressed:
            time.sleep(0.005)
        if not running and (next_index >= cutoff if first_failure is not None else next_index >= total):
            break

    # Drain any remaining earlier in-flight processes (should only be < failure).
    for index in sorted(list(running)):
        process, output = running.pop(index)
        code, text = _finish(process, output)
        results[index] = (code, text)
        if code != 0 and (first_failure is None or index < first_failure):
            first_failure = index

    limit = first_failure if first_failure is not None else total - 1
    for index in range(0, limit + 1):
        label = entries[index][0]
        print(f"quality gates: {label}")
        code, text = results.get(index, (1, "quality gate runner: no output\n"))
        if text:
            sys.stdout.write(text)
            if not text.endswith("\n"):
                sys.stdout.write("\n")
    if first_failure is not None:
        return 1
    if len(results) != total or any(code != 0 for code, _ in results.values()):
        for index in range(total):
            if index not in results or results[index][0] != 0:
                print(f"quality gate runner: incomplete or failed gate {entries[index][0]}")
                break
        return 1
    print("quality gates: green")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--jobs", type=parse_jobs, default=None,
                        help="bounded worker count (default: min(4, CPU count))")
    args = parser.parse_args()
    jobs = args.jobs if args.jobs is not None else default_jobs()
    return run_manifest(Path(args.root).resolve(), jobs)


if __name__ == "__main__":
    sys.exit(main())
