#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_config_api.py (quality/config-api)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import ModuleType

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_config_api.py"
ADR_LEGACY = "0112-logging-config-api.md"
ADR_UNIFIED = "0114-config-api-guardrail.md"
REGISTRY_HEADER = "# module\theader\ttype\tmember\trole\tadr"
VERSION = "# config_api 1"

ROWS = [
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "app_name", "identity"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "base_dir", "path"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "file_name", "path"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "policy", "policy"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "throttle", "throttle"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "file", "file-policy"),
    ("logging", "logging/file_logger.hpp", "FileLoggerConfig", "worker_thread", "placement"),
    ("logging", "logging/console_logger.hpp", "ConsoleLoggerConfig", "policy", "policy"),
    ("logging", "logging/console_logger.hpp", "ConsoleLoggerConfig", "worker_thread", "placement"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "service_name", "destination"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "app_id", "identity"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "max_subscribers", "capacity"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "history_size", "capacity"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "policy", "policy"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "throttle", "throttle"),
    ("logging", "logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "worker_thread", "placement"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "service_name", "destination"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "log_directory", "path"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "max_file_size_mb", "rotation"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "max_archive_files", "retention"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "min_log_level_storage", "level"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "batch_flush_interval_ms", "buffer"),
    ("logging", "logging/log_daemon_config.hpp", "LogDaemonConfig", "main_thread", "placement"),
    ("logging", "logging/logger_options.hpp", "LoggerPolicyConfig", "initial_level", "level"),
    ("logging", "logging/logger_options.hpp", "LoggerPolicyConfig", "worker_poll_interval_us", "poll"),
    ("logging", "logging/logger_options.hpp", "LoggerPolicyConfig", "spam_protection", "policy"),
    ("logging", "logging/rotation_config.hpp", "FileLogPolicy", "rotation", "rotation"),
    ("logging", "logging/rotation_config.hpp", "FileLogPolicy", "max_file_size_bytes", "rotation"),
    ("logging", "logging/rotation_config.hpp", "FileLogPolicy", "max_files", "retention"),
    ("logging", "logging/rotation_config.hpp", "FileLogPolicy", "max_total_bytes", "retention"),
    ("logging", "logging/file_logger.hpp", "ValidatedFileLoggerConfig", "-", "validated-config"),
    ("logging", "logging/console_logger.hpp", "ValidatedConsoleLoggerConfig", "-", "validated-config"),
    ("logging", "logging/iceoryx2_logger.hpp", "ValidatedIceoryx2LoggerConfig", "-", "validated-config"),
    ("logging", "logging/log_daemon_config.hpp", "ValidatedLogDaemonConfig", "-", "validated-config"),
]

HEADERS = {
    "logging/file_logger.hpp": """\
struct FileLoggerConfig {
    std::string app_name{"nexigen"};
    std::string base_dir{};
    std::string file_name{"app.jsonl"};
    LoggerPolicyConfig policy{};
    ThrottleConfig throttle{};
    FileLogPolicy file{};
    runtime::ThreadSpec worker_thread{};
    // std::uint32_t commented_out{};
    [[nodiscard]] std::string to_string() const;
};

class ValidatedFileLoggerConfig {
public:
    ValidatedFileLoggerConfig(const ValidatedFileLoggerConfig&) = default;
    [[nodiscard]] std::string_view app_name() const noexcept;
    [[nodiscard]] std::string to_string() const;
private:
    ValidatedFileLoggerConfig() noexcept = default;
    std::string app_name_;
    friend core::Result<ValidatedFileLoggerConfig>
    make_validated_file_logger_config(const FileLoggerConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const FileLoggerConfig& cfg,
                                  std::string_view* failure_field = nullptr) noexcept;
""",
    "logging/console_logger.hpp": """\
struct ConsoleLoggerConfig {
    LoggerPolicyConfig policy{};
    runtime::ThreadSpec worker_thread{};
    [[nodiscard]] std::string to_string() const;
};

class ValidatedConsoleLoggerConfig {
public:
    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept;
private:
    LoggerPolicyConfig policy_;
    friend core::Result<ValidatedConsoleLoggerConfig>
    make_validated_console_logger_config(const ConsoleLoggerConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const ConsoleLoggerConfig& cfg,
                                     std::string_view* failure_field = nullptr) noexcept;
""",
    "logging/iceoryx2_logger.hpp": """\
struct Iceoryx2LoggerConfig {
    std::string service_name{};
    core::AppId app_id{};
    std::uint32_t max_subscribers{4U};
    std::uint32_t history_size{4U};
    LoggerPolicyConfig policy{};
    ThrottleConfig throttle{};
    runtime::ThreadSpec worker_thread{};
    [[nodiscard]] core::Status validate() const noexcept;
};

class ValidatedIceoryx2LoggerConfig {
public:
    [[nodiscard]] std::string_view service_name() const noexcept;
private:
    std::string service_name_;
    friend core::Result<ValidatedIceoryx2LoggerConfig>
    make_validated_iceoryx2_logger_config(const Iceoryx2LoggerConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedIceoryx2LoggerConfig>
make_validated_iceoryx2_logger_config(const Iceoryx2LoggerConfig& cfg,
                                      std::string_view* failure_field = nullptr) noexcept;
""",
    "logging/log_daemon_config.hpp": """\
struct LogDaemonConfig {
    std::string service_name{};
    std::string log_directory{"/var/log/nexigen"};
    std::uint64_t max_file_size_mb{20};
    std::uint32_t max_archive_files{5};
    core::LogLevel min_log_level_storage{core::LogLevel::Warning};
    std::uint32_t batch_flush_interval_ms{500};
    runtime::ThreadSpec main_thread{};
    [[nodiscard]] std::string to_string() const;
};

class ValidatedLogDaemonConfig {
public:
    [[nodiscard]] std::string_view service_name() const noexcept;
private:
    std::string service_name_;
    friend core::Result<ValidatedLogDaemonConfig>
    make_validated_log_daemon_config(const LogDaemonConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedLogDaemonConfig>
make_validated_log_daemon_config(const LogDaemonConfig& cfg,
                                 std::string_view* failure_field = nullptr) noexcept;
""",
    "logging/logger_options.hpp": """\
struct LoggerPolicyConfig {
    core::LogLevel initial_level{core::LogLevel::Info};
    std::uint32_t worker_poll_interval_us{1000U};
    SpamProtectionConfig spam_protection{};
    [[nodiscard]] std::string to_string() const;
};

struct LoggerOptions {
    core::LogLevel initial_log_level{core::LogLevel::Info};
};
""",
    "logging/rotation_config.hpp": """\
struct RotationConfig {
    RotationSchedule kind{RotationSchedule::Hourly};
    std::uint64_t custom_ns{0};
};

struct FileLogPolicy {
    RotationConfig rotation{};
    std::uint64_t max_file_size_bytes{104857600ULL};
    std::uint32_t max_files{0U};
    std::uint64_t max_total_bytes{0ULL};
    [[nodiscard]] std::string to_string() const;
};
""",
}

METRICS_HEADER = """\
struct MetricsConfig {
    LoggerPolicyConfig policy{};
    std::uint32_t port{};
    [[nodiscard]] std::string to_string() const;
};

class ValidatedMetricsConfig {
public:
    [[nodiscard]] std::uint32_t port() const noexcept;
private:
    std::uint32_t port_{};
    friend core::Result<ValidatedMetricsConfig>
    make_validated_metrics_config(const MetricsConfig&, std::string_view*) noexcept;
};

[[nodiscard]] core::Result<ValidatedMetricsConfig>
make_validated_metrics_config(const MetricsConfig& cfg,
                              std::string_view* failure_field = nullptr) noexcept;
"""
METRICS_ROWS = [
    ("metrics", "metrics/metrics_config.hpp", "MetricsConfig", "policy", "policy"),
    ("metrics", "metrics/metrics_config.hpp", "MetricsConfig", "port", "capacity"),
    ("metrics", "metrics/metrics_config.hpp", "ValidatedMetricsConfig", "-", "validated-config"),
]
METRICS_RULES = {
    "required_nested": {"MetricsConfig": ("policy",)},
    "forbidden_flat": {"MetricsConfig": frozenset({"background_cpus", "port_limit"})},
    "removed_headers": ("metrics/old_metrics_config.hpp",),
    "factories": {},
}

ADR_LEGACY_TEXT = """\
# ADR 0112: Logging config API

- **Status:** Accepted
- **Date:** 2026-12-26
- **Specs:** `logging/config-api`

The `logging-config-api` registry pins the public logging configuration surface.
"""

ADR_UNIFIED_TEXT = """\
# ADR 0114: Unified config API guardrail

- **Status:** Accepted
- **Date:** 2026-12-26
- **Specs:** `quality/config-api`

`quality/config-api.tsv` and `config-api` pin the public construction-config
surface across modules.
"""


def registry_text(rows: list[tuple[str, str, str, str, str]],
                  adr: str = ADR_LEGACY) -> str:
    lines = [VERSION, REGISTRY_HEADER]
    lines.extend(
        f"{module}\t{header}\t{type_name}\t{member}\t{role}\t{adr}"
        for module, header, type_name, member, role in rows)
    return "\n".join(lines) + "\n"


