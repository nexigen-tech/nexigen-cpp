#!/usr/bin/env python3
"""Scenario tests for generator decomposition, split tests and tooling records.

Covers scenarios 1-8 and 17-18 of capability
`quality/tooling-closeout-efficiency` (ADR 0127).
"""

from __future__ import annotations

import ast
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "quality"))
from quality_test_support import run_repo_script  # noqa: E402
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/tooling-closeout-efficiency"
sys.path.insert(0, str(CMAKE))
import archive_fact_corrections as ledger  # noqa: E402
import check_architecture_docs as docs_gate  # noqa: E402
import generate_json_schema_contracts as facade  # noqa: E402

ARCHIVE_ONE = "2026-12-19-archived-one"
LEDGER_HEADER = (
    ledger.CORRECTIONS_VERSION_HEADER + "\n" + ledger.CORRECTIONS_HEADER + "\n")

MODULES = (
    "cmake/generate_json_schema_contracts.py",
    "cmake/json_contract_model.py",
    "cmake/json_contract_compiler.py",
    "cmake/json_contract_render.py",
    "cmake/json_contract_guard.py",
)
SPLIT = (
    "tests/quality/json_schema_compiled_data_support.py",
    "tests/quality/json_schema_compiled_data_test.py",
    "tests/quality/json_schema_compiled_data_ownership_test.py",
)


def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def make_repo(root: Path) -> dict[str, int]:
    write(root / "cmake" / "layering.tsv",
          "# module\trank\tnote\ncore\t0\tvocabulary\n")
    write(root / "include" / "nexigen" / "core" / "a.hpp", "#pragma once\n")
    write(root / "src" / "core" / "a.cpp", "")
    write(root / "tools" / "nexigen-alpha" / "note.txt", "tool\n")
    write(root / "openspec" / "specs" / "q" / "c" / "spec.md",
          "# C\n\n## Purpose\n\nSynthetic capability for tooling tests.\n\n"
          "### Requirement: R\n\n#### Scenario: S\n")
    write(root / "docs" / "adr" / "0001-test.md", "# ADR 0001\n")
    write(root / "docs" / "adr" / "README.md", "# ADRs\n")
    write(root / "openspec" / "changes" / "active-closeout" / ".openspec.yaml",
          "schema: spec-driven\n")
    base = root / "openspec" / "changes" / "archive" / "2026-12-19-archived-one"
    write(base / ".openspec.yaml", "schema: spec-driven\n")
    write(base / "expected-facts.tsv", "# fact\tbefore\tafter\n")
    facts, errors = docs_gate.collect_facts(root)
    assert not errors, errors
    after = dict(facts)
    after["requirements"] = max(0, facts["requirements"] - 1)
    lines = ["# fact\tbefore\tafter"]
    for key in ledger.FACT_ORDER:
        lines.append(f"{key}\t{facts[key]}\t{after[key]}")
    write(base / "expected-facts.tsv", "\n".join(lines) + "\n")
    return facts


