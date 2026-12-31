#!/usr/bin/env python3
"""Shared constants and helpers for the split compiled-data scenario suites.

Provides no test cases (ADR 0127).
"""

from __future__ import annotations

import fnmatch
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "quality"))
from quality_test_support import run_repo_script  # noqa: E402
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/json-schema-compiled-data"
MANIFEST = "tools/json-contracts/generated/json_schema_production_descriptors.tsv"
EXCLUSIONS = "cmake/coverage-exclusions.tsv"

HEADER_LIMIT = 800
UNIT_LIMIT = 8000
EXPECTED_HEADER_LINES = 390
EXPECTED_UNIT_LINES = 5426
EXPECTED_TOTAL_LINES = 5816

PAIRS = (
    ("app", "app", "src/app", "nexigen::app",
     ("application-config", "supervision-config")),
    ("chrono", "chrono", "src/chrono", "nexigen::chrono",
     ("chrono-config", "chrono-provider-config", "time-base-daemon-config")),
    ("com", "com", "src/com", "nexigen::com", ("telemetry-spool-config",)),
    ("exec", "exec", "src/exec", "nexigen::exec",
     ("metrics-bridge-config", "recorder-config", "suite-manifest")),
    ("logging", "logging", "src/logging", "nexigen::logging",
     ("console-logger-config", "file-logger-config", "iceoryx2-logger-config",
      "log-daemon-config", "logging-config")),
    ("metrics", "metrics", "src/metrics", "nexigen::metrics",
     ("iceoryx2-metric-sink-config", "metric-daemon-config",
      "metric-provider-config", "metrics-config")),
    ("recorder", "exec", "src/recorder", "nexigen::recorder",
     ("recorder-config",)),
    ("tracing", "tracing", "src/tracing", "nexigen::tracing",
     ("iceoryx2-trace-sink-config", "trace-daemon-config",
      "tracer-provider-config", "tracing-config")),
    ("observe", "tools/nexigen-observe", "tools/nexigen-observe/src",
     "nexigen::observe", ("observe-config",)),
    ("probe", "tools/nexigen-probe", "tools/nexigen-probe/src",
     "nexigen::tools::probe", ("probe-config",)),
)

ENGINE_TOKENS = (
    "validate_node(",
    "PathBuffer",
    "struct ValidationFailure {",
    "struct SchemaDescriptor {",
    "struct NodeDescriptor {",
    "inline bool validate_descriptor(",
    "kMaxRefDepth",
)

HEADER_FORBIDDEN = (
    "constexpr",
    "namespace detail",
    "kStrings_",
    "kLiterals_",
    "kEnumLiterals_",
    "kProperties_",
    "kRequired_",
    "kNodeLists_",
    "kNodes_",
    "kSchema_",
    "// node:",
    "// property:",
    "validate_descriptor(",
    "normalize_lowercase_path(",
    "noexcept {",
) + ENGINE_TOKENS

