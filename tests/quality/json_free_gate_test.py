#!/usr/bin/env python3
"""Scenario tests for cmake/check_json_free.py (spec core/json-free-vocabulary)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_json_free", REPO_ROOT / "cmake" / "check_json_free.py")
json_free = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(json_free)

LIST_HEADER = "# header (relative to include/nexigen/)\n"


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "include" / "nexigen" / "core").mkdir(parents=True)
        (self.root / "cmake").mkdir()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_gate(self, entries: list[str]) -> tuple[int, str]:
        list_path = self.root / "cmake" / "json-free-headers.txt"
        list_path.write_text(LIST_HEADER + "".join(f"{entry}\n" for entry in entries),
                             encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(self.root, list_path)
        return code, output.getvalue()

    def test_listed_header_reaching_json_fails_with_chain(self) -> None:
        self.write("include/nexigen/core/a.hpp", "#pragma once\n#include <nexigen/core/b.hpp>\n")
        self.write("include/nexigen/core/b.hpp",
                   "#pragma once\n#include <nlohmann/json.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("core/a.hpp: reaches nlohmann via "
                      "nexigen/core/a.hpp -> nexigen/core/b.hpp (nlohmann/json.hpp)", output)

    def test_direct_parser_include_fails(self) -> None:
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nlohmann/json.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("nlohmann/json.hpp", output)

    def test_forward_declaration_is_allowed(self) -> None:
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nlohmann/json_fwd.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 0, output)
        self.assertIn("json-free: ok (1 header(s)", output)

    def test_clean_header_passes(self) -> None:
        self.write("include/nexigen/core/error_code.hpp",
                   "#pragma once\n#include <string_view>\n")
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nexigen/core/error_code.hpp>\n")
        code, output = self.run_gate(["core/a.hpp", "core/error_code.hpp"])
        self.assertEqual(code, 0, output)
        self.assertIn("json-free: ok (2 header(s)", output)

    def test_stale_entry_fails(self) -> None:
        code, output = self.run_gate(["core/missing.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("stale entry, header not found: core/missing.hpp", output)

    def test_duplicate_entry_fails(self) -> None:
        self.write("include/nexigen/core/a.hpp", "#pragma once\n")
        code, output = self.run_gate(["core/a.hpp", "core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("listed twice", output)

    def test_repository_gate_is_green_and_wired(self) -> None:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(REPO_ROOT, REPO_ROOT / "cmake" / "json-free-headers.txt")
        self.assertEqual(code, 0, output.getvalue())
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn("check_json_free", runner)

    # @scenario wire/can-vocabulary#Wire headers stay JSON-free
    # @scenario wire/schema-layout#JSON-free gate covers the moved header
    def test_wire_headers_are_listed_and_json_free(self) -> None:
        entries = {
            line.strip()
            for line in (REPO_ROOT / "cmake" / "json-free-headers.txt")
            .read_text(encoding="utf-8")
            .splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        }
        for header in (
            "wire/can/can_channel_state.hpp",
            "wire/can/can_channel_status.hpp",
            "wire/can/can_error_flags.hpp",
            "wire/can/can_frame_flags.hpp",
            "wire/can/can_message.hpp",
            "wire/can/can_message_batch.hpp",
            "wire/can/can_message_kind.hpp",
            "wire/can/can_message_origin.hpp",
            "wire/can/can_timestamp_source.hpp",
            "wire/schema/schema_layout.hpp",
        ):
            self.assertIn(header, entries)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(REPO_ROOT, REPO_ROOT / "cmake" / "json-free-headers.txt")
        self.assertEqual(code, 0, output.getvalue())


if __name__ == "__main__":
    unittest.main()
