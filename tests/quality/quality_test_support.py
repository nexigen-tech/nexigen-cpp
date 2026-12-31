#!/usr/bin/env python3
"""Shared stdlib-only helpers for quality test fixtures and subprocess caches.

Repository-root gate invocations are read-only and deterministic within a test
process, so their results can be memoized by exact command and arguments.
Cached helpers are never used for mutated temporary fixtures.
"""

from __future__ import annotations

import functools
import importlib.util
import io
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


@functools.lru_cache(maxsize=None)
def run_repo_script(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    """Run a read-only repository script at ROOT once per exact command."""
    return subprocess.run(
        [sys.executable, str(ROOT / relative), *args],
        cwd=ROOT, capture_output=True, text=True, timeout=240)


def run_test_suite_in_process(relative: str) -> subprocess.CompletedProcess[str]:
    """Run a read-only test module in this interpreter and capture diagnostics."""
    path = ROOT / relative
    quality_dir = str(path.parent)
    if quality_dir not in sys.path:
        sys.path.insert(0, quality_dir)
    name = "quality_suite_" + path.stem
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        return subprocess.CompletedProcess(relative, 2, "", f"cannot load test module {relative}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    suite = unittest.defaultTestLoader.loadTestsFromModule(module)
    stream = io.StringIO()
    result = unittest.TextTestRunner(stream=stream, verbosity=2).run(suite)
    return subprocess.CompletedProcess(
        relative, 0 if result.wasSuccessful() else 1, stream.getvalue(), "")
