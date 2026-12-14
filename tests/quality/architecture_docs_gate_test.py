#!/usr/bin/env python3
"""Scenario tests for cmake/check_architecture_docs.py.

Covers spec quality/module-layering (rank/placement checks) and
spec quality/architecture-facts (counts, facts regions, metadata, edges).
"""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_architecture_docs", REPO_ROOT / "cmake" / "check_architecture_docs.py")
docs_gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(docs_gate)

TABLE = ("# module\trank\tnote\n"
         "core\t0\tvocabulary\n"
         "runtime\t1\tthreads\n"
         "chrono\t2\ttime\n"
         "com\t2\ttransport\n"
         "exec\t3\texecution\n"
         "hw\t3\thardware\n"
         "hub\t4\tobservatory\n")

TARGETS = {
    "core": "nexigen_core",
    "runtime": "nexigen_runtime",
    "chrono": "nexigen_chrono",
    "com": "nexigen_com",
    "exec": "nexigen_exec",
    "hw": "nexigen_hw_can",
    "hub": "nexigen_hub",
}

HEADER_COUNTS = {
    "core": 1,
    "runtime": 1,
    "chrono": 2,
    "com": 1,
    "exec": 2,
    "hw": 1,
    "hub": 1,
}

MODULE_TABLE = """| Слой | Модуль | CMake-цель | Тип | Заголовки | Назначение |
|---|---|---|---|---:|---|
| R0 | `core` | `nexigen_core` | STATIC | 1 | vocabulary |
| R1 | `runtime` | `nexigen_runtime` | STATIC | 1 | threads |
| R2 | `chrono` | `nexigen_chrono` | STATIC | 2 | time |
| R2 | `com` | `nexigen_com` | STATIC | 1 | transport |
| R3 | `exec` | `nexigen_exec` | STATIC | 2 | execution |
| R3 | `hw` | `nexigen_hw_can` | STATIC | 1 | hardware |
| R4 | `hub` | `nexigen_hub` | STATIC | 1 | observatory |
"""

# The layer-grouped overview table declares no metadata columns; only ranks are checked.
LAYER_TABLE = """| Слой | Модули | Назначение |
|---|---|---|
| R0 | `core` | vocabulary |
| R1 | `runtime` | threads |
| R2 | `chrono`, `com` | time and transport |
| R3 | `exec`, `hw` | execution and hardware |
| R4 | `hub` | observatory |
"""

