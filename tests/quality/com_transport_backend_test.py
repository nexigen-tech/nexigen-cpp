#!/usr/bin/env python3
"""Scenario tests for capability com/transport-backend (ADR 0136)."""

from __future__ import annotations

import functools
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CAPABILITY = "com/transport-backend"
MARKER = "@" + "scenario"


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    return subprocess.run(cmd + list(args), cwd=ROOT, capture_output=True, text=True,
                          timeout=120)


@functools.lru_cache(maxsize=None)
def gate(script: str, *args: str) -> str:
    result = run(f"cmake/{script}", *args, root=ROOT)
    assert result.returncode == 0, f"{script} failed:\n{result.stdout}{result.stderr}"
    return result.stdout + result.stderr


def headings(path: Path) -> list[str]:
    pat = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pat.match(line.strip())) is not None]


def annotations(path: Path) -> list[str]:
    pat = re.compile(rf"{re.escape(MARKER)} {re.escape(CAPABILITY)}#(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pat.search(line)) is not None]


def archived() -> bool:
    return (ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file()


def installed_headers() -> list[Path]:
    return sorted((ROOT / "include" / "nexigen").rglob("*.hpp"))


class ComTransportBackendTest(unittest.TestCase):
    # @scenario com/transport-backend#Installed headers contain no iox2
    # @scenario com/compiled-units#Public transport headers stay transport-free
    def test_installed_headers_contain_no_iox2(self) -> None:
        headers = installed_headers()
        self.assertEqual(len(headers), 534)
        self.assertEqual(len([p for p in headers if "/detail/" not in p.as_posix()]), 480)
        for path in headers:
            text = path.read_text(encoding="utf-8")
            self.assertNotRegex(text, r"#\s*include\s*[<\"][^>\"]*iox2", str(path))
            code = "\n".join(line.split("//", 1)[0] for line in text.splitlines())
            self.assertNotIn("iox2", code, str(path))
            self.assertNotIn("namespace iox2", text, str(path))
        output = gate("check_com_dependencies.py")
        self.assertIn("64 header(s): 64 vocabulary, 0 transport", output)
        self.assertIn("installed headers check ok (534 header(s))", output)
        compiler = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
        json_inc = next((p for p in sorted(ROOT.glob("build*/_deps/nlohmann_json-src/include"))
                         if p.is_dir()), None)
        if compiler and json_inc is not None:
            probe = ("#include <nexigen/com/pubsub/error.hpp>\n"
                     "#include <nexigen/com/transport_backend.hpp>\n")
            result = subprocess.run(
                [compiler, "-std=c++23", "-fsyntax-only", "-x", "c++", "-",
                 f"-I{ROOT / 'include'}", f"-I{json_inc}"],
                input=probe, cwd=ROOT, capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario com/transport-backend#Error vocabulary stays pure and namespace exception retires
    def test_error_vocabulary_pure_and_namespace_exception_retires(self) -> None:
        error_header = read("include/nexigen/com/pubsub/error.hpp")
        for token in ("namespace iox2", "map_error", "iox2"):
            self.assertNotIn(token, error_header)
        self.assertNotIn("com/pubsub/error.hpp\tiox2",
                         read("cmake/module-namespace-exceptions.tsv"))
        exceptions = [line for line in read("cmake/module-namespace-exceptions.tsv").splitlines()
                      if line and not line.startswith("#")]
        self.assertEqual(len(exceptions), 11)
        self.assertIn("ok (11 exception(s))", gate("check_module_namespace.py"))
        private_header = read("src/com/backend/iceoryx2/error_mapping.hpp")
        private_source = read("src/com/backend/iceoryx2/error_mapping.cpp")
        self.assertIn("namespace nexigen::com::detail", private_header)
        self.assertIn("namespace iox2", private_header)
        self.assertEqual(private_header.count("Error map_error("), 27)
        self.assertEqual(private_source.count("Error map_error("), 27)

    # @scenario com/transport-backend#Public native handles are gone
    def test_public_native_handles_gone(self) -> None:
        for path in installed_headers():
            text = path.read_text(encoding="utf-8")
            self.assertNotRegex(text, r"(?<!backend_)\bhandle\(\)", str(path))
            self.assertNotIn("iox2::", text, str(path))
            self.assertNotIn("iox2_", text, str(path))
        for relative in ("include/nexigen/com/pubsub/sample.hpp",
                         "include/nexigen/com/pubsub/sample_mut.hpp",
                         "include/nexigen/com/event/event.hpp",
                         "include/nexigen/com/transport_backend.hpp"):
            self.assertIn("void*", read(relative), relative)
        for root in ("src", "tools", "examples"):
            for path in (ROOT / root).rglob("*"):
                if (path.is_file() and path.suffix in {".cpp", ".hpp", ".h"}
                        and "src/com/backend/" not in path.as_posix()
                        and "tests/support/com_raw_test_support.hpp" not in path.as_posix()):
                    self.assertNotRegex(path.read_text(encoding="utf-8", errors="ignore"),
                                        r"#\s*include\s*<iox2/", str(path))

    # @scenario com/transport-backend#Header surface stays net-zero
    def test_header_surface_stays_net_zero(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/com/variable_payload_type.hpp").exists())
        self.assertTrue((ROOT / "include/nexigen/com/transport_backend.hpp").is_file())
        budget = gate("check_build_budget.py")
        self.assertIn("480 public header(s)", budget)
        self.assertIn("header ratio 0.9339 (480 headers / 514 cpp)", budget)
        self.assertEqual(
            [line for line in read("cmake/public-surface.tsv").splitlines()
             if line and not line.startswith("#")], [])
        groups = [line for line in read("cmake/com-groups.tsv").splitlines()
                  if line and not line.startswith("#")]
        self.assertEqual(len(groups), 64)
        self.assertTrue(all(line.endswith("\tvocabulary") for line in groups))
        self.assertIn("com/transport_backend.hpp\tvocabulary", groups)
        self.assertNotIn("com/variable_payload_type.hpp", groups)
        self.assertEqual(read("cmake/com-vocabulary-baseline.tsv").splitlines()[-1],
                         "# ceiling\t0")

    # @scenario com/transport-backend#Default configure selects iceoryx2 backend
    def test_default_configure_selects_iceoryx2_backend(self) -> None:
        root_cmake = read("CMakeLists.txt")
        self.assertIn('set(NEXIGEN_COM_BACKEND "iceoryx2" CACHE STRING', root_cmake)
        self.assertIn('if(NEXIGEN_ENABLE_COM AND NEXIGEN_COM_BACKEND STREQUAL "iceoryx2")',
                      root_cmake)
        com_cmake = read("src/com/CMakeLists.txt")
        self.assertIn("backend/iceoryx2/error_mapping.cpp", com_cmake)
        self.assertIn("backend/iceoryx2/raw_subscriber.cpp", com_cmake)
        self.assertIn("backend/iceoryx2/transport_backend.cpp", com_cmake)
        self.assertIn("backend/stub/transport_backend.cpp", com_cmake)
        self.assertIn("target_link_libraries(nexigen_com PRIVATE nexigen::_com_backend_iceoryx2)",
                      com_cmake)
        for cache in sorted(ROOT.glob("build*/CMakeCache.txt")):
            text = cache.read_text(encoding="utf-8", errors="ignore")
            if ("NEXIGEN_ENABLE_COM:BOOL=ON" in text
                    and "NEXIGEN_COM_BACKEND:STRING=stub" not in text
                    and "NEXIGEN_COM_BACKEND:STRING=" in text):
                self.assertIn("NEXIGEN_COM_BACKEND:STRING=iceoryx2", text, str(cache))

    # @scenario com/transport-backend#Stub configure avoids iceoryx2 dependency
    def test_stub_configure_avoids_iceoryx2_dependency(self) -> None:
        com_cmake = read("src/com/CMakeLists.txt")
        self.assertNotRegex(com_cmake, r"file\s*\(GLOB")
        self.assertIn("else()\n    set(NEXIGEN_COM_BACKEND_SOURCES\n        backend/stub/transport_backend.cpp)",
                      com_cmake)
        json_inc = next((p for p in sorted(ROOT.glob("build*/_deps/nlohmann_json-src"))
                         if p.is_dir()), None)
        if json_inc is not None and shutil.which("cmake"):
            with tempfile.TemporaryDirectory(prefix="nexigen-stub-cfg-") as tmp:
                build = Path(tmp) / "build"
                baseline = Path(tmp) / "configure-stub.tsv"
                result = subprocess.run(
                    ["cmake", "-S", str(ROOT), "-B", str(build), "-G", "Ninja",
                     "-DNEXIGEN_ENABLE_COM=ON", "-DNEXIGEN_COM_BACKEND=stub",
                     "-DNEXIGEN_BUILD_TESTS=OFF", "-DNEXIGEN_BUILD_EXAMPLES=OFF",
                     "-DNEXIGEN_BUILD_TOOLS=OFF", "-DNEXIGEN_BUILD_OBSERVE=OFF",
                     f"-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON={json_inc}",
                     f"-DNEXIGEN_CONFIGURE_BASELINE={baseline}"],
                    capture_output=True, text=True, timeout=120)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="ignore")
                self.assertIn("NEXIGEN_COM_BACKEND:STRING=stub", cache)
                text = baseline.read_text(encoding="utf-8").lower()
                self.assertNotIn("iceoryx2-cxx", text)
                self.assertNotIn("iox2", text)

    # @scenario com/transport-backend#Unknown backend fails closed
    def test_unknown_backend_fails_closed(self) -> None:
        self.assertIn("Unsupported NEXIGEN_COM_BACKEND", read("CMakeLists.txt"))
        self.assertIn("allowed values: iceoryx2, stub", read("CMakeLists.txt"))
        with tempfile.TemporaryDirectory(prefix="nexigen-bad-backend-") as tmp:
            result = subprocess.run(
                ["cmake", "-S", str(ROOT), "-B", str(Path(tmp) / "build"), "-G", "Ninja",
                 "-DNEXIGEN_ENABLE_COM=ON", "-DNEXIGEN_COM_BACKEND=bogus",
                 "-DNEXIGEN_BUILD_TESTS=OFF", "-DNEXIGEN_BUILD_EXAMPLES=OFF",
                 "-DNEXIGEN_BUILD_TOOLS=OFF", "-DNEXIGEN_BUILD_OBSERVE=OFF"],
                capture_output=True, text=True, timeout=60)
            self.assertNotEqual(result.returncode, 0)
            diagnostic = " ".join((result.stderr + result.stdout).split())
            self.assertIn("Unsupported NEXIGEN_COM_BACKEND", diagnostic)
            self.assertIn("iceoryx2, stub", diagnostic)

    # @scenario com/transport-backend#Public consumers see no iceoryx2 include path
    def test_public_consumers_see_no_iceoryx2_include_path(self) -> None:
        self.assertIn("target_link_libraries(nexigen_com PRIVATE nexigen::_com_backend_iceoryx2)",
                      read("src/com/CMakeLists.txt"))
        self.assertNotRegex(read("src/com/CMakeLists.txt"),
                            r"target_link_libraries\(nexigen_com PUBLIC[^)]*iceoryx2")
        self.assertNotIn("@NEXIGEN_CONFIG_COM_DEPENDENCY@",
                         read("cmake/nexigenConfig.cmake.in"))
        self.assertIn("@NEXIGEN_CONFIG_COM_BACKEND_BLOCK@",
                      read("cmake/nexigenConfig.cmake.in"))
        self.assertIn("PATH_VARS CMAKE_INSTALL_LIBDIR", read("CMakeLists.txt"))
        self.assertIn('COM_BACKEND" == "stub"', read("tests/packaging/smoke_test.sh"))
        for commands in sorted(ROOT.glob("build*/compile_commands.json")):
            text = commands.read_text(encoding="utf-8", errors="ignore")
            for entry in re.findall(r'"command":\s*"([^"]*)"', text):
                if "src/com/backend/" in entry or "tests/com/" in entry:
                    continue
                self.assertNotRegex(entry, r"-(?:I|isystem|iquote)\S*(?:iox2|iceoryx2)",
                                    str(commands))
                self.assertNotRegex(entry, r"-D\S*(?:iox2|iceoryx2)", str(commands))

    # @scenario com/transport-backend#Zero-copy pub-sub and custom headers survive type erasure
    def test_zero_copy_pubsub_and_custom_headers_survive(self) -> None:
        backend_header = read("include/nexigen/com/transport_backend.hpp")
        for symbol in ("pub_sub_loan", "pub_sub_send", "pub_sub_send_copy",
                       "pub_sub_receive", "void** payload", "void** user_header",
                       "wire_type_size", "wire_type_alignment"):
            self.assertIn(symbol, backend_header)
        backend = read("src/com/backend/iceoryx2/transport_backend.cpp")
        for symbol in ("iox2_service_builder_pub_sub_set_payload_type_details",
                       "iox2_service_builder_pub_sub_set_user_header_type_details",
                       "iox2_publisher_loan_slice_uninit", "iox2_sample_payload",
                       "iox2_sample_user_header"):
            self.assertIn(symbol, backend)
        self.assertIn("Publication is allocation-free", read("tests/com/com_pubsub_test.cpp"))
        self.assertIn("IncompatibleTypeLayout",
                      read("src/com/backend/iceoryx2/error_mapping.cpp"))
        self.assertIn("IOX2_TYPE_NAME", backend_header)
        self.assertIn('"__cxx__abi__"', backend_header)
        self.assertIn('return "()";', backend_header)

    # @scenario com/transport-backend#Events waitset request-response and field keep contracts
    def test_events_waitset_request_response_field_contracts(self) -> None:
        backend_header = read("include/nexigen/com/transport_backend.hpp")
        for symbol in ("event_notifier_notify", "event_listener_blocking_wait",
                       "wait_set_wait_and_process", "wait_set_attach_deadline",
                       "request_response_client_create", "request_response_server_create",
                       "active_request_send_copy", "field_create", "field_entry_update",
                       "field_listener_open"):
            self.assertIn(symbol, backend_header)
        self.assertIn("EventConsumerSet",
                      read("tests/com/event_system_waitset_test.cpp"))
        self.assertIn("EventChannel",
                      read("tests/com/event_system_transport_test.cpp"))
        services = read("tests/com/com_services_test.cpp")
        for token in ("Client", "Server", "Field", "FieldListener"):
            self.assertIn(token, services)

    # @scenario com/transport-backend#Runtime schema and raw introspection stay compatible
    def test_runtime_schema_and_raw_introspection_compatible(self) -> None:
        raw_header = read("include/nexigen/com/pubsub/raw_subscriber.hpp")
        self.assertIn("void* node_", raw_header)
        self.assertIn("void* subscriber_", raw_header)
        self.assertIn("RawSubscriber", read("src/com/backend/iceoryx2/raw_subscriber.cpp"))
        header = read("include/nexigen/com/transport_backend.hpp")
        for token in ('std::is_same_v<T, void>', 'T::IOX2_TYPE_NAME',
                      'std::string("__cxx__abi__") + typeid(T).name()',
                      "// NX_ALLOW_RTTI COM wire identity"):
            self.assertIn(token, header)
        self.assertNotIn("TypeNameSpecialization", header)
        self.assertNotIn("iox2::TypeNameSpecialization", read("docs/agents/quality-gates.md"))
        for symbol in ("query_pub_sub_service_shape", "iox2_service_builder_pub_sub_set_payload_type_details"):
            self.assertIn(symbol, read("src/com/backend/iceoryx2/transport_backend.cpp"))
        self.assertIn("RawSubscriber", read("tests/com/com_vocabulary_test.cpp"))

    # @scenario com/transport-backend#Hot path and budgets are measured
    def test_hot_path_and_budgets_measured(self) -> None:
        budgets = read("quality/latency-budget.tsv")
        for row in ("com_publish_receive\tlatency.p999\t688\t",
                    "waitset_try_wait_drain\tlatency.p999\t6435\t",
                    "logging_emit_drain\tlatency.p999\t392513\t"):
            self.assertIn(row, budgets)
        for relative in ("tests/com/com_pubsub_test.cpp",
                         "tests/com/event_system_transport_test.cpp",
                         "tests/com/event_system_waitset_test.cpp"):
            self.assertIn("g_count_allocations", read(relative))
        self.assertIn("g_alloc_used == arena_before", read("tests/logging/latency_test.cpp"))
        allowed_align64 = {
            "include/nexigen/com/event/hardware_event.hpp",
            "include/nexigen/com/pubsub/publisher.hpp",
            "include/nexigen/com/pubsub/variable_publisher.hpp",
            "include/nexigen/com/pubsub/variable_subscriber.hpp",
        }
        for path in (ROOT / "include/nexigen/com").rglob("*.hpp"):
            text = path.read_text(encoding="utf-8")
            rel = path.relative_to(ROOT).as_posix()
            self.assertNotIn("std::mutex", text, rel)
            if re.search(r"alignas\s*\(\s*64\s*\)", text):
                self.assertIn(rel, allowed_align64, rel)
        self.assertIn("run_com_publish_receive", read("benchmarks/latency/com_scenarios.cpp"))
        self.assertIn("run_waitset_try_wait_drain",
                      read("benchmarks/latency/com_scenarios.cpp"))

    # @scenario com/transport-backend#Stub build compiles and links without iceoryx2
    def test_stub_build_compiles_and_links_without_iceoryx2(self) -> None:
        stub = read("src/com/backend/stub/transport_backend.cpp")
        self.assertNotRegex(stub, r"#\s*include\s*[<\"][^>\"]*(?:iox2|iceoryx2)")
        signature = re.findall(
            r"\[\[nodiscard\]\]\s+Error\s+(\w+)\(", read("include/nexigen/com/transport_backend.hpp"))
        self.assertGreaterEqual(len(signature), 30)
        for name in signature:
            self.assertIn(f"{name}(", stub)
        for cache_dir in sorted(ROOT.glob("build*")):
            cache = cache_dir / "CMakeCache.txt"
            if cache.is_file() and "NEXIGEN_COM_BACKEND:STRING=stub" in cache.read_text(
                    encoding="utf-8", errors="ignore"):
                self.assertTrue((cache_dir / "src/com/libnexigen_com.a").is_file(), str(cache_dir))

    # @scenario com/transport-backend#Stub API smoke uses only transport-neutral com
    def test_stub_api_smoke_uses_only_transport_neutral_com(self) -> None:
        smoke = read("tests/com/stub_backend_smoke_test.cpp")
        self.assertNotRegex(smoke, r"#\s*include\s*[<\"][^>\"]*(?:iox2|iceoryx2)")
        self.assertIn("#include <nexigen/com/pubsub/error.hpp>", smoke)
        self.assertIn("Error::CreationFailed", smoke)
        self.assertIn("ServiceName::create", smoke)
        self.assertIn("pub-sub fails closed", smoke)
        probe = read("tests/com/stub_public_headers_probe.cpp")
        self.assertIn("#include <nexigen/com/transport_backend.hpp>", probe)
        self.assertIn("#include <nexigen/logging/com_logger.hpp>", probe)
        self.assertIn('#include <nexigen/com/', probe)
        self.assertIn("nexigen_com_stub_smoke_tests", read("tests/CMakeLists.txt"))
        self.assertIn("nexigen_com_public_headers_probe", read("tests/CMakeLists.txt"))

    # @scenario com/transport-backend#Stub stays isolated from production default
    def test_stub_stays_isolated_from_production_default(self) -> None:
        self.assertIn('set(NEXIGEN_COM_BACKEND "iceoryx2" CACHE STRING', read("CMakeLists.txt"))
        matrix = [line for line in read("quality/test-matrix.tsv").splitlines()
                  if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)
        self.assertFalse(any("stub" in line for line in matrix))
        adr = read("docs/adr/0136-com-transport-backend-seam.md")
        self.assertIn("non-production", adr.lower())
        self.assertIn("stub", adr)
        self.assertIn("NEXIGEN_COM_BACKEND", adr)
        self.assertIn("stub", read("docs/architecture.md").lower())

    # @scenario com/transport-backend#No component source branches on backend
    def test_no_component_source_branches_on_backend(self) -> None:
        for root in ("src", "include"):
            for path in (ROOT / root).rglob("*"):
                if (not path.is_file() or path.suffix not in {".cpp", ".hpp", ".h"}
                        or path.relative_to(ROOT).as_posix().startswith(("src/com/", "include/nexigen/com/"))):
                    continue
                text = path.read_text(encoding="utf-8", errors="ignore")
                self.assertNotIn("NEXIGEN_COM_BACKEND", text, str(path))
                self.assertNotIn("com/backend/", text, str(path))
        for relative in ("src/logging/com_logger_config.cpp", "src/app/application.cpp",
                         "src/metrics/provider.cpp", "src/tracing/provider.cpp"):
            self.assertNotIn("COM_BACKEND", read(relative), relative)

    # @scenario com/transport-backend#Encapsulation gate rejects iox2 leaks
    def test_encapsulation_gate_rejects_iox2_leaks(self) -> None:
        self.assertIn("installed headers check ok (534 header(s))",
                      gate("check_com_dependencies.py"))
        with tempfile.TemporaryDirectory(prefix="nexigen-encapsulation-") as tmp:
            root = Path(tmp)
            (root / "include/nexigen/logging").mkdir(parents=True)
            (root / "cmake").mkdir()
            (root / "include/nexigen/logging/leak.hpp").write_text(
                "#pragma once\n#include <iox2/iceoryx2.hpp>\nnamespace iox2 {\nstruct X {};\n}\n",
                encoding="utf-8")
            (root / "cmake/com-groups.tsv").write_text(
                "# header\tgroup\n", encoding="utf-8")
            leak = run("cmake/check_com_dependencies.py", root=root)
            self.assertEqual(leak.returncode, 1, leak.stdout + leak.stderr)
            self.assertIn("logging/leak.hpp:2:", leak.stdout)
            self.assertIn("logging/leak.hpp:3: forbidden namespace iox2 block", leak.stdout)

    # @scenario com/transport-backend#Docs and ADR record replaceable boundary
    def test_docs_and_adr_record_replaceable_boundary(self) -> None:
        adr = read("docs/adr/0136-com-transport-backend-seam.md")
        for token in ("Accepted", "2026-12-29", "0136", "transport-neutral",
                      "NEXIGEN_COM_BACKEND", "iceoryx2", "stub", "opaque",
                      "typeid", "Rejected alternatives", "Verification", "Migration",
                      "record_archive_fact_corrections.py", "behaviorally and API-compatible",
                      "include/header-relocation", "telemetry_spool_config.hpp"):
            self.assertIn(token, adr, token)
        spec = read("openspec/specs/com/transport-backend/spec.md")
        self.assertIn("include/header-relocation", spec)
        self.assertIn("0136-com-transport-backend-seam.md", read("docs/adr/README.md"))
        for relative in ("AGENTS.md", "README.md", "CHANGELOG.md", "openspec/config.yaml",
                         "GLOSSARY.md", "GLOSSARY_RUS.md", "docs/agents/quality-gates.md",
                         "docs/agents/architecture-rules.md", "docs/architecture.md"):
            self.assertIn("0136", read(relative), relative)
        architecture = read("docs/architecture.md")
        for token in ("private backend", "iceoryx2", "stub", "transport-free"):
            self.assertIn(token, architecture.lower(), token)
        rules = read("docs/agents/architecture-rules.md")
        self.assertIn("transport-free", rules.lower())

    # @scenario com/transport-backend#Capability tests and records bind the seam
    def test_capability_tests_and_records_bind_seam(self) -> None:
        path = Path(__file__)
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        spec = (ROOT / "openspec/specs" / CAPABILITY / "spec.md" if archived() else
                ROOT / "openspec/changes/com-transport-backend-seam/specs"
                / CAPABILITY / "spec.md")
        names = headings(spec)
        self.assertEqual(len(names), 23)
        declared = annotations(path) + annotations(
            ROOT / "tests/packaging/smoke_test.sh")
        self.assertEqual(len(declared), 23)
        self.assertEqual(set(declared), set(names))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_com_transport_backend_test"), 4)
        self.assertIn("tests/quality/com_transport_backend_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        expected = read("openspec/changes/com-transport-backend-seam/expected-facts.tsv") \
            if not archived() else ""
        if expected:
            self.assertIn("274\t276", expected)
            self.assertIn("capabilities\t248\t249", expected)
        if archived():
            trace = next((line for line in read("quality/traceability.tsv").splitlines()
                          if line.startswith(CAPABILITY + "\t")), "")
            self.assertIn("nexigen_com_transport_backend_test", trace)
            risk = next((line.split("\t") for line in read("quality/traceability-risk.tsv").splitlines()
                         if line.startswith(CAPABILITY + "\t")), [])
            self.assertEqual(risk[1:3], ["standard", "100.0"])
            self.assertIn("23/23", risk[3])
            mapped = [line for line in read("quality/scenario-map.tsv").splitlines()
                      if line.startswith(CAPABILITY + "\t")]
            self.assertEqual(len(mapped), 23)
            facts = gate("check_architecture_docs.py", "--show-facts")
            for token in ("modules: 18", "headers_total: 534", "headers_public: 480",
                          "headers_detail: 54", "source_cpp: 276", "cli_tools: 22",
                          "capabilities: 250", "requirements: 1922", "scenarios: 5909",
                          "adrs: 140", "archived_changes: 434"):
                self.assertIn(token, facts)

    # @scenario com/transport-backend#Final verification and closeout are fresh
    def test_final_verification_and_closeout_fresh(self) -> None:
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        self.assertEqual(len([line for line in read("quality/test-matrix.tsv").splitlines()
                              if line and not line.startswith("#")]), 8)
        adr = read("docs/adr/0136-com-transport-backend-seam.md")
        for token in ("run-test-matrix.sh", "coverage-com", "Debug", "Release", "TSan", "ASan",
                      "record_archive_fact_corrections.py", "com-transport-backend-seam"):
            self.assertIn(token, adr, token)
        ledger = read("quality/archive-fact-corrections.tsv").splitlines()
        self.assertEqual(ledger[0], "# archive_fact_corrections 1")
        if archived():
            keys = []
            for line in ledger[2:]:
                if not line.strip() or line.startswith("#"):
                    continue
                cells = line.split("\t")
                if (cells[3] == "com-transport-backend-seam"
                        and cells[1] == "2026-12-29"):
                    keys.append((cells[0], cells[3], cells[1]))
            self.assertTrue(keys, "missing archive-fact closeout snapshot rows")
            self.assertEqual(len(keys), len(set(keys)))
            self.assertEqual(len(ledger) - 2, 2076)


if __name__ == "__main__":
    unittest.main()