BASELINE_PROFILE_SHA = {
    ('app', 'application-config', 'partial'):
        'b772719e48dd833e9b1a3d9350fc6f0353b417daf78f8d9cd078ab9564fca457',
    ('app', 'supervision-config', 'partial'):
        '6233729ed672c3d5f56e52b65a803ea338734d38df54051e2a289da50a200fbe',
    ('chrono', 'chrono-config', 'partial'):
        'b42f469b96d2f9af77a4ee8ea15d0484787027e9bc4b7e01fd13a95afb93b381',
    ('chrono', 'chrono-provider-config', 'partial'):
        '17f7ee2677c354d1d382e65b8c8889099afb59b75c6367f086e4513ad9fa06d7',
    ('chrono', 'time-base-daemon-config', 'partial'):
        'ec2090cfc4e787711d0432b32753f813c20167c33244ee983f78799486f29bf4',
    ('com', 'telemetry-spool-config', 'partial'):
        'ffdd49ecb86ca7b5e16e9e5ae6d83957c3c3528cd93c9bf4673a01ec64e9e670',
    ('exec', 'metrics-bridge-config', 'partial'):
        'd0ef9a200d68b0acaee289ea71dda7f020c1cd91a2a8db61b8461a55b8ebafc7',
    ('exec', 'recorder-config', 'manifest'):
        '85f2943244aa2b130759c9687da8524ab2034c5979ba17f00458ca2843f61a22',
    ('exec', 'recorder-config', 'partial'):
        'a1a431a2688d4cb895155c6f1928a5747548df038ce07f889cd74deb3ee84294',
    ('exec', 'suite-manifest', 'full'):
        '06ef5d4983a9642890e081647578112d73b4b43385b3943bdf97469144426dbe',
    ('exec', 'suite-manifest', 'partial'):
        'fdd2afac9bf6ca37c391c2b65d4765635d183b30ecf75ce844212535b49a378b',
    ('logging', 'console-logger-config', 'partial'):
        '485e91e15698a63036e229d08bc1627bccd9ebcca6594b7b9706b2f27faba3ef',
    ('logging', 'file-logger-config', 'partial'):
        '852baa3c41dcffafa62a39f1b65249ec02cef85ad85bec3da1a36775e54eb3c1',
    ('logging', 'iceoryx2-logger-config', 'partial'):
        '52402126bb05fbd936a6c857cd15b6dbea5180d3e626c45fb0e1b7d8743acbc4',
    ('logging', 'log-daemon-config', 'partial'):
        'd8e3dbd5c3cc34c9738cb6b23e46043f7071a40929d7cb9930477091a3b27939',
    ('logging', 'logging-config', 'partial'):
        '7caf84ce76ed8b502a670b667a4211a77ff5dfeb456edd24ae5ba6b5a13eaa1f',
    ('metrics', 'iceoryx2-metric-sink-config', 'partial'):
        '5830b7de298006950cd3d2eab3fc64697b7beba94aed5f6a9700949df50832e9',
    ('metrics', 'metric-daemon-config', 'partial'):
        '7525087720ae290185d552f5010255582adf3bc775da62f0a8689da4a16e69c7',
    ('metrics', 'metric-provider-config', 'partial'):
        '6b4441589dfdf6f050b45c5599bc88e995d997849182158625b551c107f109c5',
    ('metrics', 'metrics-config', 'partial'):
        '78c74fa12bd3ccbe3ded541bd2bf056ab83594f51ad5c25dd995481ed1b0056c',
    ('tools/nexigen-observe', 'observe-config', 'partial'):
        '716b8d93af26a219cc4d2fc103aef1928ad35509340fcb698084bf68ac6e6491',
    ('tools/nexigen-probe', 'probe-config', 'partial'):
        'c1158d8916da61f5a2c16ddabcf2f1390d02ef9bf16a45eb80444f5908e56240',
    ('tracing', 'iceoryx2-trace-sink-config', 'partial'):
        '0423002bd534fd3aa82635ea61342952417bf4c8e62f02a33a297d946c690a0e',
    ('tracing', 'trace-daemon-config', 'partial'):
        '21d9227bfb0e74a89892f143e3ee377ee629a29274c7592ff007d023b89ba9c3',
    ('tracing', 'tracer-provider-config', 'partial'):
        '3dd57912d43220a35c3aed26407113f0393eb94c277158639f0a44a1ceddfb3d',
    ('tracing', 'tracing-config', 'partial'):
        'dbb7643ff7cc44024f3413660a8b320920b8b755cff36c408697cea0c75f1255',
}


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def run_script(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return run_repo_script(relative, *args)


def run_gate(script: str, *args: str) -> str:
    result = run_script(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, (
        f"{script} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def assert_gate_fragment(script: str, *args: str) -> None:
    run_gate(script, *args)


def manifest_rows() -> list[dict[str, str]]:
    lines = read(MANIFEST).splitlines()
    assert lines[0] == "# production_descriptors 3", lines[0]
    columns = lines[1].lstrip("# ").split("\t")
    assert columns == [
        "owner", "schema", "version", "profile", "header", "source",
        "validator_symbol", "normalizer_symbol", "nodes", "fields", "required",
        "sha256"]
    rows: list[dict[str, str]] = []
    for raw in lines[2:]:
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        assert len(cells) == 12, raw
        rows.append(dict(zip(columns, cells)))
    return rows


def profile_map() -> dict[str, list[dict[str, str]]]:
    grouping: dict[str, list[dict[str, str]]] = {}
    for row in manifest_rows():
        grouping.setdefault(row["owner"], []).append(row)
    return grouping


def pair_paths(owner_name: str) -> tuple[str, str]:
    for owner, _manifest_owner, base, _namespace, _schemas in PAIRS:
        if owner == owner_name:
            return (
                f"{base}/generated/json_schema_validation.hpp",
                f"{base}/generated/json_schema_validation.cpp")
    raise AssertionError(owner_name)


def assert_selftest(test_file: str, *methods: str) -> None:
    result = run_script(
        f"tests/quality/{test_file}",
        *[f"JsonContractGeneratedGateTest.{method}" for method in methods])
    assert result.returncode == 0, (
        f"{test_file} {methods} failed:\n{result.stdout}{result.stderr}")

