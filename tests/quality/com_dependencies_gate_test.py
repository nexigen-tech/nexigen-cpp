#!/usr/bin/env python3
"""Scenario tests for cmake/check_com_dependencies.py (spec com/compiled-units)."""

from __future__ import annotations

import contextlib
import datetime as _dt
import importlib.util
import io
import resource
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_com_dependencies", REPO_ROOT / "cmake" / "check_com_dependencies.py")
com_deps = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(com_deps)

GROUPS_HEADER = "# header\tgroup\n"
BASELINE_HEADER = "# header\tinclude\tdeadline\treason\n"
TODAY = _dt.date(2026, 12, 12)


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "include" / "nexigen" / "com").mkdir(parents=True)
        (self.root / "cmake").mkdir()
        self.groups = self.root / "cmake" / "com-groups.tsv"
        self.baseline = self.root / "cmake" / "com-vocabulary-baseline.tsv"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def set_groups(self, rows: list[tuple[str, str]]) -> None:
        self.write("cmake/com-groups.tsv",
                   GROUPS_HEADER + "".join(f"{header}\t{group}\n" for header, group in rows))

    def set_baseline(self, rows: list[tuple[str, str, str, str]],
                     ceiling: int | None = 0) -> None:
        text = BASELINE_HEADER
        if ceiling is not None:
            text += f"# ceiling\t{ceiling}\n"
        text += "".join("\t".join(row) + "\n" for row in rows)
        self.write("cmake/com-vocabulary-baseline.tsv", text)

    def run_gate(self) -> tuple[int, str]:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = com_deps.run(self.root, self.groups, self.baseline, TODAY)
        return code, output.getvalue()

    # @scenario com/compiled-units#An unlisted header fails
    def test_unlisted_header_fails(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/a.hpp: no group row", output)

    # @scenario com/compiled-units#A vocabulary header that includes the transport fails
    def test_vocabulary_header_including_transport_fails_with_chain(self) -> None:
        self.write("include/nexigen/com/service_naming.hpp",
                   "#pragma once\n#include <iox2/iceoryx2.hpp>\n")
        self.set_groups([("com/service_naming.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/service_naming.hpp: vocabulary header reaches iox2/iceoryx2.hpp via "
                      "nexigen/com/service_naming.hpp -> iox2/iceoryx2.hpp", output)
        self.assertIn("[com/service_naming.hpp:2]", output)

    # @scenario com/compiled-units#A transport header is not reported
    def test_transport_header_is_now_vocabulary_and_not_reported(self) -> None:
        self.write("include/nexigen/com/subscriber.hpp",
                   "#pragma once\n#include <nexigen/com/service_name.hpp>\n")
        self.write("include/nexigen/com/service_name.hpp", "#pragma once\n")
        self.set_groups([("com/subscriber.hpp", "vocabulary"),
                         ("com/service_name.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("com-dependencies: ok (2 header(s): 2 vocabulary, 0 transport)", output)
        self.assertIn("installed headers check ok (2 header(s))", output)

    def test_transport_group_row_fails_closed(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([("com/a.hpp", "transport")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("group 'transport' is retired", output)

    def test_vocabulary_through_project_header_fails_with_chain(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("nexigen/com/a.hpp -> nexigen/com/b.hpp -> nlohmann/json.hpp", output)
        self.assertIn("[com/b.hpp:2]", output)

    def test_baselined_json_origin_allows_derived_header(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")],
                          ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("ceiling must be 0", output)

    def test_zero_ceiling_blocks_baseline_rows(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("1 row(s) exceed the ceiling of 0", output)

    def test_stale_baseline_fails(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("stale entry, com/b.hpp no longer includes nlohmann/json.hpp", output)

    def test_expired_baseline_fails(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2026-01-01", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("expired on 2026-01-01", output)

    def test_missing_listed_header_fails(self) -> None:
        self.set_groups([("com/gone.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/gone.hpp: listed in com-groups.tsv but not found", output)

    def test_unknown_group_fails(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([("com/a.hpp", "widget")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("unknown group 'widget'", output)

    def test_non_comment_token_and_namespace_report_file_and_line(self) -> None:
        self.set_groups([])
        self.write("include/nexigen/logging/bad.hpp",
                   "#pragma once\nnamespace iox2 {\nstruct X {};\n}\n"
                   "inline void f() { iox2::X x; (void)x; }\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("logging/bad.hpp:2: forbidden namespace iox2 block", output)
        self.assertIn("logging/bad.hpp:5: forbidden iox2 token", output)

    def test_comments_mentioning_iox2_do_not_fail(self) -> None:
        self.write("include/nexigen/com/a.hpp",
                   "#pragma once\n// never names iox2::CallbackProgression\n"
                   "/* iox2_block */\ninline int value() { return 1; }\n")
        self.set_groups([("com/a.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_any_installed_header_transitively_reaching_iox2_fails(self) -> None:
        self.set_groups([])
        self.write("include/nexigen/core/a.hpp", "#pragma once\n#include <nexigen/core/b.hpp>\n")
        self.write("include/nexigen/core/b.hpp",
                   "#pragma once\n#include <iox2/other.hpp>\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("core/b.hpp:2: installed header reaches iox2/other.hpp via "
                      "nexigen/core/a.hpp -> nexigen/core/b.hpp -> iox2/other.hpp "
                      "(from core/a.hpp)", output)

    def _header_command(self) -> list[str] | None:
        compiler = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
        if compiler is None:
            return None
        json_inc = next((p for p in sorted(REPO_ROOT.glob(
            "build*/_deps/nlohmann_json-src/include")) if p.is_dir()), None)
        if json_inc is None:
            system = Path("/usr/include")
            if not (system / "nlohmann" / "json_fwd.hpp").is_file():
                return None
            json_inc = system
        return [compiler, "-std=c++23", f"-I{REPO_ROOT / 'include'}", "-isystem",
                str(json_inc), "-DJSON_NOEXCEPTION=1", "-D_GNU_SOURCE",
                "-D_POSIX_C_SOURCE=200809L", "-fno-exceptions", "-frtti"]

    def _assert_cheap_header(self, header: str) -> None:
        base = self._header_command()
        if base is None:
            self.skipTest("C++ compiler or nlohmann/json_fwd.hpp unavailable")
        source = f"#include <{header}>\n"
        pre = subprocess.run(base + ["-E", "-x", "c++", "-"], input=source,
                             cwd=REPO_ROOT, capture_output=True, text=True, timeout=30)
        self.assertEqual(pre.returncode, 0, pre.stderr)
        self.assertNotIn("iox2", pre.stdout, header)
        self.assertNotIn("nlohmann/json.hpp", pre.stdout, header)
        best_cpu = float("inf")
        for _ in range(3):
            before = resource.getrusage(resource.RUSAGE_CHILDREN)
            started = time.perf_counter()
            result = subprocess.run(base + ["-fsyntax-only", "-x", "c++", "-"],
                                    input=source, cwd=REPO_ROOT, capture_output=True,
                                    text=True, timeout=30)
            after = resource.getrusage(resource.RUSAGE_CHILDREN)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertGreater(time.perf_counter() - started, 0.0)
            cpu = ((after.ru_utime - before.ru_utime) +
                   (after.ru_stime - before.ru_stime))
            best_cpu = min(best_cpu, cpu)
        self.assertLessEqual(best_cpu, 0.45,
                             f"{header}: standalone compile CPU {best_cpu:.3f}s > 0.45s")

    # @scenario com/compiled-units#Error remains cheap
    def test_error_header_remains_cheap(self) -> None:
        self._assert_cheap_header("nexigen/com/pubsub/error.hpp")

    # @scenario com/compiled-units#EventId does not drag the transport
    def test_event_id_does_not_drag_the_transport(self) -> None:
        self._assert_cheap_header("nexigen/com/event/event_id.hpp")

    # @scenario com/compiled-units#The plain headers have no inline bodies
    def test_plain_headers_have_no_inline_bodies(self) -> None:
        mapping = (
            ("com/event/event_id.hpp", "src/com/event/event_id.cpp", ("to_string",)),
            ("com/pubsub/callback_progression.hpp",
             "src/com/pubsub/callback_progression.cpp", ("to_json", "from_json")),
            ("com/pubsub/error.hpp", "src/com/pubsub/error.cpp", ("to_json", "from_json")),
            ("com/pubsub/loss_reason.hpp",
             "src/com/pubsub/loss_reason.cpp", ("to_json", "from_json")),
            ("com/pubsub/publish_outcome.hpp",
             "src/com/pubsub/publish_outcome.cpp", ("to_json", "from_json")),
            ("com/pubsub/service_naming.hpp", "src/com/pubsub/service_naming.cpp",
             ("video_stream_service", "video_stream_service_for_env")),
            ("com/pubsub/service_naming.hpp", "src/com/pubsub/safe_id.cpp",
             ("is_safe_id_char", "is_safe_id", "is_safe_stream_name")),
            ("com/pubsub/timestamp_domain.hpp",
             "src/com/pubsub/timestamp_domain.cpp", ("to_json", "from_json")),
            ("com/pubsub/transport_header.hpp",
             "src/com/pubsub/transport_header.cpp", ("to_string", "to_json", "from_json")),
            ("com/pubsub/wait_outcome.hpp",
             "src/com/pubsub/wait_outcome.cpp", ("to_json", "from_json")),
        )
        for header, source, names in mapping:
            header_text = (REPO_ROOT / "include" / "nexigen" / header).read_text(
                encoding="utf-8")
            source_text = (REPO_ROOT / source).read_text(encoding="utf-8")
            for name in names:
                inline = rf"\b{name}\s*\([^;{{}}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{{"
                self.assertNotRegex(header_text, inline, f"{header} defines {name} inline")
                self.assertRegex(source_text, rf"\b{name}\s*\(", f"{source} missing {name}")
        private_header = (REPO_ROOT / "src/com/backend/iceoryx2/error_mapping.hpp").read_text(
            encoding="utf-8")
        self.assertEqual(private_header.count("Error map_error("), 27)
        self.assertNotRegex(private_header,
                            r"Error\s+map_error\([^;{}]*\)\s*(?:noexcept\s*)?\{")

    # @scenario com/compiled-units#Private backend closure is bounded
    def test_private_backend_closure_is_bounded(self) -> None:
        for path in sorted((REPO_ROOT / "src").rglob("*")):
            if not path.is_file() or path.suffix not in {".cpp", ".hpp", ".h"}:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            if "#include <iox2/" in text:
                rel = path.relative_to(REPO_ROOT).as_posix()
                self.assertTrue(rel.startswith("src/com/backend/"), rel)
        for path in sorted((REPO_ROOT / "include").rglob("*.hpp")):
            text = path.read_text(encoding="utf-8", errors="ignore")
            self.assertNotRegex(text, r"#\s*include\s*[<\"][^>\"]*iox2", str(path))
        result = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake/check_header_closure.py"),
             "--root", str(REPO_ROOT)], cwd=REPO_ROOT, capture_output=True,
            text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("ok (42 header(s)", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
