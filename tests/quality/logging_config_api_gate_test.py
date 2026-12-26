#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_logging_config_api.py (logging/config-api)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_logging_config_api.py"
ADR_NAME = "0112-logging-config-api.md"
REGISTRY_HEADER = "# header\ttype\tmember\trole\tadr"
VERSION = "# logging_config_api 2"

ROWS = [
    ("logging/file_logger.hpp", "FileLoggerConfig", "app_name", "identity"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "base_dir", "path"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "file_name", "path"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "policy", "policy"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "throttle", "throttle"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "file", "file-policy"),
    ("logging/file_logger.hpp", "FileLoggerConfig", "worker_thread", "placement"),
    ("logging/console_logger.hpp", "ConsoleLoggerConfig", "policy", "policy"),
    ("logging/console_logger.hpp", "ConsoleLoggerConfig", "worker_thread", "placement"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "service_name", "destination"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "app_id", "identity"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "max_subscribers", "capacity"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "history_size", "capacity"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "policy", "policy"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "throttle", "throttle"),
    ("logging/iceoryx2_logger.hpp", "Iceoryx2LoggerConfig", "worker_thread", "placement"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "service_name", "destination"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "log_directory", "path"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "max_file_size_mb", "rotation"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "max_archive_files", "retention"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "min_log_level_storage", "level"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "batch_flush_interval_ms", "buffer"),
    ("logging/log_daemon_config.hpp", "LogDaemonConfig", "main_thread", "placement"),
    ("logging/logger_options.hpp", "LoggerPolicyConfig", "initial_level", "level"),
    ("logging/logger_options.hpp", "LoggerPolicyConfig", "worker_poll_interval_us", "poll"),
    ("logging/logger_options.hpp", "LoggerPolicyConfig", "spam_protection", "policy"),
    ("logging/rotation_config.hpp", "FileLogPolicy", "rotation", "rotation"),
    ("logging/rotation_config.hpp", "FileLogPolicy", "max_file_size_bytes", "rotation"),
    ("logging/rotation_config.hpp", "FileLogPolicy", "max_files", "retention"),
    ("logging/rotation_config.hpp", "FileLogPolicy", "max_total_bytes", "retention"),
    ("logging/file_logger.hpp", "ValidatedFileLoggerConfig", "-", "validated-config"),
    ("logging/console_logger.hpp", "ValidatedConsoleLoggerConfig", "-", "validated-config"),
    ("logging/iceoryx2_logger.hpp", "ValidatedIceoryx2LoggerConfig", "-", "validated-config"),
    ("logging/log_daemon_config.hpp", "ValidatedLogDaemonConfig", "-", "validated-config"),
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

ADR_TEXT = """\
# ADR 0112: Logging config API

- **Status:** Accepted
- **Date:** 2026-12-26
- **Specs:** `logging/config-api`

The `logging-config-api` registry pins the public logging configuration surface.
"""


def registry_text(rows: list[tuple[str, str, str, str]],
                  adr: str = ADR_NAME) -> str:
    lines = [VERSION, REGISTRY_HEADER]
    lines.extend(
        f"{header}\t{type_name}\t{member}\t{role}\t{adr}"
        for header, type_name, member, role in rows)
    return "\n".join(lines) + "\n"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        for relative, content in HEADERS.items():
            self.write(f"include/nexigen/{relative}", content)
        self.write(f"docs/adr/{ADR_NAME}", ADR_TEXT)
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

    def registry(self, rows: list[tuple[str, str, str, str]] | None = None,
                 *, adr: str = ADR_NAME, prefix: str | None = None) -> Path:
        text = registry_text(ROWS if rows is None else rows, adr)
        if prefix is not None:
            text = prefix + text
        return self.write("quality/logging-config-api.tsv", text)

    def append_header(self, relative: str, content: str) -> None:
        path = self.header(relative)
        path.write_text(path.read_text(encoding="utf-8") + content, encoding="utf-8")

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *extra],
            capture_output=True, text=True, check=False, timeout=30)


