#!/usr/bin/env python3
"""Enforce the privileged-tools boundary (ADR 0102).

Privileged tools are the explicit, reviewed exceptions under `tools/`. One
strict TSV registry (`cmake/privileged-tools.tsv`) names each tool directory,
its opt-in CMake option (default OFF), the exact capability set, the required
read-only flag and its security ADR. This deterministic, compiler- and
build-free gate validates the registry and the tree:

* strict five-column registry parsing, existing `tools/<tool>` directory with a
  `CMakeLists.txt`, option identifier, sorted/unique known capability subset,
  `read_only=true`, duplicate/malformed/stale row rejection;
* ADR file under `docs/adr/` exists, is accepted, and mentions
  `privileged-tools` and the tool path;
* the option is declared in CMake with an explicit `OFF` default;
* production sources under every `tools/*` directory (excluding `tests/`) are
  scanned for `CAP_[A-Z0-9_]+` privilege tokens (ambient/diagnostic Linux
  constants ignored); unregistered tools fail and registered sets must equal
  the registry row exactly;
* registered privileged-tool production sources contain no banned
  control/actuation token;
* registered tool CMake files install no headers, directories, `FILE_SET
  HEADERS` or any target other than the executable `RUNTIME`;
* registered tools ship a `tests/` directory and an `add_test(` registration.

Usage:
  check_privileged_tools.py [--root DIR] [--registry PATH] [--report]

Exit codes:
  0  clean (or self-test passed)
  1  policy violation
  2  usage or read error
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

DEFAULT_REGISTRY = "cmake/privileged-tools.tsv"
REGISTRY_HEADER = "# tool\toption\tcapabilities\tread_only\tadr"
ROW_FIELDS = 5
ALLOWED_CAPABILITIES = frozenset({
    "CAP_PERFMON",
    "CAP_BPF",
    "CAP_SYS_ADMIN",
    "CAP_SYS_PTRACE",
    "CAP_NET_ADMIN",
    "CAP_DAC_READ_SEARCH",
})
IGNORED_CAP_TOKENS = frozenset({
    "CAP_LAST_CAP",
    "CAP_UNKNOWN",
    # Diagnostic-only reference in an unprivileged daemon warning; not a
    # privileged-tool capability request.
    "CAP_IPC_LOCK",
})
BANNED_TOKENS = (
    "cgroup.procs",
    "cgroup.subtree_control",
    "cgroup.threads",
    "kprobe_events",
    "sysctl(",
    "mount(",
    "umount(",
    "unmount(",
    "reboot(",
    "kexec_load",
    "setns(",
    "unshare(",
    "sethostname(",
    "init_module",
    "finit_module",
    "delete_module",
)
SOURCE_SUFFIXES = {".cpp", ".hpp", ".h", ".cc"}
OPTION_NAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")
ADR_NAME = re.compile(r"^[0-9]{4}-[^\s/\\]+\.md$")
CAP_TOKEN = re.compile(r"\bCAP_[A-Z0-9_]+\b")
ADR_ACCEPTED = re.compile(
    r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")


class UsageError(ValueError):
    """Raised for missing roots or unreadable registry files."""


def strip_cmake_comments(text: str) -> str:
    """Blank `#` comments outside quoted strings while preserving newlines."""
    lines: list[str] = []
    for line in text.splitlines():
        in_quote = False
        escaped = False
        cut = len(line)
        for index, char in enumerate(line):
            if escaped:
                escaped = False
                continue
            if char == "\\":
                escaped = True
                continue
            if char == '"':
                in_quote = not in_quote
                continue
            if char == "#" and not in_quote:
                cut = index
                break
        lines.append(line[:cut])
    return "\n".join(lines)


def is_ignored_cap_token(token: str) -> bool:
    return token.startswith("CAP_AMBIENT") or token in IGNORED_CAP_TOKENS


def _validate_tool_path(tool: str, root: Path) -> list[str]:
    errors: list[str] = []
    if not tool:
        return ["tool path is required"]
    parts = tool.split("/")
    if (tool.startswith("/") or "\\" in tool or ".." in parts
            or "." in parts or any(not part for part in parts)
            or len(parts) < 2 or parts[0] != "tools"):
        return [f"tool path '{tool}' must be a relative POSIX path under tools/"]
    tool_dir = root / tool
    if not tool_dir.is_dir():
        errors.append(f"tool directory not found: {tool}")
    elif not (tool_dir / "CMakeLists.txt").is_file():
        errors.append(f"tool directory has no CMakeLists.txt: {tool}")
    return errors


def _validate_adr(adr: str, tool: str, root: Path) -> list[str]:
    errors: list[str] = []
    if not adr:
        return ["adr is required"]
    if "/" in adr or "\\" in adr or ".." in adr or not ADR_NAME.fullmatch(adr):
        return [f"adr '{adr}' must be a file name under docs/adr/"]
    path = root / "docs" / "adr" / adr
    if not path.is_file():
        return [f"adr '{adr}' not found under docs/adr/"]
    text = path.read_text(encoding="utf-8", errors="ignore")
    if ADR_ACCEPTED.search(text) is None:
        errors.append(f"adr '{adr}' is not Accepted")
    if "privileged-tools" not in text:
        errors.append(f"adr '{adr}' does not mention privileged-tools")
    if tool not in text:
        errors.append(f"adr '{adr}' does not mention tool path '{tool}'")
    return errors


def _validate_capabilities(capabilities: str) -> tuple[set[str], list[str]]:
    if not capabilities:
        return set(), ["capabilities is required (use 'none' for an empty set)"]
    if capabilities == "none":
        return set(), []
    values = capabilities.split(",")
    errors: list[str] = []
    for value in values:
        if not value:
            errors.append("capabilities contains an empty entry")
            continue
        if value != value.strip():
            errors.append(f"capability '{value}' has surrounding whitespace")
        if value not in ALLOWED_CAPABILITIES:
            errors.append(f"unknown capability '{value}'")
    if len(values) != len(set(values)):
        errors.append("capabilities contains duplicates")
    if values != sorted(values):
        errors.append("capabilities must be sorted")
    return set(values), errors


def parse_registry(text: str, root: Path) -> tuple[list[dict[str, object]], list[str]]:
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_tools: set[str] = set()
    header_seen = False
    first_content = True
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if first_content:
            first_content = False
            if raw != REGISTRY_HEADER:
                errors.append(
                    f"privileged-tools:{number}: first non-empty line must be "
                    f"'{REGISTRY_HEADER}'")
                return rows, errors
            header_seen = True
            continue
        if raw.startswith("#") and header_seen:
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"privileged-tools:{number}: expected {ROW_FIELDS} tab-separated "
                f"fields, got {len(cells)}")
            continue
        tool, option, capabilities, read_only, adr = cells
        row_errors: list[str] = []
        for name, cell in (("tool", tool), ("option", option),
                           ("capabilities", capabilities),
                           ("read_only", read_only), ("adr", adr)):
            if cell != cell.strip():
                row_errors.append(f"{name} has surrounding whitespace")
        row_errors.extend(_validate_tool_path(tool, root))
        if not option:
            row_errors.append("option is required")
        elif not OPTION_NAME.fullmatch(option):
            row_errors.append(f"option '{option}' is not a CMake option identifier")
        cap_set, cap_errors = _validate_capabilities(capabilities)
        row_errors.extend(cap_errors)
        if read_only != "true":
            row_errors.append(
                f"read_only '{read_only}' must be true (control/actuation is forbidden)")
        if not adr:
            row_errors.append("adr is required")
        else:
            row_errors.extend(_validate_adr(adr, tool, root))
        if tool in seen_tools:
            row_errors.append(f"duplicate row for tool '{tool}'")
        for message in row_errors:
            errors.append(f"privileged-tools:{number}: tool '{tool}': {message}")
        if not row_errors:
            seen_tools.add(tool)
            rows.append({
                "number": number,
                "tool": tool,
                "option": option,
                "capabilities": cap_set,
                "capabilities_text": capabilities,
                "read_only": read_only,
                "adr": adr,
            })
    if first_content or not header_seen:
        errors.append(f"privileged-tools: missing registry header '{REGISTRY_HEADER}'")
    return rows, errors


def load_registry(root: Path, registry: Path) -> tuple[list[dict[str, object]], list[str]]:
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry}: {error}") from error
    return parse_registry(text, root)


def cmake_option_files(root: Path) -> list[Path]:
    files: list[Path] = []
    top = root / "CMakeLists.txt"
    if top.is_file():
        files.append(top)
    cmake_dir = root / "cmake"
    if cmake_dir.is_dir():
        files.extend(sorted(cmake_dir.glob("*.cmake")))
    tools_dir = root / "tools"
    if tools_dir.is_dir():
        files.extend(sorted(tools_dir.rglob("CMakeLists.txt")))
        files.extend(sorted(tools_dir.rglob("*.cmake")))
    return files


def option_default_off(root: Path, option: str) -> bool:
    pattern = re.compile(
        r"(?im)^\s*option\s*\(\s*" + re.escape(option) +
        r"\s+(?:\"(?:[^\"\\]|\\.)*\"|'[^']*')\s+([^\s)]+)\s*\)")
    for path in cmake_option_files(root):
        try:
            text = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        code = strip_cmake_comments(text)
        for match in pattern.finditer(code):
            if match.group(1).upper() == "OFF":
                return True
    return False


def production_sources(tool_dir: Path) -> list[Path]:
    sources: list[Path] = []
    for path in sorted(tool_dir.rglob("*")):
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        relative_parts = path.relative_to(tool_dir).parts
        if "tests" in relative_parts:
            continue
        if any(part.startswith("build") or part == ".git" for part in relative_parts):
            continue
        sources.append(path)
    return sources


def cap_tokens(path: Path) -> list[tuple[int, str]]:
    found: list[tuple[int, str]] = []
    for number, line in enumerate(
            path.read_text(encoding="utf-8", errors="ignore").splitlines(), start=1):
        for match in CAP_TOKEN.finditer(line):
            token = match.group(0)
            if not is_ignored_cap_token(token):
                found.append((number, token))
    return found


def banned_tokens(path: Path) -> list[tuple[int, str]]:
    found: list[tuple[int, str]] = []
    ordered = sorted(BANNED_TOKENS, key=len, reverse=True)
    for number, line in enumerate(
            path.read_text(encoding="utf-8", errors="ignore").splitlines(), start=1):
        remaining = line
        for token in ordered:
            if token in remaining:
                found.append((number, token))
                remaining = remaining.replace(token, " " * len(token))
    return found


def cmake_files(tool_dir: Path) -> list[Path]:
    files: list[Path] = []
    for path in sorted(tool_dir.rglob("*")):
        if not path.is_file():
            continue
        if path.name == "CMakeLists.txt" or path.suffix == ".cmake":
            files.append(path)
    return files


def check_packaging(tool: str, tool_dir: Path, root: Path) -> list[str]:
    errors: list[str] = []
    has_add_test = False
    for path in cmake_files(tool_dir):
        relative = path.relative_to(root).as_posix()
        text = strip_cmake_comments(
            path.read_text(encoding="utf-8", errors="ignore"))
        if re.search(r"\badd_test\s*\(", text):
            has_add_test = True
        if re.search(r"\bFILE_SET\s+HEADERS\b", text, re.I):
            errors.append(
                f"tool '{tool}': forbidden FILE_SET HEADERS in {relative}")
        if re.search(r"\binstall\s*\(\s*DIRECTORY\b", text, re.I):
            errors.append(
                f"tool '{tool}': forbidden install(DIRECTORY in {relative}")
        if re.search(r"\binstall\s*\(\s*FILES\b", text, re.I):
            errors.append(
                f"tool '{tool}': forbidden install(FILES in {relative}")
        for match in re.finditer(r"\binstall\s*\(([^()]*)\)", text, re.I | re.S):
            body = " ".join(match.group(1).split())
            if not re.match(r"(?i)^TARGETS\s+\S+\s+RUNTIME\b", body):
                errors.append(
                    f"tool '{tool}': forbidden install declaration "
                    f"install({body[:60]}) in {relative}")
        # Repository header ownership under include/nexigen/ is enforced by
        # check_link_graph.py; this gate checks the tool's CMake declarations.
        if "include/nexigen/" in text:
            errors.append(
                f"tool '{tool}': tool CMake references library headers "
                f"(include/nexigen/) in {relative}")

    tests_dir = tool_dir / "tests"
    if not tests_dir.is_dir():
        errors.append(f"tool '{tool}': missing security tests directory tests/")
    elif not any(path.is_file() for path in tests_dir.rglob("*")):
        errors.append(f"tool '{tool}': security tests directory tests/ is empty")
    if not has_add_test:
        errors.append(f"tool '{tool}': missing add_test( registration in CMake")
    return errors


def run_check(root: Path, registry: Path, report: bool) -> int:
    rows, errors = load_registry(root, registry)
    listed = {str(row["tool"]): row for row in rows}

    for tool, row in sorted(listed.items()):
        option = str(row["option"])
        if not option_default_off(root, option):
            errors.append(
                f"tool '{tool}': option '{option}' is missing or does not "
                f"default to OFF")
        tool_dir = root / tool
        if not tool_dir.is_dir():
            continue
        errors.extend(check_packaging(tool, tool_dir, root))
        found_tokens: dict[str, list[str]] = {}
        for source in production_sources(tool_dir):
            relative = source.relative_to(root).as_posix()
            for line, token in cap_tokens(source):
                found_tokens.setdefault(token, []).append(f"{relative}:{line}")
            for line, token in banned_tokens(source):
                errors.append(
                    f"tool '{tool}': banned control/actuation token '{token}' "
                    f"at {relative}:{line}")
        expected = set(row["capabilities"])
        actual = set(found_tokens)
        extra = sorted(actual - expected)
        missing = sorted(expected - actual)
        if extra:
            for token in extra:
                locations = ", ".join(found_tokens[token])
                errors.append(
                    f"tool '{tool}': capability drift, unexpected capability "
                    f"'{token}' at {locations}")
        if missing:
            errors.append(
                f"tool '{tool}': capability drift, missing capability(ies) "
                f"{','.join(missing)}; registry requires "
                f"{row['capabilities_text']}")
        if report:
            print(
                f"privileged-tools: {tool} option={option} "
                f"capabilities={row['capabilities_text']} read_only=true "
                f"adr={row['adr']}")

    tools_dir = root / "tools"
    if tools_dir.is_dir():
        for tool_dir in sorted(path for path in tools_dir.iterdir() if path.is_dir()):
            if tool_dir.name.startswith(".") or tool_dir.name == "tests":
                continue
            tool = tool_dir.relative_to(root).as_posix()
            if tool in listed:
                continue
            for source in production_sources(tool_dir):
                relative = source.relative_to(root).as_posix()
                for line, token in cap_tokens(source):
                    errors.append(
                        f"tool '{tool}': unregistered privileged tool references "
                        f"capability token '{token}' at {relative}:{line}")

    if errors:
        for message in errors:
            print(message)
        print(f"privileged-tools: {len(errors)} violation(s)")
        return 1
    print(f"privileged-tools: ok ({len(rows)} registered tool(s))")
    return 0


def self_test() -> int:
    import tempfile

    with tempfile.TemporaryDirectory(prefix="nexigen-privileged-tools-self-test-") as tmp:
        root = Path(tmp)
        for directory in ("cmake", "docs/adr", "tools/demo/src", "tools/demo/tests"):
            (root / directory).mkdir(parents=True)
        (root / "cmake/ProbeOptions.cmake").write_text(
            'option(NEXIGEN_BUILD_DEMO "demo" OFF)\n', encoding="utf-8")
        (root / "docs/adr/0102-demo.md").write_text(
            "# ADR 0102: Demo privileged tool\n\n- **Status:** Accepted\n\n"
            "Contract `privileged-tools` for `tools/demo`.\n", encoding="utf-8")
        (root / "tools/demo/CMakeLists.txt").write_text(
            "add_executable(demo src/main.cpp)\n"
            "install(TARGETS demo RUNTIME DESTINATION bin)\n"
            "if(NEXIGEN_BUILD_TESTS)\n  add_test(NAME demo_test COMMAND demo)\nendif()\n",
            encoding="utf-8")
        (root / "tools/demo/src/main.cpp").write_text(
            'const char* cap = "CAP_BPF CAP_AMBIENT_IS_SET CAP_SYS_ADMIN";\n',
            encoding="utf-8")
        (root / "tools/demo/tests/demo_test.cpp").write_text(
            "int main() { return 0; }\n", encoding="utf-8")
        registry = root / "cmake/privileged-tools.tsv"
        registry.write_text(
            REGISTRY_HEADER + "\n"
            "tools/demo\tNEXIGEN_BUILD_DEMO\tCAP_BPF,CAP_SYS_ADMIN\ttrue\t"
            "0102-demo.md\n", encoding="utf-8")
        if run_check(root, registry, False) != 0:
            print("privileged-tools selftest: valid fixture rejected")
            return 1
    print("privileged-tools selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--registry", default=None,
                        help=f"registry path relative to root (default: {DEFAULT_REGISTRY})")
    parser.add_argument("--report", action="store_true",
                        help="print each registered privileged tool")
    parser.add_argument("--self-test", action="store_true",
                        help="run a synthetic fixture self-test")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"privileged-tools: root directory not found: {root}", file=sys.stderr)
        return 2
    registry = Path(args.registry) if args.registry else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run_check(root, registry, args.report)
    except UsageError as error:
        print(f"privileged-tools: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