def run_script(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return run_repo_script(relative, *args)


def run_gate(script: str, *args: str) -> str:
    result = run_script(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, (
        f"{script} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


class ToolingCloseoutEfficiencyTest(unittest.TestCase):
    def test_cli_facade_preserves_write_check_and_report_behavior(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#CLI facade preserves write check and report behavior
        check = run_script("cmake/generate_json_schema_contracts.py",
                           "--root", str(ROOT), "--check")
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)
        self.assertIn("28 schema(s)", check.stdout)
        report = run_gate("check_json_contract_generated.py", "--report")
        for token in ("production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9",
                      "production_engine_copies=0",
                      "production_header_lines=390",
                      "production_unit_lines=5426",
                      "production_lines=5816"):
            self.assertIn(token, report)
        negative = run_script(
            "tests/quality/json_contract_generated_gate_test.py",
            "JsonContractGeneratedGateTest."
            "test_unsupported_keyword_or_malformed_schema_fails_generation")
        self.assertEqual(
            negative.returncode, 0, negative.stdout + negative.stderr)
        self.assertTrue(callable(facade.run_generate))

    def test_generator_helper_modules_are_bounded_and_acyclic(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Generator helper modules are bounded and acyclic
        measured = {
            relative: len((ROOT / relative).read_text(encoding="utf-8").splitlines())
            for relative in MODULES
        }
        for relative in MODULES[1:]:
            self.assertLessEqual(measured[relative], 600, relative)
        self.assertLessEqual(
            measured["cmake/generate_json_schema_contracts.py"], 200)
        adr = (ROOT / "docs/adr/0127-tooling-closeout-efficiency.md").read_text(
            encoding="utf-8")
        for count in measured.values():
            self.assertIn(str(count), adr)
        model_names = {
            "HEADER_PATH", "MANIFEST_PATH", "PRODUCTION_MANIFEST_PATH",
            "NO_INDEX", "TYPE_BITS", "FLAG_HAS_REF", "LITERAL_STRING",
            "HEADER_SECTION", "_ident", "production_header_path",
            "production_unit_path", "production_namespace",
            "production_symbol", "production_owner",
            "production_header_map", "production_output_map",
            "production_unit_map", "production_header_lines",
            "production_unit_lines", "production_generated_lines"}
        compiler_names = {
            "_escape_pointer", "_pointer_children", "_schema_children",
            "_collect_nodes", "LiteralEncoder", "compile_schema",
            "_profile_digest", "compile_contracts"}
        render_names = {
            "_cpp_string", "_view", "render_header",
            "_literal_kind", "render_manifest", "render_production_header",
            "render_production_unit", "render_production_manifest",
            "render_outputs"}
        guard_names = {
            "PRODUCTION_ENGINE_TOKENS", "PRODUCTION_HEADER_FORBIDDEN_TOKENS",
            "_production_guard_text_errors", "_production_ceiling_error",
            "production_runtime_guard", "_manifest_rows", "_header_sections",
            "_first_differing_field", "_production_manifest_rows",
            "_check_manifest_file", "_check_header_file", "check_outputs"}
        owners = (
            ("cmake/json_contract_model.py", model_names),
            ("cmake/json_contract_compiler.py", compiler_names),
            ("cmake/json_contract_render.py", render_names),
            ("cmake/json_contract_guard.py", guard_names),
        )
        for relative, expected in owners:
            tree = ast.parse((ROOT / relative).read_text(encoding="utf-8"))
            names = {node.name for node in tree.body
                     if isinstance(node, (ast.FunctionDef, ast.ClassDef))}
            names |= {target.id for node in tree.body
                      if isinstance(node, ast.Assign)
                      for target in node.targets
                      if isinstance(target, ast.Name)}
            self.assertTrue(expected <= names, (relative, expected - names))

    def test_gates_and_fixtures_import_clear_module_boundaries(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Gates and fixtures import clear module boundaries
        for relative in ("cmake/check_json_contract_generated.py",
                         "cmake/check_json_schema_enforcement.py"):
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertNotIn("generate_json_schema_contracts as generator", text)
            for module in ("json_contract_model", "json_contract_compiler"):
                self.assertIn(module, text, relative)
        for relative in ("cmake/check_json_contract_generated.py",
                         "cmake/check_json_schema_enforcement.py"):
            self.assertIn("json_contract_guard", (ROOT / relative).read_text(
                encoding="utf-8")) if relative.endswith("generated.py") else None
        self.assertIn("json_contract_guard",
                      (ROOT / "cmake/check_json_contract_generated.py").read_text(
                          encoding="utf-8"))
        for relative in ("tests/quality/json_schema_runtime_test.py",
                         *SPLIT):
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertNotIn(
                'read("cmake/generate_json_schema_contracts.py")', text)
        runtime = (ROOT / "tests/quality/json_schema_runtime_test.py").read_text(
            encoding="utf-8")
        for module in ("json_contract_model.py", "json_contract_guard.py"):
            self.assertIn(module, runtime)

    def test_generator_split_preserves_all_schema_and_guard_behavior(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Generator split preserves all schema and guard behavior
        compatibility = run_gate("check_json_schema_compatibility.py", "--report")
        for token in ("schemas=28", "config=24", "valid_examples=62",
                      "invalid_examples=114", "migration_candidates=0"):
            self.assertIn(token, compatibility)
        coverage = run_gate("check_json_schema_field_coverage.py", "--report")
        for token in ("paths=1141", "rows=2365", "probes=76"):
            self.assertIn(token, coverage)
        generated = run_gate("check_json_contract_generated.py", "--report")
        for token in ("nodes=1073", "fields=803", "required=299",
                      "production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9"):
            self.assertIn(token, generated)
        enforcement = run_gate("check_json_schema_enforcement.py", "--report")
        for token in ("profiles=26", "config_schemas=24",
                      "validators_checked=50", "normalizers_checked=1",
                      "profile_version=1"):
            self.assertIn(token, enforcement)
        manifest = (ROOT / "tools/json-contracts/generated/"
                    "json_schema_production_descriptors.tsv").read_text(
                        encoding="utf-8").splitlines()
        self.assertEqual(
            manifest[0], "# production_descriptors 3")
        rows = [line for line in manifest[2:]
                if line.strip() and not line.startswith("#")]
        self.assertEqual(len(rows), 26)
        self.assertTrue(all(len(row.split("\t")) == 12 for row in rows))

    def test_shared_support_holds_constants_and_helpers_without_tests(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Shared support holds constants and helpers without tests
        relative = SPLIT[0]
        text = (ROOT / relative).read_text(encoding="utf-8")
        tree = ast.parse(text)
        classes = [node for node in tree.body if isinstance(node, ast.ClassDef)]
        self.assertEqual(classes, [])
        functions = {node.name for node in tree.body
                     if isinstance(node, ast.FunctionDef)}
        for name in ("read", "run_script", "run_gate",
                     "assert_gate_fragment", "manifest_rows", "profile_map",
                     "pair_paths", "assert_selftest"):
            self.assertIn(name, functions)
        names = {target.id for node in tree.body
                 if isinstance(node, ast.Assign)
                 for target in node.targets if isinstance(target, ast.Name)}
        for name in ("PAIRS", "ENGINE_TOKENS", "HEADER_FORBIDDEN",
                     "BASELINE_PROFILE_SHA", "ROOT", "CMAKE",
                     "CAPABILITY", "MANIFEST", "EXCLUSIONS"):
            self.assertIn(name, names)
        self.assertEqual(text.count("@scenario "), 0)
        self.assertLessEqual(len(text.splitlines()), 500)

    def test_all_20_scenario_annotations_and_assertions_are_preserved(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#All 20 scenario annotations and assertions are preserved
        counts = []
        annotations: list[str] = []
        prefix = "@scenario " + "quality/json-schema-compiled-data#"
        for relative in SPLIT:
            text = (ROOT / relative).read_text(encoding="utf-8")
            found = [line.split(prefix, 1)[1].strip()
                     for line in text.splitlines() if prefix in line]
            counts.append(len(found))
            annotations.extend(found)
        self.assertEqual(counts, [0, 12, 8])
        self.assertEqual(len(annotations), 20)
        self.assertEqual(len(set(annotations)), 20)
        spec = (ROOT / "openspec/specs/quality/json-schema-compiled-data/"
                "spec.md").read_text(encoding="utf-8")
        headings = re.findall(r"^#### Scenario:\s*(.+?)\s*$", spec, re.M)
        self.assertEqual(len(headings), 20)
        self.assertEqual(set(annotations), set(headings))
        for relative in SPLIT[1:]:
            self.assertLessEqual(
                len((ROOT / relative).read_text(encoding="utf-8").splitlines()),
                500)
            self.assertIn("self.assert", (ROOT / relative).read_text(
                encoding="utf-8"))

    def test_split_ctest_registration_keeps_both_python_branches_complete(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Split CTest registration keeps both Python branches complete
        cmake = (ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertGreaterEqual(
            cmake.count("nexigen_json_schema_compiled_data_test"), 4)
        self.assertGreaterEqual(
            cmake.count("nexigen_json_schema_compiled_data_ownership_test"), 4)
        self.assertIn(
            "tests/quality/json_schema_compiled_data_test.py", cmake)
        self.assertIn(
            "tests/quality/json_schema_compiled_data_ownership_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        traceability = (ROOT / "quality/traceability.tsv").read_text(
            encoding="utf-8")
        row = next(line for line in traceability.splitlines()
                   if line.startswith("quality/json-schema-compiled-data\t"))
        self.assertIn("nexigen_json_schema_compiled_data_test", row)
        self.assertIn("nexigen_json_schema_compiled_data_ownership_test", row)

    def test_split_suites_pass_with_one_additional_test_entry_per_cell(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Split suites pass with one additional test entry per cell
        surface = (ROOT / "tests/quality/json_schema_compiled_data_test.py").read_text(
            encoding="utf-8")
        ownership = (ROOT / "tests/quality/"
                     "json_schema_compiled_data_ownership_test.py").read_text(
                         encoding="utf-8")
        self.assertEqual(len(re.findall(r"^    def test_", surface, re.M)), 12)
        self.assertEqual(len(re.findall(r"^    def test_", ownership, re.M)), 8)
        result = run_script("cmake/check_traceability.py", "--root", str(ROOT))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        result = run_script("cmake/gen_scenario_map.py", "--check",
                            "--root", str(ROOT))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        matrix = [line for line in (ROOT / "quality/test-matrix.tsv").read_text(
            encoding="utf-8").splitlines()
            if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)

    def test_tooling_ceilings_and_import_dag_are_tested(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Tooling ceilings and import DAG are tested
        limits = {
            "cmake/json_contract_model.py": 600,
            "cmake/json_contract_compiler.py": 600,
            "cmake/json_contract_render.py": 600,
            "cmake/json_contract_guard.py": 600,
            "cmake/generate_json_schema_contracts.py": 200,
            "cmake/archive_fact_corrections.py": 400,
            "cmake/record_archive_fact_corrections.py": 250,
            "tests/quality/json_schema_compiled_data_support.py": 500,
            "tests/quality/json_schema_compiled_data_test.py": 500,
            "tests/quality/json_schema_compiled_data_ownership_test.py": 500,
            "tests/quality/tooling_closeout_efficiency_test.py": 500,
            "tests/quality/archive_fact_corrections_test.py": 500,
        }

        def assert_limits(base: Path) -> None:
            for relative, limit in limits.items():
                lines = len((base / relative).read_text(encoding="utf-8").splitlines())
                assert lines <= limit, (
                    f"{relative}: {lines} lines exceed ceiling {limit}")

        assert_limits(ROOT)
        with tempfile.TemporaryDirectory() as temporary:
            copy = Path(temporary) / "oversized.py"
            copy.write_text("\n" * 610, encoding="utf-8")
            with self.assertRaises(AssertionError):
                assert len(copy.read_text(encoding="utf-8").splitlines()) <= 600
        graph: dict[str, set[str]] = {}
        local = {path.stem for path in CMAKE.glob("json_contract_*.py")} | {
            "generate_json_schema_contracts"}
        for name in sorted(local):
            source = (CMAKE / f"{name}.py").read_text(encoding="utf-8")
            index = {name: 0}
            for node in ast.walk(ast.parse(source)):
                if isinstance(node, ast.Import):
                    index.update((alias.name, 0) for alias in node.names
                                 if alias.name in local)
                elif isinstance(node, ast.ImportFrom) and node.module in local:
                    index[node.module] = 0
            graph[name] = set(index) - {name}
        visiting: set[str] = set()
        visited: set[str] = set()

        def visit(node: str) -> None:
            self.assertNotIn(node, visiting, f"import cycle at {node}")
            if node in visited:
                return
            visiting.add(node)
            for child in graph.get(node, set()):
                visit(child)
            visiting.remove(node)
            visited.add(node)

        for name in local:
            visit(name)
        self.assertEqual(graph["json_contract_model"], set())
        self.assertEqual(graph["generate_json_schema_contracts"],
                         {"json_contract_compiler", "json_contract_render",
                          "json_contract_guard"})
        for relative in ("cmake/check_json_contract_generated.py",
                         "cmake/check_json_schema_enforcement.py"):
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertNotIn("import generate_json_schema_contracts as", text)
            self.assertIn("json_contract_model", text)
            self.assertIn("json_contract_compiler", text)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            make_repo(root)
            bad = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-28", "active-closeout", "stale",
                dict(make_repo(root), requirements=99))
            write(root / ledger.CORRECTIONS_PATH, LEDGER_HEADER + bad + "\n")
            self.assertTrue(docs_gate.check_archived_changes(
                root, docs_gate.collect_facts(root)[0]))


    def test_adr_documentation_and_rules_record_the_new_workflow(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#ADR documentation and rules record the new workflow
        adr = (ROOT / "docs/adr/0127-tooling-closeout-efficiency.md").read_text(
            encoding="utf-8")
        for token in ("Accepted", "2026-12-28", "0127", "190", "428", "518",
                      "439", "111", "197", "323", "372", "600", "200", "500",
                      ledger.CORRECTIONS_PATH, "# archive_fact_corrections 1",
                      "16", "latest", "amendment.md",
                      "record_archive_fact_corrections.py", "--successor",
                      "--date", "Rejected alternatives", "Verification"):
            self.assertIn(token, adr, token)
        self.assertIn("0127", (ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        self.assertIn("0127", (ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        docs = {
            "docs/agents/quality-gates.md": (
                "archive-fact-corrections.tsv", "record_archive_fact_corrections.py",
                "json_contract_model.py", "600", "200"),
            "docs/agents/architecture-rules.md": ("0127", "ledger"),
            "AGENTS.md": ("0127", "archive-fact-corrections.tsv",
                          "record_archive_fact_corrections.py"),
            "openspec/config.yaml": ("0127", "archive-fact-corrections.tsv"),
            "docs/agents/json-schema-production-validation.md": (
                "0127", "json_contract_model.py"),
            "docs/agents/json-schema-enforcement.md": ("0127", "json_contract"),
            "docs/agents/json-schema-conformance.md": ("0127", "json_contract"),
            "docs/agents/json-schemas.md": ("0127", "json_contract"),
            "GLOSSARY.md": ("0127", "ledger"),
            "GLOSSARY_RUS.md": ("0127", "ledger"),
        }
        for relative, tokens in docs.items():
            text = (ROOT / relative).read_text(encoding="utf-8")
            for token in tokens:
                self.assertIn(token, text, f"{relative}: {token}")
        for script in ("cmake/check_docs_links.py",
                       "tests/quality/spec_consistency_test.py"):
            result = subprocess.run(
                [sys.executable, str(ROOT / script), "--root", str(ROOT)],
                cwd=ROOT, capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
