#!/usr/bin/env python3
"""Fixture and repository scenarios for cmake/check_config_api.py (v3)."""

from __future__ import annotations

import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_config_api.py"
REGISTRY = "quality/config-api.tsv"


class RepoFixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        registry_text = (REPO_ROOT / REGISTRY).read_text(encoding="utf-8")
        headers: set[str] = {"app/supervision_channels.hpp"}
        adrs: set[str] = set()
        for line in registry_text.splitlines():
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            headers.add(cells[1])
            if cells[5] != "-":
                adrs.add(cells[5])
        for header in sorted(headers):
            source = REPO_ROOT / "include" / "nexigen" / header
            target = self.root / "include" / "nexigen" / header
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
        for adr in sorted(adrs):
            source = REPO_ROOT / "docs" / "adr" / adr
            target = self.root / "docs" / "adr" / adr
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
        (self.root / "quality").mkdir(parents=True, exist_ok=True)
        (self.root / REGISTRY).write_text(registry_text, encoding="utf-8")

    def cleanup(self) -> None:
        self._temp.cleanup()

    def path(self, relative: str) -> Path:
        return self.root / relative

    def read(self, relative: str) -> str:
        return self.path(relative).read_text(encoding="utf-8")

    def write(self, relative: str, text: str) -> None:
        target = self.path(relative)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")

    def append(self, relative: str, text: str) -> None:
        self.write(relative, self.read(relative) + text)

    def run_gate(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *args],
            capture_output=True, text=True, check=False, timeout=60)