def load_gate_module() -> ModuleType:
    spec = importlib.util.spec_from_file_location("check_config_api", GATE)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load gate module from {GATE}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        for relative, content in HEADERS.items():
            self.write(f"include/nexigen/{relative}", content)
        self.write(f"docs/adr/{ADR_LEGACY}", ADR_LEGACY_TEXT)
        self.write(f"docs/adr/{ADR_UNIFIED}", ADR_UNIFIED_TEXT)
        self.registry()

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def header(self, relative: str) -> Path:
        return self.root / "include/nexigen" / relative

    def registry(self, rows: list[tuple[str, str, str, str, str]] | None = None,
                 *, adr: str = ADR_LEGACY, prefix: str | None = None) -> Path:
        text = registry_text(ROWS if rows is None else rows, adr)
        if prefix is not None:
            text = prefix + text
        return self.write("quality/config-api.tsv", text)

    def append_header(self, relative: str, content: str) -> None:
        path = self.header(relative)
        path.write_text(path.read_text(encoding="utf-8") + content, encoding="utf-8")

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *extra],
            capture_output=True, text=True, check=False, timeout=30)

    def run_gate_with_rules(
            self, module_rules: dict[str, dict[str, object]], *,
            report: bool = False) -> tuple[int, str]:
        module = load_gate_module()
        saved = dict(module.MODULE_RULES)
        try:
            module.MODULE_RULES.update(module_rules)
            buffer = io.StringIO()
            with contextlib.redirect_stdout(buffer):
                code = module.run(self.root, self.root / "quality/config-api.tsv", report)
            return code, buffer.getvalue()
        finally:
            module.MODULE_RULES.clear()
            module.MODULE_RULES.update(saved)


class ConfigApiGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_valid_registry_passes_with_report(self) -> None:
        # @scenario logging/config-api#Registry and gate validate the config surface
        # @scenario logging/config-api#Config field surface is registered
        fixture = self.fixture()
        result = fixture.run_gate("--report")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("config-api: ok", result.stdout)
        self.assertIn("modules=1", result.stdout)
        self.assertIn("types=10", result.stdout)
        self.assertIn("members=30", result.stdout)
        self.assertIn("raw_members=30", result.stdout)
        self.assertIn("validated_types=4", result.stdout)
        self.assertIn("headers=6", result.stdout)
        self.assertIn("module logging: types=10, members=30", result.stdout)
        self.assertIn("FileLoggerConfig: 7 member(s)", result.stdout)
        self.assertIn("ValidatedFileLoggerConfig: validated-config", result.stdout)
        first = fixture.run_gate("--report").stdout
        second = fixture.run_gate("--report").stdout
        self.assertEqual(first, second)

    def test_registry_schema_and_module_ownership(self) -> None:
        # @scenario quality/config-api#Registry schema and module ownership are validated
        fixture = self.fixture()
        self.assertEqual(fixture.run_gate().returncode, 0)

        # bad module token
        bad_module = self.fixture()
        bad_module.registry([("Logging!", "logging/file_logger.hpp",
                              "FileLoggerConfig", "app_name", "identity")])
        result = bad_module.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("module 'Logging!' must match", result.stdout)

        # module directory missing
        missing_module = self.fixture()
        missing_module.registry([("ghost", "ghost/ghost.hpp",
                                  "GhostConfig", "field", "policy")])
        result = missing_module.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("module 'ghost' directory not found under include/nexigen/",
                      result.stdout)

        # header not owned by declared module
        wrong_owner = self.fixture()
        wrong_owner.write("include/nexigen/other/file.hpp", "struct GhostConfig {};\n")
        wrong_owner.registry([("logging", "other/file.hpp",
                               "GhostConfig", "field", "policy")])
        result = wrong_owner.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("must be owned by module 'logging'", result.stdout)

    def test_logging_rows_migrate_without_loss(self) -> None:
        # @scenario quality/config-api#Logging rows migrate without loss
        text = (REPO_ROOT / "quality" / "config-api.tsv").read_text(encoding="utf-8")
        self.assertTrue(text.startswith(VERSION + "\n"))
        self.assertIn(REGISTRY_HEADER, text)
        rows: list[tuple[str, str, str, str, str, str]] = []
        for raw in text.splitlines():
            if not raw or raw.startswith("#"):
                continue
            cells = raw.split("\t")
            self.assertEqual(len(cells), 6, raw)
            rows.append(tuple(cells))
        logging_rows = [row for row in rows if row[0] == "logging"]
        metrics_rows = [row for row in rows if row[0] == "metrics"]
        tracing_rows = [row for row in rows if row[0] == "tracing"]
        chrono_rows = [row for row in rows if row[0] == "chrono"]
        com_rows = [row for row in rows if row[0] == "com"]
        app_rows = [row for row in rows if row[0] == "app"]
        self.assertEqual(len(logging_rows), 34)
        self.assertEqual(len(metrics_rows), 24)
        self.assertEqual(len(tracing_rows), 23)
        self.assertEqual(len(chrono_rows), 26)
        self.assertEqual(len(com_rows), 4)
        self.assertEqual(len(app_rows), 20)
        raw_rows = [row for row in logging_rows if row[4] != "validated-config"]
        validated_rows = [row for row in logging_rows if row[4] == "validated-config"]
        self.assertEqual(len(raw_rows), 30)
        self.assertEqual(len(validated_rows), 4)
        self.assertEqual({row[:5] for row in logging_rows}, {row for row in ROWS})
        self.assertTrue(all(row[5] == ADR_LEGACY for row in raw_rows))
        self.assertTrue(all(
            row[5] == "0113-validated-logger-config.md" for row in validated_rows))
        metrics_raw = [row for row in metrics_rows if row[4] != "validated-config"]
        metrics_validated = [row for row in metrics_rows if row[4] == "validated-config"]
        self.assertEqual(len(metrics_raw), 21)
        self.assertEqual(len(metrics_validated), 3)
        self.assertTrue(all(row[5] == "0115-metrics-config-api.md" for row in metrics_rows))
        self.assertTrue(all(row[5] == "0116-tracing-config-api.md" for row in tracing_rows))
        self.assertTrue(all(row[5] == "0117-chrono-config-api.md" for row in chrono_rows))
        self.assertTrue(all(row[5] == "0118-com-spool-config-api.md" for row in com_rows))
        self.assertTrue(
            all(row[5] == "0119-app-settings-validation.md" for row in app_rows))
        app_raw = [row for row in app_rows if row[4] != "validated-config"]
        app_validated = [row for row in app_rows if row[4] == "validated-config"]
        self.assertEqual(len(app_raw), 18)
        self.assertEqual(len(app_validated), 2)
        self.assertEqual([row[:5] for row in app_validated], [
            ("app", "app/supervision_settings.hpp", "ValidatedSupervisionSettings",
             "-", "validated-config"),
            ("app", "app/app_settings.hpp", "ValidatedAppSettings",
             "-", "validated-config"),
        ])
        self.assertEqual([row[:5] for row in com_rows], [
            ("com", "com/telemetry_spool_config.hpp", "TelemetrySpoolConfig",
             "path", "path"),
            ("com", "com/telemetry_spool_config.hpp", "TelemetrySpoolConfig",
             "max_bytes", "retention"),
            ("com", "com/telemetry_spool_config.hpp", "TelemetrySpoolConfig",
             "worker_thread", "placement"),
            ("com", "com/telemetry_spool_config.hpp", "ValidatedTelemetrySpoolConfig",
             "-", "validated-config"),
        ])
        result = subprocess.run(
            [sys.executable, str(GATE), "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("modules=6, types=35, members=116, raw_members=116, "
                      "validated_types=15, headers=17", result.stdout)
        self.assertIn("module logging: types=10, members=30, raw_members=30, "
                      "validated_types=4, headers=6", result.stdout)
        self.assertIn("module metrics: types=7, members=21, raw_members=21, "
                      "validated_types=3, headers=3", result.stdout)
        self.assertIn("module tracing: types=6, members=20, raw_members=20, "
                      "validated_types=3, headers=3", result.stdout)
        self.assertIn("module chrono: types=5, members=24, raw_members=24, "
                      "validated_types=2, headers=2", result.stdout)
        self.assertIn("module com: types=2, members=3, raw_members=3, "
                      "validated_types=1, headers=1", result.stdout)
        self.assertIn("module app: types=5, members=18, raw_members=18, "
                      "validated_types=2, headers=2", result.stdout)

    def test_metrics_module_rules_enforced(self) -> None:
        # @scenario metrics/config-api#Validated metrics types live in existing headers
        # @scenario metrics/config-api#Validated types expose no public data fields
        # @scenario metrics/config-api#Guardrail covers metrics raw and validated types
        fixture = self.fixture()
        headers = (
            "metrics/metric_provider_config.hpp",
            "metrics/metric_daemon_config.hpp",
            "metrics/iceoryx2_metric_sink_config.hpp",
        )
        for header in headers:
            fixture.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        fixture.write("docs/adr/0115-metrics-config-api.md",
                      (REPO_ROOT / "docs/adr/0115-metrics-config-api.md").read_text(
                          encoding="utf-8"))
        metrics_rows = [
            row[:5] for row in [
                tuple(line.split("\t")) for line in
                (REPO_ROOT / "quality/config-api.tsv").read_text(encoding="utf-8").splitlines()
                if line.startswith("metrics\t")
            ]
        ]
        fixture.registry(ROWS + metrics_rows, adr=ADR_UNIFIED)
        # keep ADR 0115 accepted for metrics rows; registry() uses one ADR for all rows
        fixture.registry(ROWS, adr=ADR_LEGACY)
        text = fixture.registry(ROWS + metrics_rows, adr=ADR_UNIFIED).read_text()
        lines = []
        for line in text.splitlines():
            if line.startswith("metrics\t"):
                cells = line.split("\t")
                cells[5] = "0115-metrics-config-api.md"
                line = "\t".join(cells)
            lines.append(line)
        fixture.write("quality/config-api.tsv", "\n".join(lines) + "\n")
        code, output = fixture.run_gate_with_rules(
            {"metrics": load_gate_module().MODULE_RULES["metrics"]}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("module metrics: types=7, members=21, raw_members=21, "
                      "validated_types=3, headers=3", output)

        # Forbidden flattened capacity field fails closed.
        flat = self.fixture()
        for header in headers:
            flat.write(f"include/nexigen/{header}",
                       (REPO_ROOT / "include/nexigen" / header).read_text(encoding="utf-8"))
        flat.write("docs/adr/0115-metrics-config-api.md",
                   (REPO_ROOT / "docs/adr/0115-metrics-config-api.md").read_text(
                       encoding="utf-8"))
        flat.registry(ROWS + metrics_rows, adr=ADR_UNIFIED)
        text = flat.registry(ROWS + metrics_rows, adr=ADR_UNIFIED).read_text().splitlines()
        patched = []
        for line in text:
            if line.startswith("metrics\t"):
                cells = line.split("\t")
                cells[5] = "0115-metrics-config-api.md"
                line = "\t".join(cells)
            patched.append(line)
        flat.write("quality/config-api.tsv", "\n".join(patched) + "\n")
        path = flat.header("metrics/metric_provider_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    MetricCapacityConfig capacity{};\n",
            "    MetricCapacityConfig capacity{};\n    std::uint32_t max_counters{};\n"),
            encoding="utf-8")
        flat.registry(ROWS + metrics_rows + [
            ("metrics", "metrics/metric_provider_config.hpp", "MetricProviderConfig",
             "max_counters", "capacity")], adr=ADR_UNIFIED)
        # Rewrite the metrics ADR reference for the last row.
        lines = flat.registry(ROWS + metrics_rows + [
            ("metrics", "metrics/metric_provider_config.hpp", "MetricProviderConfig",
             "max_counters", "capacity")], adr=ADR_UNIFIED).read_text().splitlines()
        fixed = []
        for line in lines:
            if line.startswith("metrics\t"):
                cells = line.split("\t")
                cells[5] = "0115-metrics-config-api.md"
                line = "\t".join(cells)
            fixed.append(line)
        flat.write("quality/config-api.tsv", "\n".join(fixed) + "\n")
        code, output = flat.run_gate_with_rules(
            {"metrics": load_gate_module().MODULE_RULES["metrics"]})
        self.assertEqual(code, 1, output)
        self.assertIn("flattened duplicate field is forbidden", output)

        # Missing required nested capacity fails closed.
        missing = self.fixture()
        for header in headers:
            missing.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        missing.write("docs/adr/0115-metrics-config-api.md",
                      (REPO_ROOT / "docs/adr/0115-metrics-config-api.md").read_text(
                          encoding="utf-8"))
        missing_rows = [row for row in metrics_rows
                        if not (row[2] == "MetricProviderConfig" and row[3] == "capacity")]
        lines = registry_text(ROWS + missing_rows, ADR_LEGACY).splitlines()
        fixed = []
        for line in lines:
            if line.startswith("metrics\t"):
                cells = line.split("\t")
                cells[5] = "0115-metrics-config-api.md"
                line = "\t".join(cells)
            fixed.append(line)
        missing.write("quality/config-api.tsv", "\n".join(fixed) + "\n")
        path = missing.header("metrics/metric_provider_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    MetricCapacityConfig capacity{};\n", ""), encoding="utf-8")
        code, output = missing.run_gate_with_rules(
            {"metrics": load_gate_module().MODULE_RULES["metrics"]})
        self.assertEqual(code, 1, output)
        self.assertIn("required nested policy member is missing", output)
        self.assertIn("member=capacity", output)

    def test_extra_member_fails_closed(self) -> None:
        # @scenario logging/config-api#New public config field fails closed
        fixture = self.fixture()
        path = fixture.header("logging/file_logger.hpp")
        text = path.read_text(encoding="utf-8").replace(
            "    runtime::ThreadSpec worker_thread{};\n",
            "    runtime::ThreadSpec worker_thread{};\n"
            "    std::uint32_t surprise{};\n")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/file_logger.hpp", result.stdout)
        self.assertIn("FileLoggerConfig", result.stdout)
        self.assertIn("surprise", result.stdout)
        self.assertIn("is not registered", result.stdout)

    def test_missing_and_renamed_member_fail(self) -> None:
        # @scenario quality/config-api#Fixture test covers migrated and new failure modes
        fixture = self.fixture()
        path = fixture.header("logging/console_logger.hpp")
        text = path.read_text(encoding="utf-8").replace("policy{", "renamed_policy{")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/console_logger.hpp", result.stdout)
        self.assertIn("ConsoleLoggerConfig", result.stdout)
        self.assertIn("member=policy", result.stdout)
        self.assertIn("member=renamed_policy", result.stdout)

    def test_flattened_duplicate_field_rejected(self) -> None:
        # @scenario quality/config-api#Logging nested-policy rules stay enforced
        fixture = self.fixture()
        path = fixture.header("logging/file_logger.hpp")
        text = path.read_text(encoding="utf-8").replace(
            "    FileLogPolicy file{};\n",
            "    FileLogPolicy file{};\n    std::uint32_t background_cpus{};\n"
            "    std::uint32_t max_files{};\n")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/file_logger.hpp", result.stdout)
        self.assertIn("FileLoggerConfig", result.stdout)
        self.assertIn("member=background_cpus", result.stdout)
        self.assertIn("flattened duplicate", result.stdout)
        self.assertIn("member=max_files", result.stdout)

    def test_missing_nested_policy_member_rejected(self) -> None:
        fixture = self.fixture()
        rows = [row for row in ROWS
                if not (row[2] == "FileLoggerConfig" and row[3] == "file")]
        fixture.registry(rows)
        path = fixture.header("logging/file_logger.hpp")
        text = path.read_text(encoding="utf-8").replace("    FileLogPolicy file{};\n", "")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("FileLoggerConfig", result.stdout)
        self.assertIn("member=file", result.stdout)
        self.assertIn("required nested policy member is missing", result.stdout)

    def test_old_config_header_present_rejected(self) -> None:
        # @scenario quality/config-api#Removed header rule is enforced per module
        fixture = self.fixture()
        fixture.write("include/nexigen/logging/file_logger_config.hpp",
                      "// removed compatibility header\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("include/nexigen/logging/file_logger_config.hpp", result.stdout)
        self.assertIn("removed config header present", result.stdout)

        metrics = self.fixture()
        metrics.write("include/nexigen/metrics/metrics_config.hpp", METRICS_HEADER)
        metrics.registry(ROWS + METRICS_ROWS, adr=ADR_UNIFIED)
        metrics.write("include/nexigen/metrics/old_metrics_config.hpp",
                      "// removed metrics header\n")
        code, output = metrics.run_gate_with_rules({"metrics": METRICS_RULES})
        self.assertEqual(code, 1, output)
        self.assertIn("config-api: metrics:", output)
        self.assertIn("include/nexigen/metrics/old_metrics_config.hpp", output)
        self.assertIn("removed config header present", output)

    def test_second_module_rules_data_driven(self) -> None:
        # @scenario quality/config-api#New module rules are data-driven
        fixture = self.fixture()
        fixture.write("include/nexigen/metrics/metrics_config.hpp", METRICS_HEADER)
        fixture.registry(ROWS + METRICS_ROWS, adr=ADR_UNIFIED)
        code, output = fixture.run_gate_with_rules(
            {"metrics": METRICS_RULES}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("modules=2", output)
        self.assertIn("module logging: types=10, members=30, raw_members=30, "
                      "validated_types=4, headers=6", output)
        self.assertIn("module metrics: types=2, members=2, raw_members=2, "
                      "validated_types=1, headers=1", output)
        self.assertIn("metrics: metrics/metrics_config.hpp MetricsConfig: 2 member(s)",
                      output)

        # second module forbidden-flat rule rejects a flattened field
        flat = self.fixture()
        flat_header = METRICS_HEADER.replace(
            "    std::uint32_t port{};\n",
            "    std::uint32_t port{};\n    std::uint32_t background_cpus{};\n")
        flat.write("include/nexigen/metrics/metrics_config.hpp", flat_header)
        flat_rows = list(ROWS + METRICS_ROWS) + [
            ("metrics", "metrics/metrics_config.hpp", "MetricsConfig",
             "background_cpus", "placement"),
        ]
        flat.registry(flat_rows, adr=ADR_UNIFIED)
        code, output = flat.run_gate_with_rules({"metrics": METRICS_RULES})
        self.assertEqual(code, 1, output)
        self.assertIn("config-api: metrics:", output)
        self.assertIn("metrics/metrics_config.hpp", output)
        self.assertIn("member=background_cpus", output)
        self.assertIn("flattened duplicate field is forbidden", output)

        # second module required-nested rule rejects a missing nested member
        nested = self.fixture()
        nested_header = METRICS_HEADER.replace("    LoggerPolicyConfig policy{};\n", "")
        nested.write("include/nexigen/metrics/metrics_config.hpp", nested_header)
        nested_rows = [row for row in ROWS + METRICS_ROWS
                       if not (row[0] == "metrics" and row[3] == "policy")]
        nested.registry(nested_rows, adr=ADR_UNIFIED)
        code, output = nested.run_gate_with_rules({"metrics": METRICS_RULES})
        self.assertEqual(code, 1, output)
        self.assertIn("config-api: metrics:", output)
        self.assertIn("member=policy", output)
        self.assertIn("required nested policy member is missing", output)

    def test_stale_row_and_unknown_type_or_header_fail(self) -> None:
        # @scenario quality/config-api#Duplicate or stale rows fail
        fixture = self.fixture()
        fixture.registry(ROWS + [
            ("logging", "logging/file_logger.hpp", "FileLoggerConfig",
             "ghost_field", "policy"),
        ])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/file_logger.hpp", result.stdout)
        self.assertIn("FileLoggerConfig", result.stdout)
        self.assertIn("member=ghost_field", result.stdout)
        self.assertIn("missing or stale", result.stdout)

        fixture = self.fixture()
        fixture.registry(ROWS + [
            ("logging", "logging/file_logger.hpp", "GhostConfig", "field", "policy"),
        ])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("type=GhostConfig", result.stdout)
        self.assertIn("struct definition not found", result.stdout)

        fixture = self.fixture()
        fixture.registry([("logging", "logging/ghost.hpp", "GhostConfig",
                           "field", "policy")])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/ghost.hpp", result.stdout)
        self.assertIn("not found under include/nexigen/", result.stdout)

    def test_malformed_registry_forms_fail(self) -> None:
        cases = [
            ("wrong version", "first non-empty line must be",
             lambda f: f.registry(
                 prefix="# config_api 2\n" +
                 "# module\theader\ttype\tmember\trole\tadr\n")),
            ("bad row shape", "expected 6 tab-separated fields",
             lambda f: f.write(
                 "quality/config-api.tsv",
                 VERSION + "\n" + REGISTRY_HEADER + "\n" +
                 "\t".join(ROWS[0][:3]) + "\n")),
            ("bad role", "role 'Policy!'", lambda f: f.registry(
                [row[:4] + ("Policy!",) for row in ROWS[:1]])),
            ("duplicate row", "duplicate row", lambda f: f.registry(ROWS + [ROWS[0]])),
            ("surrounding whitespace", "surrounding whitespace",
             lambda f: f.registry(
                 [(row[0], row[1], row[2], row[3], row[4] + " ")
                  for row in ROWS[:1]])),
        ]
        for label, expected, mutate in cases:
            with self.subTest(case=label):
                fixture = self.fixture()
                mutate(fixture)
                result = fixture.run_gate()
                self.assertEqual(result.returncode, 1,
                                 result.stdout + result.stderr)
                self.assertIn(expected, result.stdout)

    def test_malformed_or_stale_adr_fails(self) -> None:
        fixture = self.fixture()
        fixture.registry(ROWS, adr="not-an-adr")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("is not a docs/adr file name", result.stdout)

        fixture = self.fixture()
        fixture.registry(ROWS, adr="0112-missing.md")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("not found under docs/adr/", result.stdout)

        fixture = self.fixture()
        fixture.write(f"docs/adr/{ADR_LEGACY}",
                      "# ADR 0112\n\n- **Status:** Proposed\n\n"
                      "The `logging-config-api` registry.\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("is not Accepted", result.stdout)

        fixture = self.fixture()
        fixture.write(f"docs/adr/{ADR_LEGACY}",
                      "# ADR 0112\n\n- **Status:** Accepted\n\nunrelated text\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("does not mention config-api", result.stdout)

        # unified ADR naming is accepted too
        fixture = self.fixture()
        fixture.registry(ROWS, adr=ADR_UNIFIED)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_validated_type_violations_fail_closed(self) -> None:
        # @scenario app/validated-settings#Validated types expose no public data fields
        # @scenario logging/validated-config#Guardrail registry v2 tracks validated types
        # @scenario quality/config-api#Validated config records enforce immutability
        # @scenario quality/config-api#Validated type without factory fails
        # public data member
        fixture = self.fixture()
        path = fixture.header("logging/file_logger.hpp")
        text = path.read_text(encoding="utf-8").replace(
            "    std::string app_name_;\n",
            "    std::string app_name_;\n    std::uint32_t surprise{};\n")
        text = text.replace(
            "    std::string app_name_;\n    std::uint32_t surprise{};\n",
            "    std::string app_name_;\n")
        text = text.replace(
            "public:\n    ValidatedFileLoggerConfig(const ValidatedFileLoggerConfig&) = default;",
            "public:\n    std::uint32_t surprise{};\n"
            "    ValidatedFileLoggerConfig(const ValidatedFileLoggerConfig&) = default;")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public data member is forbidden on a validated type", result.stdout)
        self.assertIn("surprise", result.stdout)

        # public setter
        fixture = self.fixture()
        path = fixture.header("logging/console_logger.hpp")
        text = path.read_text(encoding="utf-8").replace(
            "    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept;",
            "    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept;\n"
            "    void set_policy(const LoggerPolicyConfig& value) noexcept;")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public setter is forbidden on a validated type", result.stdout)
        self.assertIn("set_policy", result.stdout)

        # mutable storage and missing factory
        fixture = self.fixture()
        path = fixture.header("logging/iceoryx2_logger.hpp")
        text = path.read_text(encoding="utf-8").replace(
            "    std::string service_name_;\n",
            "    mutable std::string service_name_;\n")
        text = text.replace(
            "make_validated_iceoryx2_logger_config", "other_factory")
        path.write_text(text, encoding="utf-8")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("mutable storage is forbidden on a validated type", result.stdout)
        self.assertIn("missing factory declaration", result.stdout)

        # '-' member only on validated-config role; validated role requires '-'
        fixture = self.fixture()
        rows = list(ROWS)
        rows[0] = (rows[0][0], rows[0][1], rows[0][2], "-", rows[0][4])
        fixture.registry(rows)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("allowed only with role validated-config", result.stdout)

        fixture = self.fixture()
        rows = list(ROWS)
        rows[-1] = (rows[-1][0], rows[-1][1], rows[-1][2],
                    "service_name", rows[-1][4])
        fixture.registry(rows)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("validated-config requires member '-'", result.stdout)

    def test_headers_and_plumbing_consolidated(self) -> None:
        # @scenario logging/config-api#Config headers merge into owning logger headers
        # @scenario logging/config-api#Inline plumbing leaves public headers
        for removed in (
                "include/nexigen/logging/file_logger_config.hpp",
                "include/nexigen/logging/console_logger_config.hpp",
                "include/nexigen/logging/iceoryx2_logger_config.hpp"):
            self.assertFalse((REPO_ROOT / removed).exists(), removed)
        owners = {
            "include/nexigen/logging/file_logger.hpp": "struct FileLoggerConfig",
            "include/nexigen/logging/console_logger.hpp": "struct ConsoleLoggerConfig",
            "include/nexigen/logging/iceoryx2_logger.hpp": "struct Iceoryx2LoggerConfig",
            "include/nexigen/logging/log_daemon_config.hpp": "struct LogDaemonConfig",
        }
        for relative, declaration in owners.items():
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            self.assertIn(declaration, text, relative)
        for cmake in ("src/logging/CMakeLists.txt", "src/logging/com/CMakeLists.txt"):
            text = (REPO_ROOT / cmake).read_text(encoding="utf-8")
            for removed in ("file_logger_config.hpp", "console_logger_config.hpp",
                            "iceoryx2_logger_config.hpp"):
                self.assertNotIn(removed, text, f"{cmake}: {removed}")
        cold = (REPO_ROOT / "include/nexigen/logging/logger_cold_path.hpp").read_text(
            encoding="utf-8")
        self.assertNotIn("throttle_error", cold)
        self.assertIn("map_settings", cold)
        validation = (REPO_ROOT / "src/logging/logger_config_validation.hpp").read_text(
            encoding="utf-8")
        self.assertIn("throttle_error", validation)
        self.assertIn("file_logger_config_error", validation)
        self.assertIn("log_daemon_config_error", validation)
        for removed_helper in ("apply_common_settings", "effective_worker_thread",
                               "background_thread_spec"):
            self.assertNotIn(removed_helper, cold)
        file_header = (REPO_ROOT / "include/nexigen/logging/file_logger.hpp").read_text(
            encoding="utf-8")
        self.assertNotIn("apply_to(const Settings& settings, FileLoggerConfig& out) noexcept {",
                         file_header)
        self.assertIn("apply_to(const Settings& settings, FileLoggerConfig& out) noexcept;",
                      file_header)

    def test_public_surface_ceilings_lowered(self) -> None:
        # @scenario logging/config-api#Public surface ceilings are lowered
        budget = (REPO_ROOT / "quality/build-budget.tsv").read_text(encoding="utf-8")
        rows = {}
        for line in budget.splitlines():
            if not line or line.startswith("#"):
                continue
            cells = line.split("\t")
            rows[cells[0]] = cells
        self.assertEqual(rows["public_headers"][1], "577")
        self.assertEqual(rows["public_headers"][4], ADR_LEGACY)
        self.assertEqual(rows["header_ratio"][4], ADR_LEGACY)
        self.assertAlmostEqual(float(rows["header_ratio"][1]), 577.0 / 508.0, places=3)
        spec = (REPO_ROOT / "openspec/specs/quality/public-surface/spec.md").read_text(
            encoding="utf-8")
        self.assertIn("at most 577", spec)
        adr = (REPO_ROOT / "docs/adr" / ADR_LEGACY).read_text(encoding="utf-8")
        self.assertIn("public_headers", adr)
        self.assertIn("577", adr)
        self.assertIn("header_ratio", adr)
        self.assertIn("1.1358267716535433", adr)

    def test_closure_and_install_gates_green(self) -> None:
        # @scenario logging/config-api#Closure and install gates remain green
        for script in ("check_header_closure.py", "check_header_size.py",
                       "check_public_surface.py"):
            result = subprocess.run(
                [sys.executable, str(REPO_ROOT / "cmake" / script),
                 "--root", str(REPO_ROOT)],
                capture_output=True, text=True, check=False, timeout=60)
            self.assertEqual(result.returncode, 0,
                             script + ": " + result.stdout + result.stderr)
        for cmake in ("src/logging/CMakeLists.txt", "src/logging/com/CMakeLists.txt"):
            text = (REPO_ROOT / cmake).read_text(encoding="utf-8")
            for removed in ("file_logger_config.hpp", "console_logger_config.hpp",
                            "iceoryx2_logger_config.hpp"):
                self.assertNotIn(removed, text)

    def test_traceability_and_scenario_map_binding(self) -> None:
        # @scenario logging/config-api#Traceability and scenario map bind the change
        # @scenario logging/validated-config#Traceability and scenario map bind the capability
        # @scenario quality/config-api#Logging traceability stays green after rename
        # @scenario quality/config-api#Traceability and scenario map bind the capability
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("logging/config-api\t", trace)
        self.assertIn("logging/validated-config\t", trace)
        self.assertIn("quality/config-api\t", trace)
        for test_id in ("nexigen_config_api_gate", "nexigen_config_api_gate_selftest"):
            self.assertIn(test_id, trace)
        self.assertNotIn("nexigen_logging_config_api_gate", trace)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("logging/config-api\t")), None)
        self.assertIsNotNone(row)
        if row is not None:
            cells = row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
        validated_row = next((line for line in risk.splitlines()
                              if line.startswith("logging/validated-config\t")), None)
        self.assertIsNotNone(validated_row)
        if validated_row is not None:
            cells = validated_row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("22/22", validated_row)
        new_row = next((line for line in risk.splitlines()
                        if line.startswith("quality/config-api\t")), None)
        self.assertIsNotNone(new_row)
        if new_row is not None:
            cells = new_row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("16/16", new_row)
        self.assertTrue((REPO_ROOT / "quality/ratchet.tsv").is_file())

    def test_metrics_traceability_and_docs(self) -> None:
        # @scenario metrics/config-api#Traceability and scenario map bind metrics capability
        # @scenario metrics/config-api#ADR, docs and verification close metrics wave
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("metrics/config-api\t", trace)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("metrics/config-api\t")), None)
        self.assertIsNotNone(row)
        if row is not None:
            cells = row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("20/20", row)
        adr = (REPO_ROOT / "docs/adr/0115-metrics-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("config-api", adr)
        self.assertIn("json-schema-contracts", adr)
        self.assertIn("Rejected alternatives", adr)
        for schema_id in ("metric-provider-config", "metric-daemon-config",
                          "iceoryx2-metric-sink-config"):
            self.assertIn(schema_id, adr)
        doc = (REPO_ROOT / "docs/agents/metrics-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("MetricCapacityConfig", doc)
        self.assertIn("ValidatedMetricProviderConfig", doc)
        self.assertIn("config-api.tsv", doc)
        self.assertIn("check_config_api.py", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("MetricCapacityConfig", rules)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("metrics-config-validation", changelog)
        for glossary in ("GLOSSARY.md", "GLOSSARY_RUS.md"):
            text = (REPO_ROOT / glossary).read_text(encoding="utf-8")
            self.assertIn("MetricCapacityConfig", text)
            self.assertIn("ValidatedMetricProviderConfig", text)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("metrics-config-api.md", agents)

    def test_old_gate_and_test_removed_cleanly(self) -> None:
        # @scenario quality/config-api#Old gate and test are removed cleanly
        for removed in ("cmake/check_logging_config_api.py",
                        "quality/logging-config-api.tsv",
                        "tests/quality/logging_config_api_gate_test.py"):
            self.assertFalse((REPO_ROOT / removed).exists(), removed)
        for added in ("cmake/check_config_api.py",
                      "quality/config-api.tsv",
                      "tests/quality/config_api_gate_test.py"):
            self.assertTrue((REPO_ROOT / added).is_file(), added)
        runner = (REPO_ROOT / "cmake/quality_gate_runner.py").read_text(
            encoding="utf-8")
        self.assertIn("check_config_api", runner)
        self.assertNotIn("check_logging_config_api", runner)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertNotIn("nexigen_logging_config_api_gate", cmake)
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertNotIn("nexigen_logging_config_api_gate", trace)

    def test_adr_rules_and_docs_record_consolidation(self) -> None:
        # @scenario logging/config-api#ADR, rules and docs record the API consolidation
        # @scenario logging/validated-config#Rule and ADR record parse-don't-validate construction
        # @scenario quality/config-api#Rule and docs describe module rule-table workflow
        adr = (REPO_ROOT / "docs/adr" / ADR_LEGACY).read_text(encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("logging/config-api", adr)
        self.assertIn("legacy", adr.lower())
        self.assertIn("Rejected alternatives", adr)
        unified_adr = (REPO_ROOT / "docs/adr" / ADR_UNIFIED).read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", unified_adr)
        self.assertIn("config-api", unified_adr)
        self.assertIn("MODULE_RULES", unified_adr)
        self.assertIn("Rejected alternatives", unified_adr)
        doc = (REPO_ROOT / "docs/agents/config-api.md").read_text(encoding="utf-8")
        self.assertIn("quality/config-api.tsv", doc)
        self.assertIn("MODULE_RULES", doc)
        self.assertIn("validated-config", doc)
        self.assertIn("logging", doc)
        logging_doc = (REPO_ROOT / "docs/agents/logging-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", logging_doc)
        self.assertIn("FileLogPolicy", logging_doc)
        self.assertIn("worker_thread", logging_doc)
        self.assertIn("config-api.tsv", logging_doc)
        self.assertIn("check_config_api.py", logging_doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("| 7.9 |", rules)
        self.assertIn("quality/config-api.tsv", rules)
        self.assertIn("check_config_api.py", rules)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("config-api.md", agents)
        self.assertIn("check_config_api.py", agents)
        gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(
            encoding="utf-8")
        self.assertIn("check_config_api.py", gates)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("logging-config-encapsulation", changelog)
        self.assertIn("config-api-guardrail", changelog)
        glossary = (REPO_ROOT / "GLOSSARY.md").read_text(encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", glossary)
        self.assertIn("FileLogPolicy", glossary)
        self.assertIn("config-api.tsv", glossary)
        glossary_ru = (REPO_ROOT / "GLOSSARY_RUS.md").read_text(encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", glossary_ru)
        self.assertIn("config-api.tsv", glossary_ru)
        for relative in ("docs/thread-management.md", "docs/observe.md",
                         "docs/exec-manifest.md", "docs/articles/logging.md"):
            self.assertTrue((REPO_ROOT / relative).is_file())

    def test_documentation_and_generated_records_stay_synchronized(self) -> None:
        # @scenario logging/validated-config#Documentation and generated records stay synchronized
        # @scenario quality/config-api#Facts and archived records stay synchronized
        for script in ("check_architecture_docs.py", "check_docs_links.py"):
            result = subprocess.run(
                [sys.executable, str(REPO_ROOT / "cmake" / script),
                 "--root", str(REPO_ROOT)],
                capture_output=True, text=True, check=False, timeout=120)
            self.assertEqual(result.returncode, 0,
                             script + ": " + result.stdout + result.stderr)
        archive = sorted(
            (REPO_ROOT / "openspec/changes/archive").glob("*-config-api-guardrail"))
        if archive:
            change_dir = archive[0]
        else:
            change_dir = REPO_ROOT / "openspec/changes/config-api-guardrail"
        facts = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake/check_architecture_docs.py"),
             "--root", str(REPO_ROOT), "--check-change-facts", str(change_dir)],
            capture_output=True, text=True, check=False, timeout=120)
        self.assertEqual(facts.returncode, 0, facts.stdout + facts.stderr)
        doc = (REPO_ROOT / "docs/agents/validated-logger-config.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedFileLoggerConfig", doc)
        self.assertIn("make_validated_file_logger_config", doc)
        self.assertIn("config-api.tsv", doc)
        self.assertIn("check_config_api.py", doc)
        glossary = (REPO_ROOT / "GLOSSARY.md").read_text(encoding="utf-8")
        self.assertIn("ValidatedFileLoggerConfig", glossary)
        glossary_ru = (REPO_ROOT / "GLOSSARY_RUS.md").read_text(encoding="utf-8")
        self.assertIn("ValidatedFileLoggerConfig", glossary_ru)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("validated-logger-config", changelog)
        for schema in ("file-logger-config", "console-logger-config",
                       "iceoryx2-logger-config", "log-daemon-config"):
            self.assertTrue((REPO_ROOT / f"schemas/config/{schema}.schema.json").is_file())
        self.assertTrue((REPO_ROOT / "src/logging/generated/json_schema_validation.hpp").is_file())

    def test_canonical_verification_pipeline_wired(self) -> None:
        # @scenario logging/validated-config#Canonical verification passes sequentially
        # @scenario quality/config-api#Canonical verification passes sequentially
        validate = (REPO_ROOT / "scripts/validate.sh").read_text(encoding="utf-8")
        self.assertIn("--tier", validate)
        self.assertIn("--j", validate)
        matrix = (REPO_ROOT / "scripts/run-test-matrix.sh").read_text(encoding="utf-8")
        self.assertIn("quality/test-matrix.tsv", matrix)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("-j 64", agents)
        self.assertIn("scripts/run-test-matrix.sh", agents)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for name in ("nexigen_logging_tests", "nexigen_logging_com_tests",
                     "nexigen_json_schema_conformance_tests",
                     "nexigen_config_api_gate",
                     "nexigen_config_api_gate_selftest"):
            self.assertIn(name, cmake)
        self.assertNotIn("nexigen_logging_config_api_gate", cmake)

    def test_tracing_module_rules_and_docs(self) -> None:
        # @scenario tracing/config-api#Validated tracing types live in existing headers
        # @scenario tracing/config-api#Validated types expose no public data fields
        # @scenario tracing/config-api#Guardrail covers tracing raw and validated types
        # @scenario tracing/config-api#Traceability and scenario map bind tracing capability
        # @scenario tracing/config-api#ADR, docs and verification close tracing wave
        fixture = self.fixture()
        headers = (
            "tracing/tracer_provider_config.hpp",
            "tracing/trace_daemon_config.hpp",
            "tracing/iceoryx2_trace_sink_config.hpp",
        )
        for header in headers:
            fixture.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        fixture.write("docs/adr/0116-tracing-config-api.md",
                      (REPO_ROOT / "docs/adr/0116-tracing-config-api.md").read_text(
                          encoding="utf-8"))
        registry_lines = (REPO_ROOT / "quality/config-api.tsv").read_text(
            encoding="utf-8").splitlines()
        tracing_lines = [line for line in registry_lines if line.startswith("tracing\t")]
        self.assertEqual(len(tracing_lines), 23)
        text_lines = [VERSION, REGISTRY_HEADER]
        text_lines.extend(
            f"{module}\t{header}\t{type_name}\t{member}\t{role}\t{ADR_LEGACY}"
            for module, header, type_name, member, role in ROWS)
        text_lines.extend(tracing_lines)
        fixture.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        code, output = fixture.run_gate_with_rules(
            {"tracing": load_gate_module().MODULE_RULES["tracing"]}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("module tracing: types=6, members=20, raw_members=20, "
                      "validated_types=3, headers=3", output)
        self.assertIn("tracing: tracing/tracer_provider_config.hpp "
                      "TracerProviderConfig: 5 member(s)", output)
        self.assertIn("tracing: tracing/trace_daemon_config.hpp "
                      "ValidatedTraceDaemonConfig: validated-config", output)

        # Forbidden flattened placement field fails closed.
        flat = self.fixture()
        for header in headers:
            flat.write(f"include/nexigen/{header}",
                       (REPO_ROOT / "include/nexigen" / header).read_text(
                           encoding="utf-8"))
        flat.write("docs/adr/0116-tracing-config-api.md",
                   (REPO_ROOT / "docs/adr/0116-tracing-config-api.md").read_text(
                       encoding="utf-8"))
        flat.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = flat.header("tracing/tracer_provider_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    nexigen::runtime::CpuSet background_cpus{};\n",
            "    nexigen::runtime::CpuSet background_cpus{};\n"
            "    nexigen::runtime::ThreadSpec bg_cpu_affinity{};\n"),
            encoding="utf-8")
        extra_lines = text_lines + [
            "tracing\ttracing/tracer_provider_config.hpp\tTracerProviderConfig"
            "\tbg_cpu_affinity\tplacement\t0116-tracing-config-api.md"]
        flat.write("quality/config-api.tsv", "\n".join(extra_lines) + "\n")
        code, output = flat.run_gate_with_rules(
            {"tracing": load_gate_module().MODULE_RULES["tracing"]})
        self.assertEqual(code, 1, output)
        self.assertIn("flattened duplicate field is forbidden", output)
        self.assertIn("bg_cpu_affinity", output)

        # Public data member on a validated type fails closed.
        public = self.fixture()
        for header in headers:
            public.write(f"include/nexigen/{header}",
                         (REPO_ROOT / "include/nexigen" / header).read_text(
                             encoding="utf-8"))
        public.write("docs/adr/0116-tracing-config-api.md",
                     (REPO_ROOT / "docs/adr/0116-tracing-config-api.md").read_text(
                         encoding="utf-8"))
        public.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = public.header("tracing/trace_daemon_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    ValidatedTraceDaemonConfig(const ValidatedTraceDaemonConfig&) = default;\n",
            "    std::uint32_t surprise{};\n"
            "    ValidatedTraceDaemonConfig(const ValidatedTraceDaemonConfig&) = default;\n"),
            encoding="utf-8")
        code, output = public.run_gate_with_rules(
            {"tracing": load_gate_module().MODULE_RULES["tracing"]})
        self.assertEqual(code, 1, output)
        self.assertIn("public data member is forbidden on a validated type", output)
        self.assertIn("surprise", output)

        # Missing validated factory fails closed.
        factory = self.fixture()
        for header in headers:
            factory.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        factory.write("docs/adr/0116-tracing-config-api.md",
                      (REPO_ROOT / "docs/adr/0116-tracing-config-api.md").read_text(
                          encoding="utf-8"))
        factory.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = factory.header("tracing/tracer_provider_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "make_validated_tracer_provider_config", "other_factory"),
            encoding="utf-8")
        code, output = factory.run_gate_with_rules(
            {"tracing": load_gate_module().MODULE_RULES["tracing"]})
        self.assertEqual(code, 1, output)
        self.assertIn("missing factory declaration", output)

        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("tracing/config-api\t", trace)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("tracing/config-api\t")), None)
        self.assertIsNotNone(row)
        if row is not None:
            cells = row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("20/20", row)
        adr = (REPO_ROOT / "docs/adr/0116-tracing-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("config-api", adr)
        self.assertIn("json-schema-contracts", adr)
        self.assertIn("Rejected alternatives", adr)
        for schema_id in ("tracer-provider-config", "trace-daemon-config",
                          "iceoryx2-trace-sink-config"):
            self.assertIn(schema_id, adr)
        doc = (REPO_ROOT / "docs/agents/tracing-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedTracerProviderConfig", doc)
        self.assertIn("config-api.tsv", doc)
        self.assertIn("check_config_api.py", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedTracerProviderConfig", rules)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("tracing-config-validation", changelog)
        for glossary in ("GLOSSARY.md", "GLOSSARY_RUS.md"):
            text = (REPO_ROOT / glossary).read_text(encoding="utf-8")
            self.assertIn("ValidatedTracerProviderConfig", text)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("tracing-config-api.md", agents)

    def test_chrono_module_rules_and_docs(self) -> None:
        # @scenario chrono/config-api#Guardrail covers chrono raw and validated types
        # @scenario chrono/config-api#Traceability and scenario map bind chrono capability
        # @scenario chrono/config-api#ADR, docs and verification close chrono wave
        fixture = self.fixture()
        headers = (
            "chrono/provider_config.hpp",
            "chrono/time_base_daemon_config.hpp",
        )
        for header in headers:
            fixture.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        fixture.write("docs/adr/0117-chrono-config-api.md",
                      (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
                          encoding="utf-8"))
        registry_lines = (REPO_ROOT / "quality/config-api.tsv").read_text(
            encoding="utf-8").splitlines()
        chrono_lines = [line for line in registry_lines if line.startswith("chrono\t")]
        self.assertEqual(len(chrono_lines), 26)
        text_lines = [VERSION, REGISTRY_HEADER]
        text_lines.extend(
            f"{module}\t{header}\t{type_name}\t{member}\t{role}\t{ADR_LEGACY}"
            for module, header, type_name, member, role in ROWS)
        text_lines.extend(chrono_lines)
        fixture.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        code, output = fixture.run_gate_with_rules(
            {"chrono": load_gate_module().MODULE_RULES["chrono"]}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("module chrono: types=5, members=24, raw_members=24, "
                      "validated_types=2, headers=2", output)
        self.assertIn("chrono: chrono/provider_config.hpp "
                      "ProviderConfig: 3 member(s)", output)
        self.assertIn("chrono: chrono/time_base_daemon_config.hpp "
                      "TimeBaseDaemonConfig: 15 member(s)", output)
        self.assertIn("chrono: chrono/time_base_daemon_config.hpp "
                      "HardwareDomainConfig: 6 member(s)", output)
        self.assertIn("chrono: chrono/provider_config.hpp "
                      "ValidatedProviderConfig: validated-config", output)
        self.assertIn("chrono: chrono/time_base_daemon_config.hpp "
                      "ValidatedTimeBaseDaemonConfig: validated-config", output)

        # Forbidden flattened placement field fails closed.
        flat = self.fixture()
        for header in headers:
            flat.write(f"include/nexigen/{header}",
                       (REPO_ROOT / "include/nexigen" / header).read_text(encoding="utf-8"))
        flat.write("docs/adr/0117-chrono-config-api.md",
                   (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
                       encoding="utf-8"))
        flat.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = flat.header("chrono/time_base_daemon_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    std::vector<HardwareDomainConfig> domains{};\n",
            "    std::vector<HardwareDomainConfig> domains{};\n"
            "    nexigen::runtime::ThreadSpec bg_cpu_affinity{};\n"), encoding="utf-8")
        extra_lines = text_lines + [
            "chrono\tchrono/time_base_daemon_config.hpp\tTimeBaseDaemonConfig"
            "\tbg_cpu_affinity\tplacement\t0117-chrono-config-api.md"]
        flat.write("quality/config-api.tsv", "\n".join(extra_lines) + "\n")
        code, output = flat.run_gate_with_rules(
            {"chrono": load_gate_module().MODULE_RULES["chrono"]})
        self.assertEqual(code, 1, output)
        self.assertIn("flattened duplicate field is forbidden", output)
        self.assertIn("bg_cpu_affinity", output)

        # Missing required nested policy member fails closed.
        missing = self.fixture()
        for header in headers:
            missing.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        missing.write("docs/adr/0117-chrono-config-api.md",
                      (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
                          encoding="utf-8"))
        missing_lines = [line for line in text_lines
                         if not (line.startswith("chrono\t")
                                 and line.split("\t")[2] == "TimeBaseDaemonConfig"
                                 and line.split("\t")[3] == "time_sync")]
        missing.write("quality/config-api.tsv", "\n".join(missing_lines) + "\n")
        path = missing.header("chrono/time_base_daemon_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    TimeSyncPolicy time_sync{};\n", ""), encoding="utf-8")
        code, output = missing.run_gate_with_rules(
            {"chrono": load_gate_module().MODULE_RULES["chrono"]})
        self.assertEqual(code, 1, output)
        self.assertIn("required nested policy member is missing", output)
        self.assertIn("member=time_sync", output)

        # Public data member on a validated type fails closed.
        public = self.fixture()
        for header in headers:
            public.write(f"include/nexigen/{header}",
                         (REPO_ROOT / "include/nexigen" / header).read_text(
                             encoding="utf-8"))
        public.write("docs/adr/0117-chrono-config-api.md",
                     (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
                         encoding="utf-8"))
        public.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = public.header("chrono/provider_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    ValidatedProviderConfig(const ValidatedProviderConfig&) = default;\n",
            "    std::uint32_t surprise{};\n"
            "    ValidatedProviderConfig(const ValidatedProviderConfig&) = default;\n"),
            encoding="utf-8")
        code, output = public.run_gate_with_rules(
            {"chrono": load_gate_module().MODULE_RULES["chrono"]})
        self.assertEqual(code, 1, output)
        self.assertIn("public data member is forbidden on a validated type", output)
        self.assertIn("surprise", output)

        # Missing validated factory fails closed.
        factory = self.fixture()
        for header in headers:
            factory.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        factory.write("docs/adr/0117-chrono-config-api.md",
                      (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
                          encoding="utf-8"))
        factory.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = factory.header("chrono/time_base_daemon_config.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "make_validated_time_base_daemon_config", "other_factory"),
            encoding="utf-8")
        code, output = factory.run_gate_with_rules(
            {"chrono": load_gate_module().MODULE_RULES["chrono"]})
        self.assertEqual(code, 1, output)
        self.assertIn("missing factory declaration", output)

        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("chrono/config-api\t", trace)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("chrono/config-api\t")), None)
        self.assertIsNotNone(row)
        if row is not None:
            cells = row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("20/20", row)
        adr = (REPO_ROOT / "docs/adr/0117-chrono-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("config-api", adr)
        self.assertIn("json-schema-contracts", adr)
        self.assertIn("Rejected alternatives", adr)
        for schema_id in ("chrono-provider-config", "time-base-daemon-config"):
            self.assertIn(schema_id, adr)
        doc = (REPO_ROOT / "docs/agents/chrono-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedProviderConfig", doc)
        self.assertIn("ValidatedTimeBaseDaemonConfig", doc)
        self.assertIn("config-api.tsv", doc)
        self.assertIn("check_config_api.py", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedProviderConfig", rules)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("chrono-config-validation", changelog)
        for glossary in ("GLOSSARY.md", "GLOSSARY_RUS.md"):
            text = (REPO_ROOT / glossary).read_text(encoding="utf-8")
            self.assertIn("ValidatedProviderConfig", text)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("chrono-config-api.md", agents)

    def test_com_module_rules(self) -> None:
        # @scenario com/spool-config-api#Guardrail covers spool types
        # @scenario com/spool-config-api#Traceability and scenario map bind spool capability
        # @scenario com/spool-config-api#ADR, docs and verification close spool wave
        fixture = self.fixture()
        header = "com/telemetry_spool_config.hpp"
        fixture.write(f"include/nexigen/{header}",
                      (REPO_ROOT / "include/nexigen" / header).read_text(
                          encoding="utf-8"))
        fixture.write("docs/adr/0118-com-spool-config-api.md",
                      (REPO_ROOT / "docs/adr/0118-com-spool-config-api.md").read_text(
                          encoding="utf-8"))
        registry_lines = (REPO_ROOT / "quality/config-api.tsv").read_text(
            encoding="utf-8").splitlines()
        com_lines = [line for line in registry_lines if line.startswith("com\t")]
        self.assertEqual(len(com_lines), 4)
        text_lines = [VERSION, REGISTRY_HEADER]
        text_lines.extend(
            f"{module}\t{header}\t{type_name}\t{member}\t{role}\t{ADR_LEGACY}"
            for module, header, type_name, member, role in ROWS)
        text_lines.extend(com_lines)
        fixture.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        code, output = fixture.run_gate_with_rules(
            {"com": load_gate_module().MODULE_RULES["com"]}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("module com: types=2, members=3, raw_members=3, "
                      "validated_types=1, headers=1", output)
        self.assertIn("com: com/telemetry_spool_config.hpp "
                      "TelemetrySpoolConfig: 3 member(s)", output)
        self.assertIn("com: com/telemetry_spool_config.hpp "
                      "ValidatedTelemetrySpoolConfig: validated-config", output)

        # Public data member on the validated spool type fails closed.
        public = self.fixture()
        public.write(f"include/nexigen/{header}",
                     (REPO_ROOT / "include/nexigen" / header).read_text(
                         encoding="utf-8"))
        public.write("docs/adr/0118-com-spool-config-api.md",
                     (REPO_ROOT / "docs/adr/0118-com-spool-config-api.md").read_text(
                         encoding="utf-8"))
        public.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = public.header(header)
        path.write_text(path.read_text(encoding="utf-8").replace(
            "    ValidatedTelemetrySpoolConfig(const ValidatedTelemetrySpoolConfig&) = default;\n",
            "    std::uint32_t surprise{};\n"
            "    ValidatedTelemetrySpoolConfig(const ValidatedTelemetrySpoolConfig&) = default;\n"),
            encoding="utf-8")
        code, output = public.run_gate_with_rules(
            {"com": load_gate_module().MODULE_RULES["com"]})
        self.assertEqual(code, 1, output)
        self.assertIn("public data member is forbidden on a validated type", output)
        self.assertIn("surprise", output)

        # Missing validated spool factory fails closed.
        factory = self.fixture()
        factory.write(f"include/nexigen/{header}",
                      (REPO_ROOT / "include/nexigen" / header).read_text(
                          encoding="utf-8"))
        factory.write("docs/adr/0118-com-spool-config-api.md",
                      (REPO_ROOT / "docs/adr/0118-com-spool-config-api.md").read_text(
                          encoding="utf-8"))
        factory.write("quality/config-api.tsv", "\n".join(text_lines) + "\n")
        path = factory.header(header)
        path.write_text(path.read_text(encoding="utf-8").replace(
            "make_validated_telemetry_spool_config", "other_factory"),
            encoding="utf-8")
        code, output = factory.run_gate_with_rules(
            {"com": load_gate_module().MODULE_RULES["com"]})
        self.assertEqual(code, 1, output)
        self.assertIn("missing factory declaration", output)

        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        trace_row = next((line for line in trace.splitlines()
                          if line.startswith("com/spool-config-api\t")), "")
        self.assertTrue(trace_row)
        for test_name in ("nexigen_com_spool_config_api_tests",
                          "nexigen_com_tests",
                          "nexigen_metrics_bridge_publisher_tests",
                          "nexigen_config_api_gate",
                          "nexigen_config_api_gate_selftest",
                          "nexigen_json_schema_conformance_tests"):
            self.assertIn(test_name, trace_row)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        risk_row = next((line for line in risk.splitlines()
                         if line.startswith("com/spool-config-api\t")), None)
        self.assertIsNotNone(risk_row)
        if risk_row is not None:
            cells = risk_row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("16/16", risk_row)
        adr = (REPO_ROOT / "docs/adr/0118-com-spool-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("config-api", adr)
        self.assertIn("json-schema-contracts", adr)
        self.assertIn("Rejected alternatives", adr)
        self.assertIn("telemetry-spool-config", adr)
        doc = (REPO_ROOT / "docs/agents/com-spool-config-api.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedTelemetrySpoolConfig", doc)
        self.assertIn("config-api.tsv", doc)
        self.assertIn("check_config_api.py", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedTelemetrySpoolConfig", rules)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("com-spool-config-validation", changelog)
        for glossary in ("GLOSSARY.md", "GLOSSARY_RUS.md"):
            text = (REPO_ROOT / glossary).read_text(encoding="utf-8")
            self.assertIn("ValidatedTelemetrySpoolConfig", text)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("com-spool-config-api.md", agents)

    def test_app_module_rules_and_docs(self) -> None:
        # @scenario app/validated-settings#Guardrail registers app raw and validated types
        # @scenario app/validated-settings#Nested qualified type extraction works
        # @scenario app/validated-settings#Existing app JSON schemas stay registered
        # @scenario app/validated-settings#No public surface/runtime drift
        # @scenario app/validated-settings#Traceability and scenario map bind app capability
        # @scenario app/validated-settings#ADR and docs record strict boundary and best-effort rationale
        # @scenario app/validated-settings#Final canonical verification and full matrix pass sequentially
        fixture = self.fixture()
        headers = ("app/supervision_settings.hpp", "app/app_settings.hpp")
        for header in headers:
            fixture.write(f"include/nexigen/{header}",
                          (REPO_ROOT / "include/nexigen" / header).read_text(
                              encoding="utf-8"))
        fixture.write("docs/adr/0119-app-settings-validation.md",
                      (REPO_ROOT / "docs/adr/0119-app-settings-validation.md").read_text(
                          encoding="utf-8"))
        registry_lines = (REPO_ROOT / "quality/config-api.tsv").read_text(
            encoding="utf-8").splitlines()
        app_lines = [line for line in registry_lines if line.startswith("app\t")]
        self.assertEqual(len(app_lines), 20)
        lines = registry_text(ROWS, ADR_LEGACY).splitlines()
        lines.extend(app_lines)
        fixture.write("quality/config-api.tsv", "\n".join(lines) + "\n")
        code, output = fixture.run_gate_with_rules(
            {"app": load_gate_module().MODULE_RULES["app"]}, report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("module app: types=5, members=18, raw_members=18, "
                      "validated_types=2, headers=2", output)
        self.assertIn("app: app/supervision_settings.hpp SupervisionSettings: "
                      "7 member(s)", output)
        self.assertIn("app: app/supervision_settings.hpp SupervisionSettings::Claim: "
                      "3 member(s)", output)
        self.assertIn("app: app/supervision_settings.hpp ValidatedSupervisionSettings: "
                      "validated-config", output)
        self.assertIn("app: app/app_settings.hpp ValidatedAppSettings: "
                      "validated-config", output)

        result = subprocess.run(
            [sys.executable, str(GATE), "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("modules=6, types=35, members=116, raw_members=116, "
                      "validated_types=15, headers=17", result.stdout)
        self.assertIn("module app: types=5, members=18, raw_members=18, "
                      "validated_types=2, headers=2", result.stdout)

        # Comments and strings around a nested type do not confuse extraction;
        # a stale nested member still fails closed.
        nested = self.fixture()
        for header in headers:
            nested.write(f"include/nexigen/{header}",
                         (REPO_ROOT / "include/nexigen" / header).read_text(
                             encoding="utf-8"))
        nested.write("docs/adr/0119-app-settings-validation.md",
                     (REPO_ROOT / "docs/adr/0119-app-settings-validation.md").read_text(
                         encoding="utf-8"))
        nested.write("quality/config-api.tsv", "\n".join(lines) + "\n")
        path = nested.header("app/supervision_settings.hpp")
        path.write_text(path.read_text(encoding="utf-8").replace(
            "std::chrono::milliseconds interval{1000}; ///< Re-claim period.",
            "// struct Claim { int fake{}; };\n"
            "        std::chrono::milliseconds interval{1000}; ///< Re-claim period."),
            encoding="utf-8")
        code, output = nested.run_gate_with_rules(
            {"app": load_gate_module().MODULE_RULES["app"]})
        self.assertEqual(code, 0, output)
        path.write_text(path.read_text(encoding="utf-8").replace(
            "std::chrono::milliseconds interval{1000};",
            "std::chrono::milliseconds stale_interval{1000};"), encoding="utf-8")
        code, output = nested.run_gate_with_rules(
            {"app": load_gate_module().MODULE_RULES["app"]})
        self.assertEqual(code, 1, output)
        self.assertIn("SupervisionSettings::Claim", output)
        self.assertIn("member=interval", output)

        schemas = (REPO_ROOT / "quality/json-schemas.tsv").read_text(encoding="utf-8")
        self.assertIn("application-config\t", schemas)
        self.assertIn("supervision-config\t", schemas)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("app/validated-settings\t")), None)
        self.assertIsNotNone(row)
        if row is not None:
            cells = row.split("\t")
            self.assertEqual(cells[1], "standard")
            self.assertEqual(cells[2], "100.0")
            self.assertIn("20/20", row)
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("app/validated-settings\t", trace)
        adr = (REPO_ROOT / "docs/adr/0119-app-settings-validation.md").read_text(
            encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("config-api", adr)
        self.assertIn("Rejected alternatives", adr)
        for term in ("ValidatedSupervisionSettings", "ValidatedAppSettings",
                     "load_validated_app_settings", "suite_telemetry_profile"):
            self.assertIn(term, adr)
        doc = (REPO_ROOT / "docs/agents/app-settings-validation.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedSupervisionSettings", doc)
        self.assertIn("ValidatedAppSettings", doc)
        self.assertIn("load_validated_app_settings", doc)
        self.assertIn("suite_telemetry_profile", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedAppSettings", rules)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("app-settings-validation", changelog)
        for glossary in ("GLOSSARY.md", "GLOSSARY_RUS.md"):
            text = (REPO_ROOT / glossary).read_text(encoding="utf-8")
            self.assertIn("ValidatedAppSettings", text)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("app-settings-validation.md", agents)

    def test_gate_integration_registered(self) -> None:
        # @scenario logging/config-api#Gate is integrated into runner and CTest
        # @scenario quality/config-api#Runner and both CMake Python branches register unified gate
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(
            encoding="utf-8")
        for name in ("nexigen_config_api_gate",
                     "nexigen_config_api_gate_selftest"):
            self.assertGreaterEqual(cmake.count(f"add_test(NAME {name}"), 2)
        self.assertIn("check_config_api", runner)
        self.assertNotIn("check_logging_config_api", runner)
        self.assertNotIn("nexigen_logging_config_api_gate", cmake)
        registry = (REPO_ROOT / "quality" / "config-api.tsv").read_text(
            encoding="utf-8")
        self.assertTrue(registry.startswith(VERSION + "\n"))
        self.assertIn(REGISTRY_HEADER, registry)


if __name__ == "__main__":
    unittest.main()
