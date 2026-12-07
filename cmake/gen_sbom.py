#!/usr/bin/env python3
"""Generate a CycloneDX SBOM from the CMake dependency graph.

Vendored dependencies are read from the `FetchContent_Declare` blocks in
`CMakeLists.txt`, `cmake/GuiDependencies.cmake` and `tools/CMakeLists.txt`, so
the SBOM follows the pins instead of duplicating them. Probed system packages
(glibc, PNG, OpenGL) are recorded when `dpkg-query` reports them.

Usage:
  gen_sbom.py [--root DIR] [--output quality/sbom.cdx.json]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import json
import re
import subprocess
import sys
from pathlib import Path

DEFAULT_OUTPUT = "quality/sbom.cdx.json"
FILES = ("CMakeLists.txt", "cmake/GuiDependencies.cmake", "tools/CMakeLists.txt")
DECLARE = re.compile(r"FetchContent_Declare\(\s*(\w+)")
URL = re.compile(r"\bURL\s+(\S+)")
GIT_REPO = re.compile(r"\bGIT_REPOSITORY\s+(\S+)")
GIT_TAG = re.compile(r"\bGIT_TAG\s+(\S+)")
HASH = re.compile(r"\bURL_HASH\s+SHA256=([0-9a-fA-F]+)")
TAG_URL = re.compile(r"/tags/([^/]+?)(?:\.tar\.gz|\.zip)?$")
COMMIT_URL = re.compile(r"/tar\.gz/([0-9a-f]{40})$")
NAMES = {
    "nlohmann_json": "nlohmann/json",
    "iceoryx2": "eclipse-iceoryx/iceoryx2",
    "nx_imgui": "ocornut/imgui",
    "nx_glfw": "glfw/glfw",
    "nx_implot": "epezent/implot",
    "nx_mcap_export": "foxglove/mcap",
}
SYSTEM = ("libc6", "libpng-dev", "libgl1-mesa-dev", "nlohmann-json3-dev")


def components(root: Path) -> list[dict]:
    found: list[dict] = []
    for relative in FILES:
        path = root / relative
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8")
        for match in DECLARE.finditer(text):
            declaration = match.group(1)
            depth = 0
            end = match.end()
            while end < len(text):
                if text[end] == "(":
                    depth += 1
                elif text[end] == ")":
                    if depth == 0:
                        break
                    depth -= 1
                end += 1
            body = text[match.end():end]
            url = URL.search(body)
            repository = GIT_REPO.search(body)
            tag = GIT_TAG.search(body)
            digest = HASH.search(body)
            if not url and not repository:
                continue
            reference = (url.group(1) if url else repository.group(1)).rstrip(")")
            version = ""
            if tag is not None:
                version = tag.group(1)
            elif url is not None and TAG_URL.search(url.group(1)):
                version = TAG_URL.search(url.group(1)).group(1)
            elif url is not None and COMMIT_URL.search(url.group(1)):
                version = COMMIT_URL.search(url.group(1)).group(1)
            component = {
                "type": "library",
                "bom-ref": f"pkg:generic/{NAMES.get(declaration, declaration)}@{version or 'unknown'}",
                "name": NAMES.get(declaration, declaration),
                "version": version or "unknown",
                "externalReferences": [{"type": "distribution", "url": reference}],
            }
            if digest is not None:
                component["hashes"] = [{"alg": "SHA-256", "content": digest.group(1)}]
            found.append(component)
    return found


def system_components() -> list[dict]:
    found: list[dict] = []
    for package in SYSTEM:
        try:
            result = subprocess.run(
                ["dpkg-query", "-W", "-f=${Version}", package],
                capture_output=True, text=True, check=True)
        except (OSError, subprocess.CalledProcessError):
            continue
        version = result.stdout.strip()
        if version:
            found.append({
                "type": "library",
                "bom-ref": f"pkg:deb/ubuntu/{package}@{version}",
                "name": package,
                "version": version,
                "scope": "optional",
            })
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    vendored = components(root)
    if not vendored:
        print("sbom: no FetchContent pins found", file=sys.stderr)
        return 2
    document = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "serialNumber": f"urn:uuid:{__import__('uuid').uuid4()}",
        "version": 1,
        "metadata": {
            "timestamp": _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "tools": [{"vendor": "nexigen", "name": "gen_sbom.py", "version": "1"}],
            "component": {"type": "application", "name": "nexigen-cpp", "version": "HEAD"},
        },
        "components": vendored + system_components(),
    }
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8")
    print(f"sbom: {len(document['components'])} component(s) -> {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
