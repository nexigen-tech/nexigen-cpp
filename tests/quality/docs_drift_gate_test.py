#!/usr/bin/env python3
"""Scenario tests for cmake/check_docs_links.py (spec quality/docs-drift)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_docs_links", REPO_ROOT / "cmake" / "check_docs_links.py")
assert SPEC is not None and SPEC.loader is not None
docs_links = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(docs_links)

HEADER = "# kind\tpattern\treason\n"
CLEAN_README = (
    "# Readme\n\n"
    "[Guide](docs/guide.md)\n\n"
    "See `src/main.cpp` and `include/nexigen/foo/bar.hpp`.\n"
    "Runtime artifacts: `execution_manager.jsonl`, `suite-state.json`.\n"
)


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name).resolve()
        (self.root / "cmake").mkdir()
        (self.root / "docs").mkdir()
        (self.root / "src").mkdir()
        (self.root / "include" / "nexigen" / "foo").mkdir(parents=True)
        (self.root / "docs" / "articles").mkdir(parents=True)
        (self.root / "openspec" / "specs" / "demo").mkdir(parents=True)
        self.write("README.md", CLEAN_README)
        self.write("TODO.md", "# TODO\n\n- [ ] Open item.\n")
        self.write("docs/guide.md", "# Guide\n\n[Readme](../README.md)\n")
        self.write("docs/articles/guide.md",
                   "# Article\n\n[Guide](../guide.md)\n\nSee `src/main.cpp`.\n")
        self.write("docs/articles/hw/deep.md",
                   "# Nested article\n\n[Guide](../../guide.md)\n\nSee `src/main.cpp`.\n")
        self.write("docs/safety/traceability.md",
                   "# Safety traceability\n\n[Guide](../guide.md)\n\nSee `src/main.cpp`.\n")
        self.write("openspec/specs/demo/spec.md", (
            "# Spec\n\n[Guide](../../../docs/guide.md)\n\n"
            "Retired `src/old_removed.cpp` and `include/nexigen/old_removed.hpp`.\n"
        ))
        self.write("src/main.cpp", "int main() { return 0; }\n")
        self.write("include/nexigen/foo/bar.hpp", "#pragma once\n")
        self.allowlist_lines: list[str] = []

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def write_allowlist(self, text: str) -> Path:
        path = self.root / "cmake" / "docs-drift-allowlist.txt"
        path.write_text(text, encoding="utf-8")
        return path

    def run_gate(self, allowlist: Path | None = None) -> tuple[int, str, str]:
        if allowlist is None:
            allowlist = self.write_allowlist(
                HEADER + "".join(self.allowlist_lines))
        output = io.StringIO()
        error = io.StringIO()
        with contextlib.redirect_stdout(output), contextlib.redirect_stderr(error):
            code = docs_links.run(self.root, allowlist)
        return code, output.getvalue(), error.getvalue()

    def assert_passes(self) -> None:
        code, output, error = self.run_gate()
        self.assertEqual(code, 0, output + error)

    def assert_fails(self, needle: str) -> tuple[str, str]:
        code, output, error = self.run_gate()
        self.assertEqual(code, 1, output + error)
        self.assertIn(needle, output)
        return output, error

    # -- links --------------------------------------------------------------

    def test_broken_local_markdown_link_fails(self) -> None:
        self.write("docs/guide.md", "# Guide\n\n[Missing](missing.md)\n")
        output, _error = self.assert_fails("docs/guide.md:3: link: missing.md")
        self.assertIn("1 finding(s)", output)

    def test_links_resolve_relative_to_the_document(self) -> None:
        self.write("docs/guide.md", "# Guide\n\n[Sibling](second.md)\n")
        self.write("docs/second.md", "# Second\n")
        self.assert_passes()

    def test_external_anchor_and_glob_links_are_skipped(self) -> None:
        self.write("docs/guide.md", (
            "# Guide\n\n"
            "[Web](https://example.test/x.md) [Mail](mailto:a@example.test)\n"
            "[Anchor](#guide) [Glob](*.md) [Placeholder](<name>.md)\n"
        ))
        self.assert_passes()

    def test_links_in_fenced_code_are_skipped(self) -> None:
        self.write("docs/guide.md", (
            "# Guide\n\n"
            "```markdown\n"
            "[Not a link](missing.md)\n"
            "```\n"
        ))
        self.assert_passes()

    # -- article and normative-spec scopes --------------------------------

    def test_article_broken_link_fails(self) -> None:
        self.write("docs/articles/guide.md",
                   "# Article\n\n[Missing](../missing.md)\n")
        self.assert_fails("docs/articles/guide.md:3: link: ../missing.md")

    def test_article_missing_backticked_path_fails(self) -> None:
        self.write("docs/articles/guide.md", "# Article\n\nSee `src/missing.cpp`.\n")
        self.assert_fails("docs/articles/guide.md:3: path: src/missing.cpp")

    def test_article_forbidden_token_fails(self) -> None:
        self.write("docs/articles/guide.md", "# Article\n\nOld Infrastructure facade.\n")
        self.assert_fails("docs/articles/guide.md:3: token: Infrastructure")

    def test_nested_article_broken_link_fails(self) -> None:
        self.write("docs/articles/hw/deep.md",
                   "# Nested article\n\n[Missing](../../missing.md)\n")
        self.assert_fails("docs/articles/hw/deep.md:3: link: ../../missing.md")

    def test_nested_article_missing_backticked_path_fails(self) -> None:
        self.write("docs/articles/hw/deep.md",
                   "# Nested article\n\nSee `src/missing.cpp`.\n")
        self.assert_fails("docs/articles/hw/deep.md:3: path: src/missing.cpp")

    def test_nested_article_forbidden_token_fails(self) -> None:
        self.write("docs/articles/hw/deep.md",
                   "# Nested article\n\nOld Infrastructure facade.\n")
        self.assert_fails("docs/articles/hw/deep.md:3: token: Infrastructure")

    def test_safety_broken_link_fails(self) -> None:
        self.write("docs/safety/traceability.md",
                   "# Safety traceability\n\n[Missing](../missing.md)\n")
        self.assert_fails("docs/safety/traceability.md:3: link: ../missing.md")

    def test_safety_missing_backticked_path_fails(self) -> None:
        self.write("docs/safety/traceability.md",
                   "# Safety traceability\n\nSee `src/missing.cpp`.\n")
        self.assert_fails("docs/safety/traceability.md:3: path: src/missing.cpp")

    def test_safety_forbidden_token_fails(self) -> None:
        self.write("docs/safety/traceability.md",
                   "# Safety traceability\n\nOld Infrastructure facade.\n")
        self.assert_fails("docs/safety/traceability.md:3: token: Infrastructure")

    def test_spec_forbidden_token_fails(self) -> None:
        self.write("openspec/specs/demo/spec.md", "# Spec\n\nOld Infrastructure facade.\n")
        self.assert_fails("openspec/specs/demo/spec.md:3: token: Infrastructure")

    def test_spec_broken_link_fails(self) -> None:
        self.write("openspec/specs/demo/spec.md",
                   "# Spec\n\n[Missing](missing.md)\n")
        self.assert_fails("openspec/specs/demo/spec.md:3: link: missing.md")

    def test_spec_backticked_retired_path_is_not_resolved(self) -> None:
        self.write("openspec/specs/demo/spec.md", (
            "# Spec\n\n"
            "The retired `src/exec/old_manager.cpp`, `include/nexigen/old.hpp`,\n"
            "and hypothetical `docs/old/spec.md` are quoted, not links.\n"
        ))
        self.assert_passes()

    def test_legacy_facade_tokens_fail(self) -> None:
        cases = [
            ("`App` facade.\n", "token: `App`"),
            ("Use App<Policy> here.\n", "token: App<P"),
            ("Call app::App directly.\n", "token: app::App"),
            ("Call App::create here.\n", "token: App::"),
        ]
        for body, needle in cases:
            with self.subTest(needle=needle):
                self.write("docs/guide.md", "# Guide\n\n" + body)
                output, _error = self.assert_fails(needle)
                self.assertIn("docs/guide.md:3: " + needle, output)

    def test_reviewed_term_allowlist_exemption_is_line_scoped(self) -> None:
        self.allowlist_lines.append(
            "term\tforbidden legacy identifier such as.*(?:Infrastructure|nexigen-run)"
            "\tquality/docs-drift spec scenario names forbidden tokens as examples\n")
        self.write("openspec/specs/demo/spec.md", (
            "# Spec\n\n"
            "An active document contains a forbidden legacy identifier such as "
            "`Infrastructure` or `nexigen-run` as examples.\n"
        ))
        code, output, error = self.run_gate()
        self.assertEqual(code, 0, output + error)

        self.write("openspec/specs/demo/spec.md", (
            "# Spec\n\n"
            "An active document contains a forbidden legacy identifier such as "
            "`Infrastructure` or `nexigen-run` as examples.\n"
            "Infrastructure elsewhere in the same specification.\n"
        ))
        self.assert_fails("openspec/specs/demo/spec.md:4: token: Infrastructure")

    # -- backticked paths ---------------------------------------------------

    def test_missing_backticked_source_path_fails(self) -> None:
        self.write("docs/guide.md", "# Guide\n\nSee `src/missing.cpp`.\n")
        self.assert_fails("docs/guide.md:3: path: src/missing.cpp")

    def test_backticked_path_resolution_bases(self) -> None:
        self.write("include/nexigen/foo/bar.hpp", "#pragma once\n")
        self.write("docs/agents/sub/local.txt", "note\n")
        self.write("docs/agents/guide.md", (
            "# Guide\n\n"
            "Root `include/nexigen/foo/bar.hpp`, public `<nexigen/foo/bar.hpp>`,\n"
            "module `foo/bar.hpp:12-14`, document-relative `sub/local.txt`.\n"
        ))
        self.assert_passes()

    def test_globs_placeholders_and_urls_are_skipped_for_paths(self) -> None:
        self.write("docs/guide.md", (
            "# Guide\n\n"
            "`src/**/*.cpp`, `src/<module>/file.cpp`, `include/x/{a,b}.hpp`,\n"
            "`https://example.test/a.hpp`, `include/nexigen/foo/bar.hpp.`\n"
        ))
        self.assert_passes()

    def test_trailing_punctuation_and_line_suffix_are_stripped(self) -> None:
        self.write("docs/guide.md", "# Guide\n\nSee `src/missing.cpp:12-14`.\n")
        self.assert_fails("docs/guide.md:3: path: src/missing.cpp")

    def test_paths_in_fenced_code_are_skipped(self) -> None:
        self.write("docs/guide.md", (
            "# Guide\n\n"
            "```cpp\n"
            "// `src/missing.cpp` in a fenced block is not scanned.\n"
            "```\n"
        ))
        self.assert_passes()

    # -- forbidden legacy tokens -------------------------------------------

    def test_forbidden_legacy_token_fails(self) -> None:
        self.write("docs/guide.md", "# Guide\n\nOld Infrastructure facade.\n")
        self.assert_fails("docs/guide.md:3: token: Infrastructure")

    def test_nexigen_run_token_fails(self) -> None:
        self.write("docs/guide.md", "# Guide\n\nRun `nexigen-run`.\n")
        self.assert_fails("docs/guide.md:3: token: nexigen-run")

    def test_findings_are_sorted_and_deduplicated(self) -> None:
        self.write("docs/broken.md", (
            "# Broken\n\n"
            "Infrastructure `src/missing.cpp` [x](gone.md) Infrastructure\n"
        ))
        self.write("README.md", CLEAN_README + "\n`src/missing.cpp`\n")
        self.assert_fails("docs/broken.md:3: token: Infrastructure")
        code, output, error = self.run_gate()
        self.assertEqual(code, 1, output + error)
        findings = [line for line in output.splitlines() if ": " in line and not line.startswith("docs-links:")]
        self.assertEqual(findings, sorted(findings))
        self.assertEqual(len(findings), len(set(findings)))

    # -- historical and closed-TODO exclusions -----------------------------

    def test_historical_document_is_excluded_by_allowlist(self) -> None:
        self.write("docs/historical.md", "# Old\n\nInfrastructure `src/old.cpp`\n")
        self.allowlist_lines.append(
            "historical\tdocs/historical.md\tfrozen snapshot\n")
        self.assert_passes()

    def test_adr_and_archived_changes_are_outside_active_scope(self) -> None:
        self.write("docs/adr/0001-old.md", "# ADR\n\nInfrastructure `nexigen-run`\n")
        self.write("openspec/changes/archive/2026-01-01-old/spec.md",
                   "# Old\n\nInfrastructure ``nexigen-run``\n")
        self.assert_passes()

    def test_closed_todo_entries_and_continuations_are_excluded(self) -> None:
        self.write("TODO.md", (
            "# TODO\n\n"
            "- [x] old items — Infrastructure setup (`src/old.cpp`)\n"
            "  continuation mentions `nexigen-run`\n"
            "- [ ] open item.\n"
        ))
        self.assert_passes()

    def test_open_todo_entry_is_still_checked(self) -> None:
        self.write("TODO.md", (
            "# TODO\n\n"
            "- [x] closed item — no legacy names\n"
            "- [ ] open item — Infrastructure\n"
        ))
        self.assert_fails("TODO.md:4: token: Infrastructure")

    # -- each allowlist category -------------------------------------------

    def test_runtime_allowlist_suppresses_only_its_target(self) -> None:
        self.write("docs/guide.md",
                   "# Guide\n\n`quality/latency.tsv` and `other/missing.hpp`\n")
        self.allowlist_lines.append(
            "runtime\tquality/latency.tsv\tnightly artifact\n")
        self.assert_fails("docs/guide.md:3: path: other/missing.hpp")
        self.assertNotIn("quality/latency.tsv", self.assert_fails("other/missing.hpp")[0])

        self.write("docs/guide.md", "# Guide\n\n`quality/latency.tsv`\n")
        self.assert_passes()

    def test_external_allowlist_category(self) -> None:
        self.write("docs/guide.md", "# Guide\n\n`nlohmann/json_fwd.hpp`\n")
        self.assert_fails("docs/guide.md:3: path: nlohmann/json_fwd.hpp")
        self.allowlist_lines.append(
            "external\tnlohmann/json_fwd.hpp\texternal dependency\n")
        self.assert_passes()

    def test_example_allowlist_category(self) -> None:
        self.write("docs/guide.md", "# Guide\n\nDo not copy `ui/theme.cpp`.\n")
        self.assert_fails("docs/guide.md:3: path: ui/theme.cpp")
        self.allowlist_lines.append(
            "example\tui/theme.cpp\trecipe-relative example path\n")
        self.assert_passes()

    def test_term_allowlist_category_is_contextual(self) -> None:
        self.write("docs/guide.md", (
            "# Guide\n\n"
            "Infrastructure mentioned beside runner_control_thread.\n"
        ))
        self.assert_fails("docs/guide.md:3: token: Infrastructure")
        self.allowlist_lines.append(
            "term\t\\brunner_control_thread\\b\tmanifest key context\n")
        self.assert_passes()

        self.write("docs/guide.md", (
            "# Guide\n\n"
            "Infrastructure beside runner_control_thread.\n"
            "Infrastructure elsewhere.\n"
        ))
        self.assert_fails("docs/guide.md:4: token: Infrastructure")

    def test_allowlist_suppression_is_target_scoped(self) -> None:
        self.write("docs/guide.md",
                   "# Guide\n\n`quality/latency.tsv` and `src/missing.hpp`.\n")
        self.allowlist_lines.append(
            "runtime\tquality/latency.tsv\tnightly artifact\n")
        self.assert_fails("docs/guide.md:3: path: src/missing.hpp")
        output, _error = self.assert_fails("src/missing.hpp")
        self.assertNotIn("quality/latency.tsv", output)

    # -- fail-closed configuration and read-only ---------------------------

    def test_missing_allowlist_fails_closed_and_names_path(self) -> None:
        missing = self.root / "cmake" / "absent-allowlist.txt"
        code, _output, error = self.run_gate(missing)
        self.assertEqual(code, 2)
        self.assertIn(str(missing), error)
        self.assertIn("allowlist not found", error)

    def test_malformed_allowlist_rows_fail_closed(self) -> None:
        path = self.root / "cmake" / "docs-drift-allowlist.txt"
        cases = [
            ("# bad\theader\n", "missing the '# kind<TAB>pattern<TAB>reason' header"),
            (HEADER + "runtime\tonly-two-fields\n",
             "expected 3 tab-separated fields"),
            (HEADER + "bogus\tpattern\treason\n", "unknown kind 'bogus'"),
            (HEADER + "runtime\tpattern\t\n", "kind, pattern and reason are required"),
            (HEADER + "term\t[\tinvalid\n", "invalid term regex"),
        ]
        for text, needle in cases:
            with self.subTest(needle=needle):
                path.write_text(text, encoding="utf-8")
                code, _output, error = self.run_gate(path)
                self.assertEqual(code, 2, error)
                self.assertIn(str(path), error)
                self.assertIn(needle, error)

    def test_clean_tree_passes_and_gate_is_read_only(self) -> None:
        allowlist = self.write_allowlist(HEADER)
        before = {
            path.relative_to(self.root).as_posix(): path.read_bytes()
            for path in self.root.rglob("*") if path.is_file()
        }
        code, output, error = self.run_gate(allowlist)
        self.assertEqual(code, 0, output + error)
        self.assertIn("active document(s) checked", output)
        after = {
            path.relative_to(self.root).as_posix(): path.read_bytes()
            for path in self.root.rglob("*") if path.is_file()
        }
        self.assertEqual(before, after)


if __name__ == "__main__":
    unittest.main()
