#!/usr/bin/env python3
"""Scenario tests for cmake/check_architecture_docs.py (spec quality/module-layering)."""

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

MODULE_TABLE = """| Слой | Модули | Назначение |
|---|---|---|
| R0 | `core` | vocabulary |
| R1 | `runtime` | threads |
| R2 | `chrono`, `com` | time and transport |
| R3 | `exec`, `hw::can` | execution and hardware |
| R4 | `hub` | observatory |
"""

DIAGRAM = """```mermaid
flowchart TB
    subgraph rank4["ранг 4 · observatory"]
        HUB["hub<br/>discovery"]
    end

    subgraph rank3["ранг 3 · execution"]
        EXEC["exec<br/>lifecycle"]
        HW["hw<br/>CAN"]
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

ARCHITECTURE = "# Architecture\n\n## Modules\n\n" + MODULE_TABLE + "\n## Diagram\n\n" + DIAGRAM
BRIEF = "# Brief\n\n## Modules\n\n" + MODULE_TABLE
OVERVIEW = "# Overview\n\n## Layers\n\n" + MODULE_TABLE

DOCS = (("docs/architecture.md", ARCHITECTURE),
        ("docs/project-brief.md", BRIEF),
        ("docs/project-overview-rus.md", OVERVIEW))


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.write("cmake/layering.tsv", TABLE)
        for rel, text in DOCS:
            self.write(rel, text)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_gate(self) -> tuple[int, str]:
        docs = [self.root / rel for rel, _ in DOCS]
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.run(self.root, self.root / "cmake" / "layering.tsv", docs)
        return code, output.getvalue()

    def assert_fails(self, needle: str) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(needle, output)

    def assert_passes(self) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_passing_tree_passes(self) -> None:
        self.assert_passes()

    def test_wrong_rank_names_document_line_and_ranks(self) -> None:
        self.write("docs/project-brief.md",
                   BRIEF.replace("| R3 | `exec`, `hw::can` |",
                                 "| R1 | `exec`, `hw::can` |"))
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/project-brief.md:", output)
        self.assertIn("exec is documented as R1, but cmake/layering.tsv says R3",
                      output)
        self.assertIn(":10:", output)

    def test_missing_module_fails(self) -> None:
        self.write("docs/project-overview-rus.md", BRIEF.replace(
            "| R1 | `runtime` | threads |\n", ""))
        self.assert_fails("docs/project-overview-rus.md: missing module `runtime`")

    def test_duplicate_row_fails_naming_both_lines(self) -> None:
        self.write("docs/project-brief.md",
                   BRIEF + "| R1 | `runtime` | again |\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/project-brief.md:12: module `runtime` is already "
                      "listed at line 8", output)

    def test_old_level_cell_fails(self) -> None:
        self.write("docs/project-brief.md",
                   BRIEF.replace("| R0 | `core` |", "| L0 | `core` |"))
        self.assert_fails("rank table is the only numbering")

    def test_ungrouped_module_row_parses(self) -> None:
        self.write("docs/project-brief.md", BRIEF.replace(
            "| R4 | `hub` | observatory |",
            "| R4 | `hub` | observatory |\n| R4 | `hub` | duplicate |"))
        self.assert_fails("module `hub` is already listed")

    def test_misplaced_diagram_node_fails(self) -> None:
        diagram = DIAGRAM.replace('        EXEC["exec<br/>lifecycle"]\n', "")
        diagram = diagram.replace('        HUB["hub<br/>discovery"]\n',
                                  '        HUB["hub<br/>discovery"]\n'
                                  '        EXEC["exec<br/>lifecycle"]\n')
        self.write("docs/architecture.md",
                   "# Architecture\n\n## Modules\n\n" + MODULE_TABLE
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
                   "# Architecture\n\n## Modules\n\n" + MODULE_TABLE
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
                   "# Architecture\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + diagram)
        self.assert_fails("unparsable")

    def test_diagram_missing_module_fails(self) -> None:
        self.write("docs/architecture.md",
                   "# Architecture\n\n## Modules\n\n" + MODULE_TABLE
                   + "\n## Diagram\n\n" + DIAGRAM.replace(
                       '        RUNT["runtime<br/>threads"]\n', ""))
        self.assert_fails("diagram is missing module `runtime`")

    def test_extra_documented_module_fails(self) -> None:
        self.write("docs/project-brief.md",
                   BRIEF + "| R4 | `mystery` | not in the table |\n")
        self.assert_fails("module `mystery` is not in cmake/layering.tsv")


if __name__ == "__main__":
    unittest.main()
