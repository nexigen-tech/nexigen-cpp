#!/usr/bin/env python3
"""Contract tests for scripts/clean.sh build-tree cleanup.

Uses temporary repositories with fake CMake build trees, so no compiler,
configured build directory or CMake invocation is required.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CLEAN_SCRIPT = REPO_ROOT / "scripts" / "clean.sh"


class CleanFixture:
    def __init__(self, testcase: unittest.TestCase) -> None:
        self._temp = tempfile.TemporaryDirectory()
        testcase.addCleanup(self._temp.cleanup)
        self.root = Path(self._temp.name) / "repo"
        self.root.mkdir()
        (self.root / "scripts").mkdir()
        shutil.copy2(CLEAN_SCRIPT, self.root / "scripts" / "clean.sh")
        self._git("init", "-q")
        self._git("config", "user.email", "clean-test@example.invalid")
        self._git("config", "user.name", "clean-test")
        self._git("commit", "--allow-empty", "-qm", "baseline")

    def _git(self, *args: str) -> None:
        subprocess.run(
            ["git", "-C", str(self.root), *args],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

    def build_dir(
        self,
        name: str,
        *,
        cache: bool = True,
        old_days: int | None = None,
        files: dict[str, str] | None = None,
    ) -> Path:
        directory = self.root / name
        directory.mkdir(parents=True)
        if cache:
            (directory / "CMakeCache.txt").write_text("# test cache\n")
        for relative, content in (files or {}).items():
            path = directory / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)
        if old_days is not None:
            stamp = time.time() - old_days * 86400
            for path in directory.rglob("*"):
                if path.is_file():
                    os.utime(path, (stamp, stamp))
            directories = [path for path in directory.rglob("*") if path.is_dir()]
            for path in sorted(directories, key=lambda item: len(item.parts), reverse=True):
                os.utime(path, (stamp, stamp))
            os.utime(directory, (stamp, stamp))
        return directory

    def run(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            ["bash", str(self.root / "scripts" / "clean.sh"), *args],
            cwd=self.root,
            capture_output=True,
            text=True,
            timeout=60,
        )


class CleanBuildsTest(unittest.TestCase):
    CANONICAL = (
        "build-verify",
        "build-release",
        "build-asan",
        "build-tsan",
        "build-coverage",
    )

    def test_list_and_dry_run_keep_canonical_trees(self) -> None:
        fixture = CleanFixture(self)
        for name in self.CANONICAL:
            fixture.build_dir(name)
        fixture.build_dir("build-coverage-com")
        fixture.build_dir("build-logview")
        fixture.build_dir("build-stale")
        matrix_cell = fixture.build_dir("build-matrix/debug-nocom")

        listed = fixture.run("--list")
        self.assertEqual(listed.returncode, 0, listed.stdout + listed.stderr)
        for name in self.CANONICAL:
            self.assertRegex(listed.stdout, rf"{name}\s+.*keep")
        self.assertRegex(listed.stdout, r"build-matrix\s+.*keep")
        self.assertRegex(listed.stdout, r"build-coverage-com\s+.*stale")
        self.assertRegex(listed.stdout, r"build-logview\s+.*stale")

        dry = fixture.run("--builds")
        self.assertEqual(dry.returncode, 0, dry.stdout + dry.stderr)
        self.assertIn("would remove  build-coverage-com", dry.stdout)
        self.assertIn("would remove  build-logview", dry.stdout)
        self.assertIn("would remove  build-stale", dry.stdout)
        for name in self.CANONICAL:
            self.assertNotRegex(dry.stdout, rf"would remove  {name} \(")
            self.assertTrue((fixture.root / name).is_dir())
        self.assertTrue((fixture.root / "build-stale").is_dir())
        self.assertTrue(matrix_cell.is_dir())

    def test_yes_deletes_non_kept_trees_only(self) -> None:
        fixture = CleanFixture(self)
        for name in self.CANONICAL:
            fixture.build_dir(name)
        fixture.build_dir("build-coverage-com")
        fixture.build_dir("build-stale")

        result = fixture.run("--builds", "--yes")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse((fixture.root / "build-coverage-com").exists())
        self.assertFalse((fixture.root / "build-stale").exists())
        for name in self.CANONICAL:
            self.assertTrue((fixture.root / name).is_dir(), name)

    def test_older_than_uses_newest_nested_file(self) -> None:
        fixture = CleanFixture(self)
        fixture.build_dir("build-release", old_days=30)
        fixture.build_dir("build-old", old_days=30, files={"CMakeFiles/obj.o": "old"})
        active = fixture.build_dir(
            "build-active",
            old_days=30,
            files={"CMakeFiles/obj.o": "old"},
        )
        fresh = active / "CMakeFiles" / "fresh.o"
        fresh.write_text("fresh")
        now = time.time()
        os.utime(fresh, (now, now))

        result = fixture.run("--builds", "--older-than", "14", "--yes")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse((fixture.root / "build-old").exists())
        self.assertTrue(active.is_dir())
        self.assertTrue((fixture.root / "build-release").is_dir())
        self.assertIn("skip     build-active (last modified", result.stdout)

    def test_safety_skips_tracked_nocache_symlink_and_in_use(self) -> None:
        fixture = CleanFixture(self)
        tracked = fixture.build_dir("build-tracked")
        fixture._git("add", "-f", "build-tracked/CMakeCache.txt")
        fixture._git("commit", "-qm", "tracked build file")
        nocache = fixture.root / "build-nocache"
        nocache.mkdir()
        (nocache / "notes.txt").write_text("not a cache\n")
        external = fixture.root / "external-target"
        external.mkdir()
        (external / "CMakeCache.txt").write_text("# external\n")
        link = fixture.root / "build-link"
        link.symlink_to(external, target_is_directory=True)
        in_use = fixture.build_dir("build-inuse")
        sleeper = subprocess.Popen(["sleep", "30"], cwd=in_use)
        try:
            result = fixture.run("--builds", "--yes")
        finally:
            sleeper.terminate()
            sleeper.wait(timeout=5)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertTrue(tracked.is_dir())
        self.assertTrue(nocache.is_dir())
        self.assertTrue(link.is_symlink())
        self.assertTrue(external.is_dir())
        self.assertTrue(in_use.is_dir())
        self.assertIn("skip     build-tracked (contains tracked files", result.stdout)
        self.assertIn("skip     build-nocache (no CMakeCache.txt", result.stdout)
        self.assertIn("skip     build-link (symlink", result.stdout)
        self.assertIn("skip     build-inuse (in use by pid", result.stdout)

    def test_only_deletes_explicit_canonical_tree_and_keep_adds_protection(self) -> None:
        fixture = CleanFixture(self)
        fixture.build_dir("build-verify")
        fixture.build_dir("build-release")
        fixture.build_dir("build-extra")

        protected = fixture.run("--builds", "--keep", "build-extra", "--yes")
        self.assertEqual(protected.returncode, 0, protected.stdout + protected.stderr)
        self.assertTrue((fixture.root / "build-extra").is_dir())

        only = fixture.run("--only", "build-verify", "--yes")
        self.assertEqual(only.returncode, 0, only.stdout + only.stderr)
        self.assertFalse((fixture.root / "build-verify").exists())
        self.assertTrue((fixture.root / "build-release").is_dir())
        self.assertIn("selected by --only", only.stdout)

    def test_usage_validation(self) -> None:
        fixture = CleanFixture(self)
        bad_age = fixture.run("--older-than", "-1")
        self.assertEqual(bad_age.returncode, 2)
        bad_only = fixture.run("--only", "not-a-build-tree")
        self.assertEqual(bad_only.returncode, 2)


if __name__ == "__main__":
    unittest.main()