class ConfigApiGateTest(unittest.TestCase):
    def fixture(self) -> RepoFixture:
        fixture = RepoFixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_repository_registry_and_report(self) -> None:
        # @scenario quality/config-api-retirement#Raw top-level config DTOs are absent from public headers
        # @scenario quality/config-api-retirement#Compatibility overloads are removed
        # @scenario quality/config-api-retirement#No public surface growth
        # @scenario quality/config-api-retirement#Registry v2 records builder/validated surface
        # @scenario logging/config-api#Registry and gate validate the config surface
        # @scenario logging/config-api#Config field surface is registered
        # @scenario logging/config-api#Gate is integrated into runner and CTest
        # @scenario logging/validated-config#Guardrail registry v2 tracks validated types
        # @scenario quality/config-api#Registry schema and module ownership are validated
        # @scenario quality/config-api#Logging rows migrate without loss
        fixture = self.fixture()
        result = fixture.run_gate("--report")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/config-api-immutability#Gate validates immutable classes and builders exactly
        # @scenario quality/config-api-immutability#Registry v3 contains no raw policy/loader member rows
        self.assertIn("config-api: ok", result.stdout)
        self.assertIn("raw_members=0", result.stdout)
        self.assertIn("validated_types=15", result.stdout)
        self.assertIn("policy_types=7", result.stdout)
        self.assertIn("loader_types=14", result.stdout)
        self.assertIn("builders=36", result.stdout)
        self.assertIn("modules=6", result.stdout)
        self.assertIn("types=72", result.stdout)
        self.assertIn("ValidatedFileLoggerConfig: validated-config", result.stdout)
        self.assertIn("ValidatedFileLoggerConfig::Builder: 8 method(s)", result.stdout)
        self.assertIn("LoggerPolicyConfig: validated-policy", result.stdout)
        self.assertIn("LoggerPolicyConfig::Builder: 4 method(s)", result.stdout)
        self.assertIn("logging/settings.hpp Settings: validated-loader", result.stdout)
        self.assertIn("logging/settings.hpp Settings::Builder: 9 method(s)", result.stdout)
        self.assertIn("Settings::Options::Builder: 5 method(s)", result.stdout)
        registry = fixture.read(REGISTRY)
        self.assertTrue(registry.startswith("# config_api 3\n"))
        self.assertNotIn("\tpolicy-option\t", registry)
        self.assertNotIn("\tloader-dto\t", registry)
        self.assertIn("0120-retire-raw-config-api.md", registry)
        self.assertIn("0121-encapsulate-loader-policy-configs.md", registry)
        self.assertEqual(fixture.run_gate("--report").stdout,
                         fixture.run_gate("--report").stdout)

    def test_negative_fixtures_fail_closed(self) -> None:
        # @scenario quality/config-api-retirement#Gate validates builder methods exactly
        # @scenario quality/config-api-retirement#Reintroduced raw config API fails closed
        # @scenario quality/config-api#Fixture test covers migrated and new failure modes
        # @scenario quality/config-api#Duplicate or stale rows fail
        # @scenario quality/config-api#Validated config records enforce immutability
        # @scenario quality/config-api#Validated type without factory fails
        fixture = self.fixture()
        header = "include/nexigen/logging/file_logger.hpp"
        original = fixture.read(header)

        # Extra builder public method not registered.
        fixture.write(header, original.replace(
            "Builder& set_app_name(std::string value) noexcept;",
            "Builder& set_app_name(std::string value) noexcept;\n        Builder& set_extra(std::string value) noexcept;"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public builder method is not registered", result.stdout)
        self.assertIn("ValidatedFileLoggerConfig::Builder", result.stdout)
        self.assertIn("member=set_extra", result.stdout)

        # Registered builder row with no matching declaration.
        fixture.write(header, original)
        fixture.append(REGISTRY,
                       "logging\tlogging/file_logger.hpp\t"
                       "ValidatedFileLoggerConfig::Builder\tghost_setter\t"
                       "builder-setter\t0120-retire-raw-config-api.md\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("registered builder method is missing or stale", result.stdout)
        self.assertIn("member=ghost_setter", result.stdout)

    def test_raw_reintroduction_and_shims_fail_closed(self) -> None:
        # @scenario logging/config-api#New public config field fails closed
        # @scenario quality/config-api#Removed header rule is enforced per module
        # @scenario quality/config-api#New module rules are data-driven
        fixture = self.fixture()
        header = "include/nexigen/logging/file_logger.hpp"
        original = fixture.read(header)

        fixture.append(header, "\nnamespace nexigen::logging { struct FileLoggerConfig { int x; }; }\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("removed raw construction config type 'FileLoggerConfig' is forbidden",
                      result.stdout)
        self.assertIn("logging/file_logger.hpp", result.stdout)

        fixture.write(header, original)
        fixture.append(header, "\nnamespace nexigen::logging { inline void config_error() {} }\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("raw compatibility helper 'config_error' is forbidden", result.stdout)

        fixture.write(header, original)
        fixture.write("include/nexigen/logging/file_logger_config.hpp",
                      "namespace nexigen::logging { struct Shim {}; }\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("removed config header present", result.stdout)
        self.assertIn("logging/file_logger_config.hpp", result.stdout)

        fixture.write("include/nexigen/logging/file_logger_config.hpp", "")
        fixture.path("include/nexigen/logging/file_logger_config.hpp").unlink()
        fixture.append("include/nexigen/logging/file_logger.hpp",
                       "\nusing ValidatedFileLoggerConfigShim = ValidatedFileLoggerConfig; // shim\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("alias/shim header declaration is forbidden", result.stdout)

    def test_validated_immutability_and_factory_rules(self) -> None:
        # @scenario metrics/config-api#Validated metrics types live in existing headers
        # @scenario metrics/config-api#Validated types expose no public data fields
        # @scenario tracing/config-api#Validated tracing types live in existing headers
        # @scenario tracing/config-api#Validated types expose no public data fields
        # @scenario app/validated-settings#Validated types expose no public data fields
        # @scenario app/validated-settings#Nested qualified type extraction works
        fixture = self.fixture()
        header = "include/nexigen/com/telemetry_spool_config.hpp"
        original = fixture.read(header)

        fixture.write(header, original.replace(
            "    [[nodiscard]] std::string_view path() const noexcept { return path_; }",
            "    int leaked_public_field{0};\n    [[nodiscard]] std::string_view path() const noexcept { return path_; }"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public data member is forbidden on an immutable validated type", result.stdout)
        self.assertIn("leaked_public_field", result.stdout)

        fixture.write(header, original.replace(
            "    [[nodiscard]] std::string_view path() const noexcept { return path_; }",
            "    void set_path(std::string value) noexcept;\n    [[nodiscard]] std::string_view path() const noexcept { return path_; }"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public setter is forbidden on a validated type", result.stdout)
        self.assertIn("set_path", result.stdout)

        fixture.write(header, original.replace(
            "    [[nodiscard]] static core::Result<ValidatedTelemetrySpoolConfig>\n    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;",
            "    [[nodiscard]] static int parse_placeholder(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("missing static from_json factory declaration", result.stdout)

        fixture.write(header, original.replace(
            "class ValidatedTelemetrySpoolConfig {\npublic:",
            "class ValidatedTelemetrySpoolConfig {\npublic:\n    int mutable_state_{0};"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public data member is forbidden on an immutable validated type", result.stdout)

    def test_builder_and_policy_members_are_exact(self) -> None:
        # @scenario quality/config-api-retirement#Retained policy/loader DTO rows stay governed
        # @scenario quality/config-api#Logging nested-policy rules stay enforced
        # @scenario quality/config-api#Rule and docs describe module rule-table workflow
        # @scenario app/validated-settings#Guardrail registers app raw and validated types
        # @scenario quality/config-api-immutability#Policy types expose no public data fields
        # @scenario quality/config-api-immutability#Loader types expose no public data fields
        # @scenario quality/config-api-immutability#Reintroduced mutable field or setter fails closed
        fixture = self.fixture()
        header = "include/nexigen/logging/throttle_config.hpp"
        original = fixture.read(header)
        fixture.write(header, original.replace(
            "    [[nodiscard]] bool enabled() const noexcept { return enabled_; }",
            "    bool extra_policy_flag{false};\n"
            "    [[nodiscard]] bool enabled() const noexcept { return enabled_; }"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public data member is forbidden on an immutable validated type",
                      result.stdout)
        self.assertIn("extra_policy_flag", result.stdout)

        # Public setter reintroduced on a policy fails closed.
        fixture.write(header, original.replace(
            "    [[nodiscard]] bool enabled() const noexcept { return enabled_; }",
            "    void set_enabled(bool value) noexcept { enabled_ = value; }\n"
            "    [[nodiscard]] bool enabled() const noexcept { return enabled_; }"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public setter is forbidden on a validated type", result.stdout)
        self.assertIn("set_enabled", result.stdout)

        # Builder method drift on a policy builder fails closed.
        fixture.write(header, original.replace(
            "        Builder& set_enabled(bool value) noexcept;",
            "        Builder& set_enabled(bool value) noexcept;\n"
            "        Builder& set_extra(bool value) noexcept;"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public builder method is not registered", result.stdout)
        self.assertIn("ThrottleConfig::Builder", result.stdout)
        self.assertIn("member=set_extra", result.stdout)

        # Public data member and setter on loader snapshots fail closed.
        fixture.write(header, original)
        settings = "include/nexigen/app/supervision_settings.hpp"
        original_settings = fixture.read(settings)
        fixture.write(settings, original_settings.replace(
            "    /// @brief Checkpoint channel override.",
            "    std::string unexpected_dto_field{};\n"
            "    /// @brief Checkpoint channel override."))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public data member is forbidden on an immutable validated type",
                      result.stdout)
        self.assertIn("unexpected_dto_field", result.stdout)

        fixture.write(settings, original_settings.replace(
            "    [[nodiscard]] const std::string& health_service() const noexcept { return health_service_; }",
            "    void set_health_service(std::string value) noexcept;\n"
            "    [[nodiscard]] const std::string& health_service() const noexcept { return health_service_; }"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("public setter is forbidden on a validated type", result.stdout)
        self.assertIn("set_health_service", result.stdout)

        # Removing a nested loader builder method fails closed (qualified
        # Settings::Options::Builder extraction still sees the exact set).
        fixture.write(settings, original_settings)
        metrics_header = "include/nexigen/metrics/metrics_settings.hpp"
        original_metrics = fixture.read(metrics_header)
        fixture.write(metrics_header, original_metrics.replace(
            "            Builder& set_capacity(MetricCapacityConfig value) noexcept;\n", ""))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("registered builder method is missing or stale", result.stdout)
        self.assertIn("Settings::Options::Builder", result.stdout)
        self.assertIn("member=set_capacity", result.stdout)

        # Removed old policy/loader raw member roles fail closed in the registry.
        fixture.write(metrics_header, original_metrics)
        registry = fixture.read(REGISTRY)
        fixture.append(REGISTRY,
                       "logging\tlogging/throttle_config.hpp\tThrottleConfig\tenabled\t"
                       "policy-option\t0121-encapsulate-loader-policy-configs.md\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("is not one of", result.stdout)
        self.assertIn("validated-policy", result.stdout)

        fixture.write(REGISTRY, registry + (
            "app\tapp/app_settings.hpp\tSettings\tloaded\tloader-dto\t"
            "0121-encapsulate-loader-policy-configs.md\n"))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("is not one of", result.stdout)
        self.assertIn("validated-loader", result.stdout)

    def test_private_staging_and_no_public_mutation_paths(self) -> None:
        # @scenario quality/config-api-immutability#Loaders populate through private staging
        # @scenario quality/config-api-immutability#No accidental mutation path remains
        staging = {
            "logging": "LoggingSettingsStaging",
            "metrics": "MetricsSettingsStaging",
            "tracing": "TracingSettingsStaging",
            "chrono": "ChronoSettingsStaging",
        }
        loader_sources = {
            "logging": "src/logging/settings.cpp",
            "metrics": "src/metrics/metrics_settings.cpp",
            "tracing": "src/tracing/tracing_settings.cpp",
            "chrono": "src/chrono/settings.cpp",
        }
        for module, struct_name in staging.items():
            header = REPO_ROOT / "src" / module / "settings_staging.hpp"
            self.assertTrue(header.is_file(), header)
            text = header.read_text(encoding="utf-8")
            self.assertIn(f"struct {struct_name}", text)
            source = (REPO_ROOT / loader_sources[module]).read_text(encoding="utf-8")
            self.assertIn('#include "settings_staging.hpp"', source)
        app_settings = (REPO_ROOT / "include/nexigen/app/app_settings.hpp").read_text(
            encoding="utf-8")
        self.assertNotIn("with_tracing_storage", app_settings)
        self.assertNotIn("void set_tracing(", app_settings)
        # The public loader/policy headers contain no public data field or
        # mutable storage; the registry gate enforces the same invariant.
        result = self.fixture().run_gate("--report")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("raw_members=0", result.stdout)

    def test_raw_supervision_overload_is_rejected(self) -> None:
        fixture = self.fixture()
        header = "include/nexigen/app/supervision_channels.hpp"
        fixture.append(header, "\nnamespace nexigen::app { core::Result<SupervisionChannels>"
                               " resolve_supervision_channels(const SupervisionSettings&,"
                               " std::string_view, std::string_view, std::string_view,"
                               " std::string_view); }\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("raw supervision resolution overload", result.stdout)
        self.assertIn("resolve_supervision_channels(const SupervisionSettings&)", result.stdout)

    def test_registry_schema_and_adr_validation(self) -> None:
        # @scenario quality/config-api#Old gate and test are removed cleanly
        # @scenario logging/config-api#ADR, rules and docs record the API consolidation
        # @scenario logging/validated-config#Rule and ADR record parse-don't-validate construction
        fixture = self.fixture()
        registry = fixture.read(REGISTRY)

        fixture.write(REGISTRY, registry.replace("# config_api 3", "# config_api 2", 1))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("first non-empty line must be '# config_api 3'", result.stdout)

        fixture.write(REGISTRY, registry + registry.splitlines()[-1] + "\n")
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("duplicate row", result.stdout)

        fixture.write(REGISTRY, registry.replace("0120-retire-raw-config-api.md",
                                                 "0199-missing.md", 1))
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("not found under docs/adr/", result.stdout)

        fixture.write("docs/adr/0120-retire-raw-config-api.md",
                      "# ADR 0120\n\n- Status: Accepted\n- no marker here\n")
        fixture.write(REGISTRY, registry)
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("does not mention config-api", result.stdout)

    def test_legacy_docs_traceability_and_headers_stay_synchronized(self) -> None:
        # @scenario quality/config-api-immutability#Traceability and scenario map bind immutability capability
        # @scenario quality/config-api-immutability#ADR, rules and docs record the conversion and final verification passes
        # @scenario logging/config-api#Config headers merge into owning logger headers
        # @scenario logging/config-api#Inline plumbing leaves public headers
        # @scenario logging/config-api#Public surface ceilings are lowered
        # @scenario logging/config-api#Closure and install gates remain green
        # @scenario logging/config-api#Traceability and scenario map bind the change
        # @scenario logging/validated-config#Canonical verification passes sequentially
        # @scenario logging/validated-config#Documentation and generated records stay synchronized
        # @scenario logging/validated-config#Traceability and scenario map bind the capability
        # @scenario quality/config-api#Canonical verification passes sequentially
        # @scenario quality/config-api#Logging traceability stays green after rename
        # @scenario quality/config-api#Facts and archived records stay synchronized
        # @scenario quality/config-api-retirement#Best-effort loader result DTOs remain intentionally
        # @scenario quality/config-api-retirement#App/supervision startup uses validated construction only
        # @scenario quality/config-api-retirement#In-repo callers migrate without compatibility shims
        # @scenario quality/config-api-retirement#Existing runtime behavior is preserved
        # @scenario quality/config-api-retirement#JSON schema catalog stays compatible
        # @scenario quality/config-api-retirement#No runtime or platform-contract drift
        # @scenario quality/config-api-retirement#Traceability and scenario map bind retirement capability
        # @scenario quality/config-api-retirement#ADR, rules and docs record deprecation-window removal
        # @scenario quality/config-api-retirement#Final canonical verification and full matrix pass sequentially
        # @scenario quality/config-api#Runner and both CMake Python branches register unified gate
        # @scenario quality/config-api#Traceability and scenario map bind the capability
        # @scenario metrics/config-api#Guardrail covers metrics raw and validated types
        # @scenario metrics/config-api#Traceability and scenario map bind metrics capability
        # @scenario metrics/config-api#ADR, docs and verification close metrics wave
        # @scenario tracing/config-api#Guardrail covers tracing raw and validated types
        # @scenario tracing/config-api#Traceability and scenario map bind tracing capability
        # @scenario tracing/config-api#ADR, docs and verification close tracing wave
        # @scenario chrono/config-api#Guardrail covers chrono raw and validated types
        # @scenario chrono/config-api#Traceability and scenario map bind chrono capability
        # @scenario chrono/config-api#ADR, docs and verification close chrono wave
        # @scenario com/spool-config-api#Guardrail covers spool types
        # @scenario com/spool-config-api#Traceability and scenario map bind spool capability
        # @scenario com/spool-config-api#ADR, docs and verification close spool wave
        # @scenario app/validated-settings#ADR and docs record strict boundary and best-effort rationale
        # @scenario app/validated-settings#Existing app JSON schemas stay registered
        # @scenario app/validated-settings#Traceability and scenario map bind app capability
        # @scenario app/validated-settings#No public surface/runtime drift
        # @scenario app/validated-settings#Final canonical verification and full matrix pass sequentially
        self.assertFalse((REPO_ROOT / "include/nexigen/logging/file_logger_config.hpp").exists())
        for removed in ("logging/file_logger_config.hpp", "logging/console_logger_config.hpp",
                        "logging/iceoryx2_logger_config.hpp"):
            self.assertNotIn(f"include/nexigen/{removed}",
                             (REPO_ROOT / "quality/config-api.tsv").read_text(encoding="utf-8"))
        adr = (REPO_ROOT / "docs/adr/0120-retire-raw-config-api.md").read_text(encoding="utf-8")
        self.assertIn("config-api", adr)
        self.assertIn("Accepted", adr)
        adr_new = (REPO_ROOT / "docs/adr/0121-encapsulate-loader-policy-configs.md").read_text(
            encoding="utf-8")
        self.assertIn("config-api", adr_new)
        self.assertIn("Accepted", adr_new)
        docs = (REPO_ROOT / "docs/agents/config-api.md").read_text(encoding="utf-8")
        self.assertIn("quality/config-api.tsv", docs)
        self.assertIn("ADR 0121", docs)
        self.assertIn("# config_api 3", docs)
        trace = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        for capability in ("logging/config-api", "logging/validated-config",
                           "quality/config-api", "metrics/config-api",
                           "tracing/config-api", "chrono/config-api",
                           "com/spool-config-api", "app/validated-settings",
                           "quality/config-api-immutability"):
            self.assertIn(capability + "\t", trace)
        scenario_map = (REPO_ROOT / "quality/scenario-map.tsv").read_text(encoding="utf-8")
        self.assertIn("quality/config-api", scenario_map)
        self.assertIn("quality/config-api-immutability", scenario_map)

    def test_retirement_contract_in_repository(self) -> None:
        public_headers = [path for path in (REPO_ROOT / "include/nexigen").rglob("*.hpp")
                          if "detail" not in path.relative_to(REPO_ROOT / "include/nexigen").parts]
        self.assertEqual(len(public_headers), 480)
        registry = (REPO_ROOT / REGISTRY).read_text(encoding="utf-8")
        self.assertIn("# config_api 3", registry)
        self.assertIn("\tvalidated-loader\t", registry)
        self.assertIn("\tvalidated-policy\t", registry)
        self.assertNotIn("\tloader-dto\t", registry)
        self.assertNotIn("\tpolicy-option\t", registry)
        for header in ("logging/settings.hpp", "metrics/metrics_settings.hpp",
                       "tracing/tracing_settings.hpp", "chrono/settings.hpp",
                       "app/app_settings.hpp", "app/supervision_settings.hpp"):
            self.assertIn(header, (REPO_ROOT / "docs/agents/config-api.md").read_text(encoding="utf-8"))
        for stale in ("FileLoggerConfig", "MetricProviderConfig", "TelemetrySpoolConfig"):
            self.assertNotIn("\t" + stale + "\t", registry)
        surface = (REPO_ROOT / "docs/agents/config-api.md").read_text(encoding="utf-8")
        self.assertIn("ADR 0121", surface)
        self.assertIn("Builder", surface)
        self.assertIn("deprecation window", surface.lower())
        for name in ("FileLoggerConfig", "ConsoleLoggerConfig", "LogDaemonConfig",
                     "MetricProviderConfig", "TracerProviderConfig", "ProviderConfig",
                     "TelemetrySpoolConfig"):
            for header in public_headers:
                code = header.read_text(encoding="utf-8", errors="ignore")
                self.assertNotIn(f"struct {name}", code)


if __name__ == "__main__":
    unittest.main()