DIAGRAM = """```mermaid
flowchart TB
    subgraph rank4["ранг 4 · observatory"]
        HUB["hub<br/>discovery"]
    end

    subgraph rank3["ранг 3 · execution"]
        EXEC["exec<br/>lifecycle"]
        HW["hw<br/>hardware"]
    end

    subgraph rank2["ранг 2 · time"]
        CHR["chrono<br/>timestamp"]
        COM_NODE["com<br/>iceoryx2"]
    end

    subgraph rank1["ранг 1 · runtime"]
        RUNT["runtime<br/>threads"]
    end

    CORE["core · ранг 0<br/>vocabulary"]
    TOOLS["tools/* · nexigen-exec<br/>CLI"]
```
"""


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.write("cmake/layering.tsv", TABLE)
        self.write("cmake/link-targets.tsv",
                   "# target\tmodule\trole\n"
                   "nexigen_options\t-\tignore\n"
                   + "".join(f"{TARGETS[m]}\t{m}\tprimary\n" for m in TARGETS))
        self.write("CMakeLists.txt",
                   "add_library(nexigen_options INTERFACE)\n")
        for module, target in TARGETS.items():
            self.write(f"src/{module}/CMakeLists.txt",
                       f"add_library({target} STATIC sources.cpp)\n")
        # Required source files for the fact extractor.
        self.write("src/core/vocab.cpp", "// core\n")
        self.write("src/runtime/thread.cpp", "// runtime\n")
        self.write("src/exec/main.cpp", "// exec\n")
        # Headers: 9 total = 7 public + 2 detail, module counts in HEADER_COUNTS.
        headers = [
            "include/nexigen/core/result.hpp",
            "include/nexigen/runtime/thread.hpp",
            "include/nexigen/chrono/timestamp.hpp",
            "include/nexigen/chrono/detail/helper.hpp",
            "include/nexigen/com/node.hpp",
            "include/nexigen/exec/suite.hpp",
            "include/nexigen/exec/detail/impl.hpp",
            "include/nexigen/hw/can/message.hpp",
            "include/nexigen/hub/http.hpp",
        ]
        for path in headers:
            self.write(path, "#pragma once\n")
        self.write("tools/nexigen-alpha/main.cpp", "int main() { return 0; }\n")
        self.write("tools/nexigen-beta/main.cpp", "int main() { return 0; }\n")
        self.write("tools/viewer-common/note.txt", "not a CLI tool\n")
        self.write("openspec/specs/quality/core/spec.md",
                   "# Core\n\n### Requirement: A\n\n#### Scenario: One\n\n"
                   "### Requirement: B\n\n#### Scenario: Two\n\n"
                   "#### Scenario: Three\n")
        self.write("openspec/specs/quality/transport/spec.md",
                   "# Transport\n\n### Requirement: C\n\n#### Scenario: Four\n")
        self.write("openspec/changes/archive/change-a/.openspec.yaml", "schema: spec-driven\n")
        self.write("openspec/changes/archive/change-b/.openspec.yaml", "schema: spec-driven\n")
        self.write("docs/adr/0001-test.md", "# ADR 0001\n")
        self.facts, errors = docs_gate.collect_facts(self.root)
        self.assertEqual(errors, [])
        self.assert_facts()
        self.write_docs()

    def assert_facts(self) -> None:
        self.assertEqual(self.facts, {
            "modules": 7,
            "headers_total": 9,
            "headers_public": 7,
            "headers_detail": 2,
            "source_cpp": 3,
            "cli_tools": 2,
            "capabilities": 2,
            "requirements": 3,
            "scenarios": 4,
            "adrs": 1,
            "archived_changes": 2,
        })

    def write_docs(self,
                   architecture_body: str | None = None,
                   brief_body: str | None = None,
                   overview_body: str | None = None,
                   readme_body: str | None = None) -> None:
        block = docs_gate.render_facts_block(self.facts)
        arch = ("# Architecture\n\n" + block + "\n\n## Modules\n\n"
                + (architecture_body if architecture_body is not None else MODULE_TABLE)
                + "\n## Diagram\n\n")
        if architecture_body is None:
            arch += DIAGRAM
        self.write("docs/architecture.md", arch)
        self.write("docs/project-brief.md",
                   "# Brief\n\n" + block + "\n\n## Modules\n\n"
                   + (brief_body if brief_body is not None else MODULE_TABLE))
        self.write("docs/project-overview-rus.md",
                   "# Overview\n\n" + block + "\n\n## Layers\n\n" + LAYER_TABLE)
        self.write("docs/project-overview.md",
                   "# Overview MD\n\n" + block + "\n\n## Modules\n\n"
                   + (overview_body if overview_body is not None else MODULE_TABLE))
        self.write("README.md",
                   "# README\n\n" + block + "\n\n" +
                   (readme_body if readme_body is not None else "Facts above.\n"))

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def docs(self) -> list[Path]:
        return [self.root / rel for rel in docs_gate.DEFAULT_DOCS]

    def run_gate(self, write: bool = False) -> tuple[int, str]:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.run(
                self.root, self.root / "cmake" / "layering.tsv",
                self.docs(), write=write)
        return code, output.getvalue()

    def assert_fails(self, needle: str) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(needle, output)

    def assert_passes(self) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    # --- facts extraction -------------------------------------------------

    def test_facts_ignore_non_authority_trees(self) -> None:
        before = docs_gate.collect_facts(self.root)
        self.write("build-verify/generated.hpp", "// build tree\n")
        self.write("graphify-out/graph.hpp", "// graph\n")
        self.write("openspec/specs/quality/core/notes.md",
                   "### Requirement: not a spec file\n")
        self.write("openspec/changes/active/proposal.md", "### Requirement: draft\n")
        self.write("docs/adr/notes.txt", "not an ADR markdown file\n")
        self.write("tools/not-nexigen/main.cpp", "// not a CLI tool\n")
        after = docs_gate.collect_facts(self.root)
        self.assertEqual(before, after)

    def test_facts_repeat_stably(self) -> None:
        first = docs_gate.collect_facts(self.root)
        second = docs_gate.collect_facts(self.root)
        self.assertEqual(first, second)
        self.assertEqual(list(first[0].keys()), list(docs_gate.FACT_ORDER))

    def test_missing_source_tree_fails(self) -> None:
        import shutil
        shutil.rmtree(self.root / "src")
        facts, errors = docs_gate.collect_facts(self.root)
        self.assertTrue(any("source tree not found" in error for error in errors))

    # --- generated facts region ------------------------------------------

    def test_passing_tree_passes(self) -> None:
        self.assert_passes()

    def test_stale_fact_names_document_line_and_values(self) -> None:
        path = self.root / "README.md"
        text = path.read_text()
        stale = text.replace("| `capabilities` | 2 |", "| `capabilities` | 68 |")
        path.write_text(stale)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("README.md:", output)
        self.assertIn("fact `capabilities` is 68, but repository counts 2", output)
        line = stale.splitlines().index("| `capabilities` | 68 |") + 1
        self.assertIn(f"README.md:{line}:", output)

    def test_missing_facts_marker_fails(self) -> None:
        self.write("README.md", "# README\n\nno facts region\n")
        self.assert_fails("README.md: missing")

    def test_duplicate_facts_region_fails(self) -> None:
        block = docs_gate.render_facts_block(self.facts)
        self.write("README.md", "# README\n\n" + block + "\n" + block)
        self.assert_fails("README.md:")

    def test_nested_facts_marker_fails(self) -> None:
        block = docs_gate.render_facts_block(self.facts)
        nested = block.replace(
            docs_gate.FACTS_END,
            docs_gate.FACTS_BEGIN + "\n" + docs_gate.FACTS_END)
        self.write("README.md", "# README\n\n" + nested + "\n")
        self.assert_fails("duplicate")

    def test_unbalanced_facts_markers_fail(self) -> None:
        self.write("README.md",
                   "# README\n\n" + docs_gate.FACTS_END + "\n")
        self.assert_fails("missing")
        self.write("README.md",
                   "# README\n\n" + docs_gate.FACTS_END + "\n" +
                   docs_gate.FACTS_BEGIN + "\n")
        self.assert_fails("unbalanced markers")

    def test_write_rewrites_only_region_and_is_idempotent(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        before = path.read_text()
        stale = before.replace("| `modules` | 7 |", "| `modules` | 99 |")
        path.write_text(stale)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 0, output)
        after = path.read_text()
        self.assertIn(docs_gate.render_facts_block(self.facts), after)
        self.assertNotIn("| `modules` | 99 |", after)
        self.assertTrue(after.startswith(stale.split(docs_gate.FACTS_BEGIN)[0]))
        self.assertTrue(after.endswith(stale.split(docs_gate.FACTS_END)[1]))
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 0, output)
        self.assertEqual(path.read_text(), after)
        self.assertIn("updated 0 document(s)", output)

    def test_check_mode_does_not_write(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        stale = path.read_text().replace("| `modules` | 7 |", "| `modules` | 99 |")
        path.write_text(stale)
        code, _ = self.run_gate()
        self.assertEqual(code, 1)
        self.assertEqual(path.read_text(), stale)

    def test_write_refuses_document_without_region(self) -> None:
        path = self.root / "README.md"
        path.write_text("# README\n\nno region\n")
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 1, output)
        self.assertIn("README.md: missing", output)
        self.assertEqual(path.read_text(), "# README\n\nno region\n")

    # --- module table metadata -------------------------------------------

    def test_wrong_rank_names_document_line_and_ranks(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        old = "| R3 | `exec` | `nexigen_exec` | STATIC | 2 | execution |"
        new = old.replace("| R3 |", "| R1 |", 1)
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new))
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/project-brief.md:", output)
        self.assertIn("exec is documented as R1, but cmake/layering.tsv says R3",
                      output)
        line = path.read_text().splitlines().index(new) + 1
        self.assertIn(f"docs/project-brief.md:{line}:", output)

    def test_missing_module_fails(self) -> None:
        text = (self.root / "docs" / "project-overview-rus.md").read_text()
        self.write("docs/project-overview-rus.md",
                   text.replace("| R1 | `runtime` | threads |\n", ""))
        self.assert_fails("docs/project-overview-rus.md: missing module `runtime`")

    def test_duplicate_row_fails_naming_both_lines(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        text = path.read_text() + (
            "| R1 | `runtime` | `nexigen_runtime` | STATIC | 1 | again |\n")
        path.write_text(text)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        first = text.splitlines().index(
            "| R1 | `runtime` | `nexigen_runtime` | STATIC | 1 | threads |") + 1
        second = len(text.splitlines())
        self.assertIn(
            f"docs/project-brief.md:{second}: module `runtime` is already "
            f"listed at line {first}", output)

    def test_old_level_cell_fails(self) -> None:
        text = (self.root / "docs" / "project-brief.md").read_text()
        self.write("docs/project-brief.md",
                   text.replace("| R0 | `core` |", "| L0 | `core` |"))
        self.assert_fails("rank table is the only numbering")

    def test_extra_documented_module_fails(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        path.write_text(path.read_text() +
                        "| R4 | `mystery` | `nexigen_mystery` | STATIC | 1 | nope |\n")
        self.assert_fails("module `mystery` is not in cmake/layering.tsv")

    def test_wrong_target_fails(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        text = path.read_text().replace(
            "| R0 | `core` | `nexigen_core` |", "| R0 | `core` | `nexigen_bad` |")
        path.write_text(text)
        self.assert_fails(
            "core target is documented as `nexigen_bad`, but cmake/link-targets.tsv "
            "primary target is `nexigen_core`")

    def test_wrong_type_fails(self) -> None:
        path = self.root / "docs" / "architecture.md"
        text = path.read_text().replace(
            "| R0 | `core` | `nexigen_core` | STATIC |",
            "| R0 | `core` | `nexigen_core` | INTERFACE |")
        path.write_text(text)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            "core library type is documented as INTERFACE, but `nexigen_core` "
            "is declared STATIC by add_library", output)

    def test_wrong_header_count_fails(self) -> None:
        path = self.root / "docs" / "architecture.md"
        text = path.read_text().replace(
            "| R0 | `core` | `nexigen_core` | STATIC | 1 |",
            "| R0 | `core` | `nexigen_core` | STATIC | 99 |")
        path.write_text(text)
        self.assert_fails(
            "core header count is documented as 99, but include/nexigen/core/ has 1")

    def test_unresolvable_target_fails(self) -> None:
        path = self.root / "cmake" / "link-targets.tsv"
        path.write_text(path.read_text().replace(
            "nexigen_runtime\truntime\tprimary\n", ""))
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("runtime target `nexigen_runtime` is not the primary target",
                      output)

    def test_ambiguous_primary_target_fails(self) -> None:
        path = self.root / "cmake" / "link-targets.tsv"
        path.write_text(path.read_text() +
                        "nexigen_runtime2\truntime\tprimary\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("module `runtime` has 2 primary targets", output)

    def test_missing_library_declaration_fails(self) -> None:
        path = self.root / "src" / "core" / "CMakeLists.txt"
        path.write_text("add_library(nexigen_other STATIC sources.cpp)\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("target `nexigen_core` has no `add_library", output)

    def test_ambiguous_library_type_fails(self) -> None:
        self.write("src/core/CMakeLists.txt",
                   "add_library(nexigen_core STATIC sources.cpp)\n"
                   "add_library(nexigen_core INTERFACE)\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("target `nexigen_core` has multiple add_library declarations",
                      output)

    def test_rank_only_table_passes_metadata_checks(self) -> None:
        self.assertIn("| R0 | `core` |", (self.root / "docs" /
                                          "project-overview-rus.md").read_text())
        self.assert_passes()

    # --- diagram rank and edge checks ------------------------------------

    def test_misplaced_diagram_node_fails(self) -> None:
        diagram = DIAGRAM.replace('        EXEC["exec<br/>lifecycle"]\n', "")
        diagram = diagram.replace('        HUB["hub<br/>discovery"]\n',
                                  '        HUB["hub<br/>discovery"]\n'
                                  '        EXEC["exec<br/>lifecycle"]\n')
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("`exec` sits in subgraph `rank4` (ранг 4)", output)
        self.assertIn("cmake/layering.tsv says R3", output)

    def test_rank_label_on_non_core_node_fails(self) -> None:
        diagram = DIAGRAM.replace(
            '        HUB["hub<br/>discovery"]\n',
            '        HUB["hub · ранг 4<br/>discovery"]\n')
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("only the standalone `core` node may carry its rank", output)
        self.assertIn("`hub` must sit in a `ранг <n>` subgraph", output)

    def test_unparsable_diagram_fails(self) -> None:
        diagram = """```mermaid
flowchart TB
    subgraph rank4["observatory"]
        HUB["hub<br/>discovery"]
    end
```
"""
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        self.assert_fails("unparsable")

    def test_diagram_missing_module_fails(self) -> None:
        diagram = DIAGRAM.replace('        RUNT["runtime<br/>threads"]\n', "")
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        self.assert_fails("diagram is missing module `runtime`")

    def test_missing_diagram_edge_fails(self) -> None:
        self.write("include/nexigen/chrono/timestamp.hpp",
                   "#pragma once\n#include <nexigen/core/result.hpp>\n")
        self.assert_fails("docs/architecture.md: missing edge chrono -> core")

    def test_extra_diagram_edge_fails(self) -> None:
        diagram = DIAGRAM.replace(
            "    COM --> CORE\n",
            "    COM --> CORE\n    EXEC --> HUB\n"
        ) if "    COM --> CORE\n" in DIAGRAM else DIAGRAM.replace(
            "    CORE[\"core · ранг 0<br/>vocabulary\"]\n",
            "    CORE[\"core · ранг 0<br/>vocabulary\"]\n    EXEC --> HUB\n")
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/architecture.md:", output)
        self.assertIn("extra edge exec -> hub", output)

    def test_tools_arrows_are_ignored(self) -> None:
        diagram = DIAGRAM.replace(
            "    CORE[\"core · ранг 0<br/>vocabulary\"]\n",
            "    CORE[\"core · ранг 0<br/>vocabulary\"]\n"
            "    TOOLS -.-> HUB\n")
        self.write("docs/architecture.md",
                   "# Architecture\n\n" + docs_gate.render_facts_block(self.facts)
                   + "\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        self.assert_passes()


if __name__ == "__main__":
    unittest.main()
