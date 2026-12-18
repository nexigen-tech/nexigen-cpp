#!/usr/bin/env python3
"""Verify the installed header tree is exactly the public ownership set.

`module-surface` makes ownership a CMake fact: every header belongs to one
target and file set. This test installs the configured COM build into a scratch
prefix, reads the ownership map from `check_link_graph.py --json`, and asserts
that

* every installed header is owned and public,
* every public header is installed,
* no private-file-set header is installed, and
* each ownership record names a target, file set and module.

Usage:
  install_surface_test.py --build-dir <dir> --source-dir <dir>
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

# The nine documented definitions-support headers (ADR 0022, ADR 0046,
# ADR 0047, ADR 0050): installed by the root CMakeLists.txt for definitions
# support translation units, but not part of the public FILE_SET HEADERS. They
# are the only allowed detail/ entries in a COM build; the TelemetryCore,
# COM-free policy and metrics meter support headers are also installed in a
# COM-free package.
DEFINITIONS_SUPPORT = {
    "nexigen/app/detail/application_impl.hpp",
    "nexigen/app/detail/application_impl_definitions.hpp",
    "nexigen/app/detail/application_impl_state.hpp",
    "nexigen/app/detail/application_instruments_definitions.hpp",
    "nexigen/app/detail/application_supervision.hpp",
    "nexigen/app/detail/telemetry_core_impl.hpp",
    "nexigen/app/detail/policies_impl.hpp",
    "nexigen/app/detail/iceoryx2_policy_impl.hpp",
    "nexigen/metrics/detail/meter_impl.hpp",
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--source-dir", required=True)
    args = parser.parse_args()

    build_dir = Path(args.build_dir).resolve()
    source_dir = Path(args.source_dir).resolve()

    with tempfile.TemporaryDirectory(prefix="nexigen-install-surface-") as tmp:
        tmp_path = Path(tmp)
        prefix = tmp_path / "prefix"
        installed_log = subprocess.run(
            ["cmake", "--install", str(build_dir), "--prefix", str(prefix)],
            capture_output=True, text=True, check=False)
        if installed_log.returncode != 0:
            sys.stderr.write(installed_log.stdout)
            sys.stderr.write(installed_log.stderr)
            print("install-surface: cmake --install failed")
            return 1

        ownership_path = tmp_path / "ownership.json"
        gate = subprocess.run(
            [sys.executable, str(source_dir / "cmake" / "check_link_graph.py"),
             "--root", str(source_dir), "--json", str(ownership_path)],
            cwd=source_dir, capture_output=True, text=True, check=False)
        if gate.returncode != 0:
            sys.stderr.write(gate.stdout)
            sys.stderr.write(gate.stderr)
            print("install-surface: ownership map generation failed")
            return 1

        document = json.loads(ownership_path.read_text(encoding="utf-8"))
        records = document.get("headers", [])
        missing_fields = [
            record.get("header", "<unknown>")
            for record in records
            if not all(record.get(field) for field in
                       ("target", "file_set", "module"))
        ]
        if missing_fields:
            print("install-surface: ownership records missing target/file_set/module: "
                  + ", ".join(missing_fields[:5]))
            return 1

        public = {
            record["header"][len("include/"):]
            for record in records
            if record.get("public")
        }
        installed_root = prefix / "include" / "nexigen"
        installed = {
            path.relative_to(prefix / "include").as_posix()
            for path in installed_root.rglob("*.hpp")
        }

        missing = sorted(public - installed)
        missing_support = sorted(DEFINITIONS_SUPPORT - installed)
        if missing_support:
            for path in missing_support:
                print(f"install-surface: definitions-support header not installed: {path}")
            return 1
        extra = sorted(installed - public - DEFINITIONS_SUPPORT)
        detail = sorted(path for path in installed
                        if "/detail/" in path and path not in DEFINITIONS_SUPPORT)
        if missing or extra or detail:
            for path in missing[:10]:
                print(f"install-surface: public header not installed: {path}")
            for path in extra[:10]:
                print(f"install-surface: header installed outside the public set: {path}")
            for path in detail[:10]:
                print(f"install-surface: detail header installed: {path}")
            print(f"install-surface: {len(missing)} missing, {len(extra)} extra, "
                  f"{len(detail)} detail header(s)")
            return 1

        print(f"install-surface: ok ({len(installed)} public header(s), "
              f"{len(records)} ownership record(s))")
        return 0


if __name__ == "__main__":
    sys.exit(main())
