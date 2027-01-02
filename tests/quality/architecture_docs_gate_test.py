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

def platform_config(modules: list[str],
                    project: str = "Project: nexigen-cpp — Linux-only C++23 core library.") -> str:
    lines = [
        "schema: spec-driven",
        "",
        "context: |",
        f"  {project}",
        "  Namespace & Directory Mapping:",
    ]
    for module in sorted(modules):
        lines.append(
            f"  - nexigen::{module} -> include/nexigen/{module}/, "
            f"src/{module}/, tests/{module}/, examples/{module}/")
    lines += ["", "  Strict mandates follow."]
    return "\n".join(lines) + "\n"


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
                   "# Core\n\n## Purpose\n\n"
                   "Defines the synthetic core capability used by gate fixture tests.\n\n"
                   "### Requirement: A\n\n#### Scenario: One\n\n"
                   "### Requirement: B\n\n#### Scenario: Two\n\n"
                   "#### Scenario: Three\n")
        self.write("openspec/specs/quality/transport/spec.md",
                   "# Transport\n\n## Purpose\n\n"
                   "Defines the synthetic transport capability used by gate fixture tests.\n\n"
                   "### Requirement: C\n\n#### Scenario: Four\n")
        self.write("openspec/config.yaml", platform_config(list(TARGETS)))
        self.write("openspec/changes/archive/change-a/.openspec.yaml", "schema: spec-driven\n")
        self.write("openspec/changes/archive/change-b/.openspec.yaml", "schema: spec-driven\n")
        self.write("docs/adr/0001-test.md", "# ADR 0001\n")
        self.write("docs/adr/README.md",
                   "# ADRs\n\n## Current decisions by area\n\n"
                   "- [Test](0001-test.md)\n\n"
                   "## ADR index\n\n"
                   "| ADR | Title | Status | Area |\n|---|---|---|---|\n"
                   "| [0001](0001-test.md) | Test | Accepted | Test |\n")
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

    def write_change_facts(self, change_dir: str,
                           before: dict[str, int] | None = None,
                           after: dict[str, int] | None = None) -> dict[str, int]:
        facts, errors = docs_gate.collect_facts(self.root)
        self.assertEqual(errors, [])
        before = before if before is not None else facts
        after = after if after is not None else facts
        lines = [docs_gate.EXPECTED_FACTS_HEADER]
        for key in docs_gate.FACT_ORDER:
            lines.append(f"{key}\t{before[key]}\t{after[key]}")
        self.write(f"{change_dir}/expected-facts.tsv",
                   "\n".join(lines) + "\n")
        return facts

    def run_change_facts(self, change_dir: str) -> tuple[int, str]:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.check_change_facts(
                self.root, self.root / docs_gate.DEFAULT_TABLE, change_dir)
        return code, output.getvalue()

    def file_snapshot(self) -> dict[str, bytes]:
        return {
            path.relative_to(self.root).as_posix(): path.read_bytes()
            for path in sorted(self.root.rglob("*"))
            if path.is_file()
        }

    # --- change closure facts --------------------------------------------

    def test_gate_active_change_requires_expected_facts(self) -> None:
        change = "openspec/changes/active-one"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: file not found "
            "(active change requires expected-facts.tsv)", output)
        self.write_change_facts(change)
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertNotIn("expected-facts.tsv", output)

    # @scenario quality/architecture-facts#Malformed active expected-facts fails with path and error
    def test_gate_active_change_malformed_expected_facts_fails(self) -> None:
        change = "openspec/changes/active-bad"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        self.write(f"{change}/expected-facts.tsv", "bad header\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(f"{change}/expected-facts.tsv:1: expected header", output)

        self.write_change_facts(change)
        path = self.root / change / "expected-facts.tsv"
        path.write_text(
            "\n".join(line for line in path.read_text(encoding="utf-8").splitlines()
                      if not line.startswith("modules\t")) + "\n",
            encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(f"{change}/expected-facts.tsv: missing fact 'modules'",
                      output)

    # @scenario quality/architecture-facts#Legacy archive without expected-facts remains accepted
    def test_gate_accepts_archived_changes_without_expected_facts(self) -> None:
        self.assertFalse(
            (self.root / "openspec/changes/archive/change-a" /
             "expected-facts.tsv").exists())
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertNotIn("expected-facts.tsv", output)

    # @scenario quality/architecture-facts#Stale archived change without amendment fails the static gate
    def test_gate_rejects_stale_archived_change_without_amendment(self) -> None:
        change = "openspec/changes/archive/change-a"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: requirements: expected after "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn(f"{change}/amendment.md: file not found", output)

    # @scenario quality/architecture-facts#Valid amendment passes the static gate
    def test_gate_accepts_archived_change_with_valid_amendment(self) -> None:
        change = "openspec/changes/archive/change-a"
        self.write(f"{change}/proposal.md",
                   "Correction record: see amendment.md for details.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        self.write(f"{change}/amendment.md",
                   "# Amendment\n\n"
                   "Date: 2026-12-19\n"
                   "Status: accepted\n\n"
                   f"- requirements: **{facts['requirements']}**\n")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("architecture-docs: ok", output)

    # @scenario quality/architecture-facts#Malformed archived expected-facts fails closed
    def test_gate_rejects_malformed_archived_expected_facts(self) -> None:
        change = "openspec/changes/archive/change-a"
        self.write(f"{change}/expected-facts.tsv", "bad header\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv:1: expected header", output)

    # @scenario quality/architecture-facts#Write mode refuses while archived facts drift
    def test_write_refuses_when_archived_change_is_stale(self) -> None:
        change = "openspec/changes/archive/change-a"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        path = self.root / "docs" / "project-brief.md"
        stale = path.read_text(encoding="utf-8").replace(
            "| `modules` | 7 |", "| `modules` | 99 |")
        path.write_text(stale, encoding="utf-8")
        before = self.file_snapshot()

        code, output = self.run_gate(write=True)
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: requirements: expected after "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn("architecture-facts:", output)
        self.assertIn("mismatch(es)", output)
        self.assertEqual(self.file_snapshot(), before)

    def test_write_fails_on_active_change_errors_before_rewriting(self) -> None:
        change = "openspec/changes/active-bad"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        path = self.root / "docs" / "project-brief.md"
        stale = path.read_text(encoding="utf-8").replace(
            "| `modules` | 7 |", "| `modules` | 99 |")
        path.write_text(stale, encoding="utf-8")

        code, output = self.run_gate(write=True)
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: file not found "
            "(active change requires expected-facts.tsv)", output)
        self.assertIn("architecture-facts: 1 mismatch(es)", output)
        self.assertEqual(path.read_text(encoding="utf-8"), stale)

        self.write(f"{change}/expected-facts.tsv", "bad header\n")
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 1, output)
        self.assertIn(f"{change}/expected-facts.tsv:1: expected header", output)
        self.assertIn("architecture-facts: 1 mismatch(es)", output)
        self.assertEqual(path.read_text(encoding="utf-8"), stale)

    # @scenario quality/architecture-facts#Active before facts must match computed values
    def test_gate_active_change_before_mismatch_fails(self) -> None:
        change = "openspec/changes/active-stale"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        before = dict(facts)
        before["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, before=before, after=facts)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: requirements: expected before "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn("architecture-docs: 1 mismatch(es)", output)

    def test_write_refuses_when_active_before_mismatches(self) -> None:
        change = "openspec/changes/active-stale"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        before = dict(facts)
        before["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, before=before, after=facts)
        path = self.root / "docs" / "project-brief.md"
        stale = path.read_text(encoding="utf-8").replace(
            "| `modules` | 7 |", "| `modules` | 99 |")
        path.write_text(stale, encoding="utf-8")
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"{change}/expected-facts.tsv: requirements: expected before "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn("architecture-facts: 1 mismatch(es)", output)
        self.assertEqual(path.read_text(encoding="utf-8"), stale)

    # @scenario quality/architecture-facts#Active change baseline matches
    def test_change_facts_active_match_reports_after(self) -> None:
        change = "openspec/changes/active-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        after = dict(facts)
        after["requirements"] = facts["requirements"] + 2
        after["scenarios"] = facts["scenarios"] + 7
        after["archived_changes"] = facts["archived_changes"] + 1
        self.write_change_facts(change, before=facts, after=after)
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 0, output)
        self.assertIn("change-facts: ok (active; before matches; after: ", output)
        self.assertIn(f"requirements={facts['requirements'] + 2}", output)
        self.assertIn(f"scenarios={facts['scenarios'] + 7}", output)
        self.assertIn(
            f"archived_changes={facts['archived_changes'] + 1}", output)

    # @scenario quality/architecture-facts#Active baseline mismatch fails
    def test_change_facts_active_mismatch_fails(self) -> None:
        change = "openspec/changes/active-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        before = dict(facts)
        before["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, before=before, after=facts)
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"change-facts: requirements: expected before "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn("change-facts: 1 mismatch(es)", output)

    # @scenario quality/architecture-facts#Archived change after values match
    def test_change_facts_archived_match(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts = self.write_change_facts(change)
        self.assertGreaterEqual(facts["archived_changes"], 3)
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 0, output)
        self.assertIn("change-facts: ok (archived; after matches)", output)

    # @scenario quality/architecture-facts#Valid amendment accepts archived mismatch
    def test_change_facts_archived_valid_amendment(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md",
                   "Correction record: `amendment.md`.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        self.write(f"{change}/amendment.md",
                   "# Amendment\n\n"
                   "Date: 2026-12-19\n"
                   "Status: accepted\n\n"
                   f"- requirements: **{facts['requirements']}**\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 0, output)
        self.assertIn(
            "change-facts: ok (archived; amended: requirements)", output)

    def test_change_facts_archived_structured_amendment_forms(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "See amendment.md for correction.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        stale_after["archived_changes"] = facts["archived_changes"] - 1
        self.write_change_facts(change, after=stale_after)
        requirements = facts["requirements"]
        archived = facts["archived_changes"]
        forms = [
            f"- requirements: **{requirements}**\n"
            f"- archived changes: **{archived}**\n",
            f"- `requirements`: {requirements}\n"
            f"- `archived changes`: {archived}\n",
            f"requirements = {requirements}\n"
            f"archived changes = {archived}\n",
            f"- requirements: {requirements} (after split)\n"
            f"- archived_changes: {archived}\n",
        ]
        for form in forms:
            self.write(f"{change}/amendment.md",
                       "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                       + form)
            code, output = self.run_change_facts(change)
            self.assertEqual(code, 0, output)
            self.assertIn(
                "change-facts: ok (archived; amended: requirements, "
                "archived_changes)", output)

    # @scenario quality/architecture-facts#Prose-only fact mention is not a structured line
    def test_change_facts_archived_prose_only_amendment_fails(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "See amendment.md for correction.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        actual = facts["requirements"]
        for prose in (
                f"requirements actual {actual}\n",
                f"the requirements count is {actual}\n"):
            self.write(f"{change}/amendment.md",
                       "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                       + prose)
            code, output = self.run_change_facts(change)
            self.assertEqual(code, 1, output)
            self.assertIn(
                f"amendment.md: missing structured fact line for "
                f"`requirements` with actual value {actual}", output)

    # @scenario quality/architecture-facts#Missing or incomplete amendment fails
    def test_change_facts_archived_missing_and_incomplete_amendment(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"change-facts: requirements: expected after "
            f"{facts['requirements'] - 1}, actual {facts['requirements']}",
            output)
        self.assertIn("amendment.md: file not found", output)

        (self.root / change / "proposal.md").write_text(
            "See amendment.md.\n", encoding="utf-8")
        self.write(f"{change}/amendment.md",
                   "# Amendment\n\nStatus: accepted\n\n"
                   "- requirements: 999\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 1, output)
        self.assertIn("amendment.md: missing `Date: YYYY-MM-DD` line", output)
        self.assertIn(
            f"amendment.md: missing structured fact line for `requirements` "
            f"with actual value {facts['requirements']}", output)

    # @scenario quality/architecture-facts#Unreferenced amendment fails
    def test_change_facts_archived_unreferenced_amendment(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "No pointer here.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        self.write(f"{change}/amendment.md",
                   "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                   f"- requirements: **{facts['requirements']}**\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 1, output)
        self.assertIn(
            "amendment.md: not referenced as amendment.md in proposal.md, "
            "design.md or tasks.md", output)

    # @scenario quality/architecture-facts#Substring reference does not count
    def test_change_facts_amendment_reference_requires_exact_token(self) -> None:
        change = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts, _ = docs_gate.collect_facts(self.root)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(change, after=stale_after)
        self.write(f"{change}/amendment.md",
                   "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                   f"- requirements: **{facts['requirements']}**\n")
        for pointer in ("See old-amendment.md.\n",
                        "See amendment.md.bak.\n"):
            self.write(f"{change}/proposal.md", pointer)
            code, output = self.run_change_facts(change)
            self.assertEqual(code, 1, output)
            self.assertIn(
                "amendment.md: not referenced as amendment.md in proposal.md, "
                "design.md or tasks.md", output)
        for pointer in ("See ./amendment.md for the correction.\n",
                        "See [amendment.md](amendment.md) for the correction.\n"):
            self.write(f"{change}/proposal.md", pointer)
            code, output = self.run_change_facts(change)
            self.assertEqual(code, 0, output)
            self.assertIn(
                "change-facts: ok (archived; amended: requirements)", output)

    # @scenario quality/architecture-facts#Missing or malformed expected-facts fails closed
    def test_change_facts_expected_facts_errors_exit_2(self) -> None:
        change = "openspec/changes/active-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 2, output)
        self.assertIn("expected-facts.tsv: file not found:", output)
        self.assertIn(f"{change}/expected-facts.tsv", output)

        self.write(f"{change}/expected-facts.tsv",
                   "bad header\nmodules\t1\t1\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 2, output)
        self.assertIn("expected-facts.tsv:1: expected header", output)

        facts, _ = docs_gate.collect_facts(self.root)
        self.write(f"{change}/expected-facts.tsv",
                   docs_gate.EXPECTED_FACTS_HEADER + "\n"
                   f"modules\t{facts['modules']}\tnot-int\n")
        code, output = self.run_change_facts(change)
        self.assertEqual(code, 2, output)
        self.assertIn("expected-facts.tsv:2:", output)
        self.assertIn("not a non-negative base-10 integer", output)

    def test_change_facts_invalid_path_and_write_combination_exit_2(self) -> None:
        code, output = self.run_change_facts("openspec/changes/archive")
        self.assertEqual(code, 2, output)
        self.assertIn("expected openspec/changes/<slug>", output)
        code, output = self.run_change_facts(
            "openspec/changes/active-change/nested")
        self.assertEqual(code, 2, output)
        self.assertIn("expected openspec/changes/<slug>", output)
        code, output = self.run_change_facts("openspec/changes/missing-change")
        self.assertEqual(code, 2, output)
        self.assertIn("change directory not found", output)

        change = "openspec/changes/active-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        self.write_change_facts(change)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.main([
                "--root", str(self.root),
                "--check-change-facts", change, "--write"])
        self.assertEqual(code, 2, output.getvalue())
        self.assertIn("cannot be combined with --write", output.getvalue())

    def test_change_facts_cli_main_output(self) -> None:
        change = "openspec/changes/active-change"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        facts = self.write_change_facts(change)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.main([
                "--root", str(self.root), "--check-change-facts", change])
        self.assertEqual(code, 0, output.getvalue())
        self.assertIn("change-facts: ok (active; before matches; after: ",
                      output.getvalue())
        self.assertIn(f"modules={facts['modules']}", output.getvalue())

    def test_change_facts_read_only_invariance(self) -> None:
        active = "openspec/changes/active-change"
        self.write(f"{active}/proposal.md", "# Proposal\n")
        archived = "openspec/changes/archive/2026-12-19-archived-change"
        self.write(f"{archived}/proposal.md",
                   "See amendment.md for the correction.\n")
        facts, _ = docs_gate.collect_facts(self.root)
        self.write_change_facts(active, before=facts, after=facts)
        stale_after = dict(facts)
        stale_after["requirements"] = facts["requirements"] - 1
        self.write_change_facts(archived, after=stale_after)
        self.write(f"{archived}/amendment.md",
                   "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                   f"- requirements: **{facts['requirements']}**\n")
        before = self.file_snapshot()
        self.assertEqual(self.run_change_facts(active)[0], 0)
        self.assertEqual(self.run_change_facts(archived)[0], 0)
        self.assertEqual(self.run_change_facts("openspec/changes/nope")[0], 2)
        self.assertEqual(self.run_change_facts(active + "/nested")[0], 2)
        after = self.file_snapshot()
        self.assertEqual(before, after)

    # --- facts extraction -------------------------------------------------

    # @scenario quality/architecture-facts#Counts ignore non-authority trees and files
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

    # @scenario quality/architecture-facts#Repeated extraction is stable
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

    # @scenario quality/architecture-facts#Stale value fails with document and line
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

    # @scenario quality/architecture-facts#Write mode regenerates only the region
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

    # @scenario quality/module-layering#A wrong documented rank fails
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

    # @scenario quality/module-layering#A missing module fails
    def test_missing_module_fails(self) -> None:
        text = (self.root / "docs" / "project-overview-rus.md").read_text()
        self.write("docs/project-overview-rus.md",
                   text.replace("| R1 | `runtime` | threads |\n", ""))
        self.assert_fails("docs/project-overview-rus.md: missing module `runtime`")

    # @scenario quality/module-layering#A duplicated module fails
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

    # @scenario quality/module-layering#A second layer numbering fails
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

    # @scenario quality/architecture-facts#Wrong library type fails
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

    # @scenario quality/architecture-facts#Unresolvable target metadata fails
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

    # @scenario quality/architecture-facts#Documents without metadata columns still get rank checks
    def test_rank_only_table_passes_metadata_checks(self) -> None:
        self.assertIn("| R0 | `core` |", (self.root / "docs" /
                                          "project-overview-rus.md").read_text())
        self.assert_passes()

    # --- diagram rank and edge checks ------------------------------------

    # @scenario quality/module-layering#A misplaced diagram node fails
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

    # @scenario quality/module-layering#An unparsable diagram fails instead of passing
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

    # @scenario quality/architecture-facts#Missing edge fails
    def test_missing_diagram_edge_fails(self) -> None:
        self.write("include/nexigen/chrono/timestamp.hpp",
                   "#pragma once\n#include <nexigen/core/result.hpp>\n")
        self.assert_fails("docs/architecture.md: missing edge chrono -> core")

    # @scenario quality/architecture-facts#Extra edge fails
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

    # @scenario quality/architecture-facts#Tools arrows are ignored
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

    # @scenario quality/architecture-facts#Long requirement fails the specification hygiene gate
    def test_gate_rejects_long_requirement_body(self) -> None:
        self.assert_passes()
        spec = self.root / "openspec" / "specs" / "quality" / "core" / "spec.md"
        original = spec.read_text(encoding="utf-8")
        long_body = "The system SHALL " + ("x" * 501) + ".\n"
        updated = original.replace(
            "### Requirement: A\n\n", "### Requirement: A\n\n" + long_body)
        spec.write_text(updated, encoding="utf-8")
        line = updated.splitlines().index("### Requirement: A") + 1
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("openspec/specs/quality/core/spec.md:", output)
        self.assertIn(f"openspec/specs/quality/core/spec.md:{line}:", output)
        self.assertIn("requirement 'A' body is", output)
        self.assertIn("maximum 500", output)
        spec.write_text(original, encoding="utf-8")
        self.assert_passes()

    # @scenario quality/architecture-facts#Placeholder Purpose fails the specification hygiene gate
    def test_gate_rejects_placeholder_purpose(self) -> None:
        self.assert_passes()
        spec = (self.root / "openspec" / "specs" / "quality" / "transport" /
                "spec.md")
        original = spec.read_text(encoding="utf-8")
        authored = ("Defines the synthetic transport capability used by gate "
                    "fixture tests.")
        placeholder = (
            "TBD - created by archiving change demo. Update Purpose after archive.")
        updated = original.replace(authored, placeholder)
        spec.write_text(updated, encoding="utf-8")
        line = updated.splitlines().index(placeholder) + 1
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(
            f"openspec/specs/quality/transport/spec.md:{line}:", output)
        self.assertIn("placeholder `## Purpose`", output)
        spec.write_text(original, encoding="utf-8")
        self.assert_passes()

    # @scenario quality/architecture-facts#ADR index mismatch fails the architecture-docs gate
    # @scenario wire/schema-layout#Include graph drops the recorder edges
    def test_repository_include_graph_drops_recorder_edges(self) -> None:
        ranks = {}
        for line in (REPO_ROOT / "cmake" / "layering.tsv").read_text(
                encoding="utf-8").splitlines():
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            ranks[cells[0]] = int(cells[1])
        edges, errors = docs_gate.include_edges(REPO_ROOT, ranks)
        self.assertEqual(errors, [])
        self.assertNotIn(("hw", "recorder"), edges)
        self.assertNotIn(("synchro", "recorder"), edges)
        self.assertIn(("hw", "wire"), edges)
        self.assertIn(("synchro", "wire"), edges)

    # @scenario wire/can-vocabulary#Architecture documentation matches the rank table
    # @scenario wire/schema-layout#Architecture docs match the new module counts and graph
    def test_repository_architecture_docs_match_wire(self) -> None:
        table = REPO_ROOT / "cmake" / "layering.tsv"
        docs = [REPO_ROOT / rel for rel in docs_gate.DEFAULT_DOCS]
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = docs_gate.run(REPO_ROOT, table, docs)
        self.assertEqual(code, 0, output.getvalue())
        diagram = (REPO_ROOT / "docs" / "architecture.md").read_text(encoding="utf-8")
        self.assertNotIn("HW --> REC", diagram)
        self.assertNotIn("SYN --> REC", diagram)
        self.assertIn("SYN --> WIRE", diagram)
        for doc in docs:
            text = doc.read_text(encoding="utf-8")
            self.assertIn("| R1 |", text)
            self.assertIn("`wire`", text)
            self.assertIn("| R4 |", text)
            self.assertIn("`canopen`", text)
        ranks = {}
        for line in table.read_text(encoding="utf-8").splitlines():
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            ranks[cells[0]] = int(cells[1])
        self.assertEqual(ranks["wire"], 1)
        self.assertEqual(ranks["canopen"], 4)

    def test_platform_config_valid_map_passes(self) -> None:
        config = self.root / "openspec" / "config.yaml"
        self.assertEqual(docs_gate.check_platform_config(self.root), [])
        self.assert_passes()
        self.assertEqual(
            config.read_text(encoding="utf-8"),
            platform_config(list(TARGETS)))

    def test_platform_config_negative_rows_fail_closed(self) -> None:
        config = self.root / "openspec" / "config.yaml"
        original = platform_config(list(TARGETS))
        runtime_row = ("  - nexigen::runtime -> include/nexigen/runtime/, "
                       "src/runtime/, tests/runtime/, examples/runtime/\n")
        core_row = ("  - nexigen::core -> include/nexigen/core/, src/core/, "
                    "tests/core/, examples/core/\n")
        self.assertIn(runtime_row, original)
        cases = [
            ("missing module", original.replace(runtime_row, ""),
             "openspec/config.yaml: missing module mapping for 'runtime'"),
            ("extra module", original.replace(
                runtime_row,
                "  - nexigen::ghost -> include/nexigen/ghost/, src/ghost/\n"
                + runtime_row),
             "module mapping 'ghost' is not in cmake/layering.tsv"),
            ("duplicate module", original.replace(
                runtime_row, core_row + runtime_row),
             "duplicate module mapping 'core'"),
            ("malformed row", original.replace(
                "  - nexigen::runtime -> include/nexigen/runtime/, "
                "src/runtime/, tests/runtime/, examples/runtime/",
                "  - nexigen::runtime include/nexigen/runtime/"),
             "malformed namespace mapping row for module 'runtime'"),
            ("wrong include path", original.replace(
                "nexigen::runtime -> include/nexigen/runtime/",
                "nexigen::runtime -> include/nexigen/other/"),
             "module 'runtime' include path is 'include/nexigen/other/'"),
        ]
        for name, text, needle in cases:
            with self.subTest(case=name):
                config.write_text(text, encoding="utf-8")
                errors = docs_gate.check_platform_config(self.root)
                self.assertTrue(any(needle in error for error in errors),
                                errors)
                self.assertTrue(all("openspec/config.yaml" in error
                                    for error in errors), errors)
                self.assert_fails(needle)
        config.write_text(original, encoding="utf-8")
        self.assert_passes()

    def test_platform_config_forbidden_claim_fails(self) -> None:
        config = self.root / "openspec" / "config.yaml"
        original = platform_config(list(TARGETS))
        forbidden = "cross-" + "platform"
        text = original.replace(
            "Project: nexigen-cpp — Linux-only C++23 core library.",
            f"Project: nexigen-cpp — {forbidden} C++23 core library.")
        config.write_text(text, encoding="utf-8")
        line = text.splitlines().index(
            f"  Project: nexigen-cpp — {forbidden} C++23 core library.") + 1
        errors = docs_gate.check_platform_config(self.root)
        self.assertTrue(any(
            f"openspec/config.yaml:{line}: forbidden platform claim "
            f"'{forbidden}'" in error for error in errors), errors)
        self.assert_fails(f"openspec/config.yaml:{line}:")
        self.assert_fails(f"'{forbidden}'")
        config.write_text(original, encoding="utf-8")
        self.assert_passes()

    def test_gate_rejects_adr_index_mismatch(self) -> None:
        self.assert_passes()
        readme = self.root / "docs" / "adr" / "README.md"
        original = readme.read_text(encoding="utf-8")
        readme.unlink()
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/adr/README.md: file not found", output)
        self.write("docs/adr/README.md", original.replace(
            "| [0001](0001-test.md) | Test | Accepted | Test |\n",
            "| [0001](0001-test.md) | Test | Accepted | Test |\n"
            "| [0001](0001-test.md) | Again | Accepted | Test |\n"))
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/adr/README.md:", output)
        self.assertIn("duplicate ADR index entry '0001-test.md'", output)
        self.write("docs/adr/README.md", original.replace(
            "[0001](0001-test.md)", "[0001](0099-old.md)"))
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("docs/adr/README.md:", output)
        self.assertIn("stale ADR", output)
        self.assertIn("0099-old.md", output)
        self.write("docs/adr/README.md", original)
        self.assert_passes()


    # @scenario quality/architecture-facts#Current tree yields exact deterministic counts
    def test_current_tree_yields_exact_counts(self) -> None:
        facts, errors = docs_gate.collect_facts(self.root)
        self.assertEqual(errors, [])
        self.assertEqual(facts, self.facts)
        ranks = [line.split("\t")[0] for line in TABLE.splitlines()
                 if line and not line.startswith("#")]
        self.assertEqual(facts["modules"], len(ranks))
        headers = list((self.root / "include" / "nexigen").rglob("*.hpp"))
        self.assertEqual(facts["headers_total"], len(headers))
        self.assertEqual(facts["headers_public"] + facts["headers_detail"],
                         facts["headers_total"])

    # @scenario quality/architecture-facts#Missing, duplicated or unbalanced markers fail
    def test_missing_duplicated_and_unbalanced_markers_fail(self) -> None:
        block = docs_gate.render_facts_block(self.facts)
        self.write("README.md", "# README\n\nno facts region\n")
        self.assert_fails("README.md: missing")
        self.write("README.md", "# README\n\n" + block + "\n" + block)
        self.assert_fails("README.md:")
        self.assert_fails("duplicate")
        self.write("README.md", "# README\n\n" + docs_gate.FACTS_END + "\n")
        self.assert_fails("README.md: missing")
        self.write("README.md", "# README\n\n" + docs_gate.FACTS_END + "\n"
                   + docs_gate.FACTS_BEGIN + "\n")
        self.assert_fails("unbalanced markers")

    # @scenario quality/architecture-facts#README is covered too
    def test_readme_is_covered(self) -> None:
        path = self.root / "README.md"
        original = path.read_text(encoding="utf-8")
        path.write_text("# README\n\nno facts region\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("README.md:", output)
        path.write_text(original.replace("| `capabilities` | 2 |",
                                         "| `capabilities` | 99 |"),
                        encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("README.md:", output)
        self.assertIn("fact `capabilities` is 99", output)

    # @scenario quality/architecture-facts#Wrong target or header count fails
    def test_wrong_target_and_header_count_fail(self) -> None:
        path = self.root / "docs" / "project-brief.md"
        original = path.read_text(encoding="utf-8")
        path.write_text(original.replace(
            "| R0 | `core` | `nexigen_core` |",
            "| R0 | `core` | `nexigen_bad` |"), encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("core target is documented as `nexigen_bad`", output)
        path.write_text(original.replace(
            "| R0 | `core` | `nexigen_core` | STATIC | 1 |",
            "| R0 | `core` | `nexigen_core` | STATIC | 99 |"), encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("core header count is documented as 99", output)
        path.write_text(original, encoding="utf-8")
        self.assert_passes()

    # @scenario quality/architecture-facts#Diagram stays in sync with a new include
    def test_diagram_stays_in_sync_with_new_include(self) -> None:
        self.write("include/nexigen/chrono/timestamp.hpp",
                   "#pragma once\n#include <nexigen/core/result.hpp>\n")
        self.assert_fails("docs/architecture.md: missing edge chrono -> core")
        path = self.root / "docs" / "architecture.md"
        updated = path.read_text(encoding="utf-8").replace(
            "    TOOLS[\"tools/* · nexigen-exec<br/>CLI\"]\n",
            "    TOOLS[\"tools/* · nexigen-exec<br/>CLI\"]\n"
            "    CHR --> CORE\n")
        self.assertIn("CHR --> CORE", updated)
        path.write_text(updated, encoding="utf-8")
        self.assert_passes()

    # @scenario quality/architecture-facts#Scenario tests cover facts, metadata, edges and writer
    def test_scenario_suite_covers_facts_metadata_edges_and_writer(self) -> None:
        required = (
            "test_stale_fact_names_document_line_and_values",
            "test_missing_facts_marker_fails",
            "test_duplicate_facts_region_fails",
            "test_wrong_target_fails",
            "test_wrong_type_fails",
            "test_wrong_header_count_fails",
            "test_missing_diagram_edge_fails",
            "test_extra_diagram_edge_fails",
            "test_write_rewrites_only_region_and_is_idempotent",
            "test_wrong_rank_names_document_line_and_ranks",
            "test_misplaced_diagram_node_fails",
        )
        for name in required:
            self.assertTrue(callable(getattr(GateTest, name, None)), name)

    # @scenario quality/architecture-facts#Valid active change and legacy archive pass
    def test_valid_active_change_and_legacy_archive_pass(self) -> None:
        change = "openspec/changes/active-valid"
        self.write(f"{change}/proposal.md", "# Proposal\n")
        self.write_change_facts(change)
        self.assertFalse(
            (self.root / "openspec/changes/archive/change-a" /
             "expected-facts.tsv").exists())
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertNotIn("expected-facts.tsv", output)



if __name__ == "__main__":
    unittest.main()