class LoggingConfigApiGateTest(unittest.TestCase):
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
        self.assertIn("logging-config-api: ok", result.stdout)
        self.assertIn("types=10", result.stdout)
        self.assertIn("members=30", result.stdout)
        self.assertIn("raw_members=30", result.stdout)
        self.assertIn("validated_types=4", result.stdout)
        self.assertIn("headers=6", result.stdout)
        self.assertIn("FileLoggerConfig: 7 member(s)", result.stdout)
        self.assertIn("ValidatedFileLoggerConfig: validated-config", result.stdout)
        first = fixture.run_gate("--report").stdout
        second = fixture.run_gate("--report").stdout
        self.assertEqual(first, second)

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
                if not (row[1] == "FileLoggerConfig" and row[2] == "file")]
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
        fixture = self.fixture()
        fixture.write("include/nexigen/logging/file_logger_config.hpp",
                      "// removed compatibility header\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("include/nexigen/logging/file_logger_config.hpp", result.stdout)
        self.assertIn("removed config header present", result.stdout)

    def test_stale_row_and_unknown_type_or_header_fail(self) -> None:
        fixture = self.fixture()
        fixture.registry(ROWS + [
            ("logging/file_logger.hpp", "FileLoggerConfig", "ghost_field", "policy"),
        ])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/file_logger.hpp", result.stdout)
        self.assertIn("FileLoggerConfig", result.stdout)
        self.assertIn("member=ghost_field", result.stdout)
        self.assertIn("missing or stale", result.stdout)

        fixture = self.fixture()
        fixture.registry(ROWS + [
            ("logging/file_logger.hpp", "GhostConfig", "field", "policy"),
        ])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("type=GhostConfig", result.stdout)
        self.assertIn("struct definition not found", result.stdout)

        fixture = self.fixture()
        fixture.registry([("logging/ghost.hpp", "GhostConfig", "field", "policy")])
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("logging/ghost.hpp", result.stdout)
        self.assertIn("not found under include/nexigen/", result.stdout)

    def test_malformed_registry_forms_fail(self) -> None:
        cases = [
            ("wrong version", "first non-empty line must be",
             lambda f: f.registry(
                prefix="# logging_config_api 3\n# header\ttype\tmember\trole\tadr\n")),
            ("bad row shape", "expected 5 tab-separated fields",
             lambda f: f.write(
                "quality/logging-config-api.tsv",
                VERSION + "\n" + REGISTRY_HEADER + "\n" +
                "\t".join(ROWS[0][:3]) + "\n")),
            ("bad role", "role 'Policy!'", lambda f: f.registry(
                [row[:3] + ("Policy!",) for row in ROWS[:1]])),
            ("duplicate row", "duplicate row", lambda f: f.registry(ROWS + [ROWS[0]])),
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
        fixture.write(f"docs/adr/{ADR_NAME}",
                      "# ADR 0112\n\n- **Status:** Proposed\n\n"
                      "The `logging-config-api` registry.\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("is not Accepted", result.stdout)

        fixture = self.fixture()
        fixture.write(f"docs/adr/{ADR_NAME}",
                      "# ADR 0112\n\n- **Status:** Accepted\n\nunrelated text\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("does not mention logging-config-api", result.stdout)


    def test_validated_type_violations_fail_closed(self) -> None:
        # @scenario logging/validated-config#Guardrail registry v2 tracks validated types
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
        rows[0] = (rows[0][0], rows[0][1], "-", rows[0][3])
        fixture.registry(rows)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("allowed only with role validated-config", result.stdout)

        fixture = self.fixture()
        rows = list(ROWS)
        rows[-1] = (rows[-1][0], rows[-1][1], "service_name", rows[-1][3])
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
        self.assertEqual(rows["public_headers"][4], ADR_NAME)
        self.assertEqual(rows["header_ratio"][4], ADR_NAME)
        self.assertAlmostEqual(float(rows["header_ratio"][1]), 577.0 / 508.0, places=3)
        spec = (REPO_ROOT / "openspec/specs/quality/public-surface/spec.md").read_text(
            encoding="utf-8")
        self.assertIn("at most 577", spec)
        adr = (REPO_ROOT / "docs/adr" / ADR_NAME).read_text(encoding="utf-8")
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
            self.assertEqual(result.returncode, 0, script + ": " + result.stdout + result.stderr)
        for cmake in ("src/logging/CMakeLists.txt", "src/logging/com/CMakeLists.txt"):
            text = (REPO_ROOT / cmake).read_text(encoding="utf-8")
            for removed in ("file_logger_config.hpp", "console_logger_config.hpp",
                            "iceoryx2_logger_config.hpp"):
                self.assertNotIn(removed, text)

    def test_traceability_and_scenario_map_binding(self) -> None:
        # @scenario logging/config-api#Traceability and scenario map bind the change
        # @scenario logging/validated-config#Traceability and scenario map bind the capability
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("logging/config-api\t", trace)
        self.assertIn("logging/validated-config\t", trace)
        self.assertIn("nexigen_logging_config_api_gate", trace)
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
        self.assertTrue((REPO_ROOT / "quality/ratchet.tsv").is_file())

    def test_adr_rules_and_docs_record_consolidation(self) -> None:
        # @scenario logging/config-api#ADR, rules and docs record the API consolidation
        # @scenario logging/validated-config#Rule and ADR record parse-don't-validate construction
        adr = (REPO_ROOT / "docs/adr" / ADR_NAME).read_text(encoding="utf-8")
        self.assertIn("- **Status:** Accepted", adr)
        self.assertIn("logging/config-api", adr)
        self.assertIn("legacy", adr.lower())
        self.assertIn("Rejected alternatives", adr)
        doc = (REPO_ROOT / "docs/agents/logging-config-api.md").read_text(encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", doc)
        self.assertIn("FileLogPolicy", doc)
        self.assertIn("worker_thread", doc)
        self.assertIn("logging-config-api.tsv", doc)
        self.assertIn("check_logging_config_api.py", doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(encoding="utf-8")
        self.assertIn("| 7.9 |", rules)
        self.assertIn("logging-config-api.tsv", rules)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("logging-config-api.md", agents)
        self.assertIn("check_logging_config_api.py", agents)
        gates = (REPO_ROOT / "docs/agents/quality-gates.md").read_text(encoding="utf-8")
        self.assertIn("check_logging_config_api.py", gates)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("logging-config-encapsulation", changelog)
        glossary = (REPO_ROOT / "GLOSSARY.md").read_text(encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", glossary)
        self.assertIn("FileLogPolicy", glossary)
        glossary_ru = (REPO_ROOT / "GLOSSARY_RUS.md").read_text(encoding="utf-8")
        self.assertIn("LoggerPolicyConfig", glossary_ru)
        for relative in ("docs/thread-management.md", "docs/observe.md",
                         "docs/exec-manifest.md", "docs/articles/logging.md"):
            self.assertTrue((REPO_ROOT / relative).is_file())

    def test_documentation_and_generated_records_stay_synchronized(self) -> None:
        # @scenario logging/validated-config#Documentation and generated records stay synchronized
        for script in ("check_architecture_docs.py", "check_docs_links.py"):
            result = subprocess.run(
                [sys.executable, str(REPO_ROOT / "cmake" / script),
                 "--root", str(REPO_ROOT)],
                capture_output=True, text=True, check=False, timeout=120)
            self.assertEqual(result.returncode, 0,
                             script + ": " + result.stdout + result.stderr)
        doc = (REPO_ROOT / "docs/agents/validated-logger-config.md").read_text(
            encoding="utf-8")
        self.assertIn("ValidatedFileLoggerConfig", doc)
        self.assertIn("make_validated_file_logger_config", doc)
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
                     "nexigen_logging_config_api_gate",
                     "nexigen_logging_config_api_gate_selftest"):
            self.assertIn(name, cmake)

    def test_gate_integration_registered(self) -> None:
        # @scenario logging/config-api#Gate is integrated into runner and CTest
        cmake = (REPO_ROOT / "tests" / "CMakeLists.txt").read_text(encoding="utf-8")
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(
            encoding="utf-8")
        for name in ("nexigen_logging_config_api_gate",
                     "nexigen_logging_config_api_gate_selftest"):
            self.assertGreaterEqual(cmake.count(f"add_test(NAME {name}"), 2)
        self.assertIn("check_logging_config_api", runner)
        registry = (REPO_ROOT / "quality" / "logging-config-api.tsv").read_text(
            encoding="utf-8")
        self.assertTrue(registry.startswith(VERSION + "\n"))
        self.assertIn(REGISTRY_HEADER, registry)


if __name__ == "__main__":
    unittest.main()
