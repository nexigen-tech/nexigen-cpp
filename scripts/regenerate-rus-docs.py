#!/usr/bin/env python3
"""Regenerate Word 97-2003 docs/*-rus.doc exports from paired Markdown sources.

The helper is a deterministic, offline cold-path tool. The generated
``docs/*-rus.doc`` binaries are manual release-checklist artifacts: fast
quality gates and CI never regenerate them or invoke LibreOffice. After
changing any ``docs/*-rus.md``, run this helper manually as a release
checklist step and commit the paired ``docs/*-rus.doc`` output. A missing
``soffice`` fails with a diagnostic before modifying any target.

The ``--self-test`` mode validates rendering, pair discovery, command
construction, OLE2 validation and the missing-LibreOffice fail-closed path
without invoking LibreOffice; it runs in the quality CTest set as
``nexigen_regenerate_rus_docs_selftest``.

The helper:

1. Discover paired docs/*-rus.md and docs/*-rus.doc files (or resolve explicit
   base names such as ``time-base-rus``).
2. Render each Markdown source to HTML with a small stdlib converter.
3. Convert the HTML with headless LibreOffice using the explicit
   ``doc:MS Word 97`` filter and a fresh temporary UserInstallation profile.
4. Validate the OLE2 magic and ``file(1)`` signature, then atomically replace
   each target only after every selected document converted successfully.
"""

from __future__ import annotations

import argparse
import contextlib
import html
import io
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOCS_DIR = ROOT / "docs"

OLE2_MAGIC = bytes.fromhex("d0cf11e0a1b11ae1")
DOC_SIGNATURE = "Composite Document File V2 Document"

_FENCE_RE = re.compile(r"^ {0,3}(`{3,}|~{3,})(.*)$")
_HEADING_RE = re.compile(r"^ {0,3}(#{1,6})\s+(.*?)\s*#*\s*$")
_HR_RE = re.compile(r"^ {0,3}(?:(?:\*\s*){3,}|(?:-\s*){3,}|(?:_\s*){3,})$")
_BLOCKQUOTE_RE = re.compile(r"^ {0,3}> ?(.*)$")
_LIST_RE = re.compile(r"^( {0,3})([-+*]|\d+[.)])\s+(.*)$")


def _escape_text(value: str) -> str:
    return html.escape(value, quote=False)


def _escape_attr(value: str) -> str:
    return html.escape(value, quote=True)


def _find_closing_delimiter(text: str, start: int, delimiter: str) -> int:
    """Return the next standalone delimiter occurrence, or -1."""
    pos = start
    size = len(delimiter)
    while True:
        pos = text.find(delimiter, pos)
        if pos < 0:
            return -1
        if delimiter in ("*", "_"):
            if pos > 0 and text[pos - 1] == delimiter:
                pos += size
                continue
            if pos + 1 < len(text) and text[pos + 1] == delimiter:
                pos += size
                continue
        return pos


def inline_markdown(text: str) -> str:
    """Render inline Markdown (code, links, bold, italic) with HTML escaping."""
    text = text.replace("\r\n", "\n").replace("\r", "\n").replace("\n", " ")
    out: list[str] = []
    i = 0
    length = len(text)
    while i < length:
        char = text[i]

        if char == "\\" and i + 1 < length and text[i + 1] in "\\`*_{}[]()#+-.!|":
            out.append(_escape_text(text[i + 1]))
            i += 2
            continue

        if char == "`":
            run_end = i
            while run_end < length and text[run_end] == "`":
                run_end += 1
            ticks = text[i:run_end]
            close = text.find(ticks, run_end)
            if close >= 0:
                code = text[run_end:close]
                if len(code) >= 2 and code.startswith(" ") and code.endswith(" ") and code.strip():
                    code = code[1:-1]
                out.append(f"<code>{_escape_text(code)}</code>")
                i = close + len(ticks)
                continue
            out.append(_escape_text(ticks))
            i = run_end
            continue

        if char == "!" and i + 1 < length and text[i + 1] == "[":
            marker = text.find("](", i + 2)
            if marker >= 0:
                end = text.find(")", marker + 2)
                if end >= 0:
                    alt = text[i + 2:marker]
                    url = text[marker + 2:end].strip()
                    out.append(
                        f'<img src="{_escape_attr(url)}" alt="{_escape_attr(alt)}">'
                    )
                    i = end + 1
                    continue

        if char == "[":
            marker = text.find("](", i + 1)
            if marker >= 0:
                end = text.find(")", marker + 2)
                if end >= 0:
                    label = text[i + 1:marker]
                    url = text[marker + 2:end].strip()
                    out.append(
                        f'<a href="{_escape_attr(url)}">{inline_markdown(label)}</a>'
                    )
                    i = end + 1
                    continue

        if char in ("*", "_"):
            double = char * 2
            if text.startswith(double, i):
                close = _find_closing_delimiter(text, i + 2, double)
                if close > i + 2:
                    out.append(
                        f"<strong>{inline_markdown(text[i + 2:close])}</strong>"
                    )
                    i = close + 2
                    continue

            if char == "_":
                prev_is_word = i > 0 and text[i - 1].isalnum()
                next_is_word = i + 1 < length and text[i + 1].isalnum()
                if prev_is_word or next_is_word:
                    out.append(char)
                    i += 1
                    continue
            close = _find_closing_delimiter(text, i + 1, char)
            if close > i + 1:
                out.append(f"<em>{inline_markdown(text[i + 1:close])}</em>")
                i = close + 1
                continue

        out.append(_escape_text(char))
        i += 1
    return "".join(out)


def _split_table_row(line: str) -> list[str]:
    stripped = line.strip()
    if stripped.startswith("|"):
        stripped = stripped[1:]
    if stripped.endswith("|") and not stripped.endswith("\\|"):
        stripped = stripped[:-1]

    cells: list[str] = []
    buf: list[str] = []
    i = 0
    while i < len(stripped):
        if stripped[i] == "\\" and i + 1 < len(stripped) and stripped[i + 1] == "|":
            buf.append("|")
            i += 2
        elif stripped[i] == "|":
            cells.append("".join(buf).strip())
            buf = []
            i += 1
        else:
            buf.append(stripped[i])
            i += 1
    cells.append("".join(buf).strip())
    return cells


def _is_table_separator(line: str) -> bool:
    if "|" not in line:
        return False
    cells = _split_table_row(line)
    return bool(cells) and all(re.fullmatch(r":?-+:?", cell) for cell in cells)


def _table_alignments(line: str) -> list[str | None]:
    alignments: list[str | None] = []
    for cell in _split_table_row(line):
        if cell.startswith(":") and cell.endswith(":"):
            alignments.append("center")
        elif cell.endswith(":"):
            alignments.append("right")
        elif cell.startswith(":"):
            alignments.append("left")
        else:
            alignments.append(None)
    return alignments


def _render_table(header: list[str], aligns: list[str | None], rows: list[list[str]]) -> str:
    def cell_attr(index: int) -> str:
        if index < len(aligns) and aligns[index]:
            return f' style="text-align: {aligns[index]}"'
        return ""

    parts = ['<table border="1" cellspacing="0" cellpadding="4">', "<thead><tr>"]
    for index, cell in enumerate(header):
        parts.append(f"<th{cell_attr(index)}>{inline_markdown(cell)}</th>")
    parts.append("</tr></thead>")
    if rows:
        parts.append("<tbody>")
        width = len(header)
        for row in rows:
            padded = (row + [""] * width)[:width]
            parts.append("<tr>")
            for index, cell in enumerate(padded):
                parts.append(f"<td{cell_attr(index)}>{inline_markdown(cell)}</td>")
            parts.append("</tr>")
        parts.append("</tbody>")
    parts.append("</table>")
    return "".join(parts)


def _list_match(line: str) -> re.Match[str] | None:
    return _LIST_RE.match(line)


def _is_ordered(match: re.Match[str]) -> bool:
    return match.group(2)[0].isdigit()


def _is_block_start(lines: list[str], index: int) -> bool:
    line = lines[index]
    stripped = line.strip()
    if not stripped:
        return True
    if _FENCE_RE.match(line):
        return True
    if _HEADING_RE.match(line):
        return True
    if _HR_RE.match(line):
        return True
    if _BLOCKQUOTE_RE.match(line):
        return True
    if _list_match(line):
        return True
    if stripped.startswith("<!--"):
        return True
    if stripped.startswith("|") and index + 1 < len(lines) and _is_table_separator(lines[index + 1]):
        return True
    return False


def markdown_to_body(markdown_text: str) -> str:
    """Render a Markdown body to deterministic HTML."""
    lines = markdown_text.replace("\r\n", "\n").replace("\r", "\n").split("\n")
    blocks: list[str] = []
    i = 0
    while i < len(lines):
        line = lines[i]
        stripped = line.strip()
        if not stripped:
            i += 1
            continue

        fence_match = _FENCE_RE.match(line)
        if fence_match:
            marker = fence_match.group(1)
            info = fence_match.group(2).strip()
            close_re = re.compile(
                r"^ {0,3}" + re.escape(marker[0]) + "{" + str(len(marker)) + r",}\s*$"
            )
            code_lines: list[str] = []
            i += 1
            while i < len(lines) and not close_re.match(lines[i]):
                code_lines.append(lines[i])
                i += 1
            if i < len(lines):
                i += 1
            klass = ""
            if info:
                language = info.split()[0]
                if re.fullmatch(r"[A-Za-z0-9_+.-]+", language):
                    klass = f' class="language-{_escape_attr(language)}"'
            code = "\n".join(code_lines)
            blocks.append(f"<pre><code{klass}>{_escape_text(code)}</code></pre>")
            continue

        if stripped.startswith("<!--"):
            comment_lines = [line]
            while "-->" not in "\n".join(comment_lines) and i + 1 < len(lines):
                i += 1
                comment_lines.append(lines[i])
            blocks.append("\n".join(comment_lines))
            i += 1
            continue

        heading_match = _HEADING_RE.match(line)
        if heading_match:
            level = len(heading_match.group(1))
            content = inline_markdown(heading_match.group(2))
            blocks.append(f"<h{level}>{content}</h{level}>")
            i += 1
            continue

        if _HR_RE.match(line):
            blocks.append("<hr>")
            i += 1
            continue

        if stripped.startswith("|") and i + 1 < len(lines) and _is_table_separator(lines[i + 1]):
            header = _split_table_row(line)
            aligns = _table_alignments(lines[i + 1])
            i += 2
            rows: list[list[str]] = []
            while i < len(lines) and lines[i].strip().startswith("|"):
                rows.append(_split_table_row(lines[i]))
                i += 1
            blocks.append(_render_table(header, aligns, rows))
            continue

        if _BLOCKQUOTE_RE.match(line):
            quoted: list[str] = []
            while i < len(lines):
                match = _BLOCKQUOTE_RE.match(lines[i])
                if not match:
                    break
                quoted.append(match.group(1))
                i += 1
            inner = markdown_to_body("\n".join(quoted))
            blocks.append(f"<blockquote>\n{inner}\n</blockquote>")
            continue

        list_match = _list_match(line)
        if list_match:
            ordered = _is_ordered(list_match)
            tag = "ol" if ordered else "ul"
            items: list[str] = []
            while i < len(lines):
                match = _list_match(lines[i])
                if not match or _is_ordered(match) != ordered:
                    break
                item_parts = [match.group(3).strip()]
                i += 1
                while i < len(lines):
                    nxt = lines[i]
                    if not nxt.strip():
                        break
                    if _list_match(nxt):
                        break
                    if nxt.startswith((" ", "\t")):
                        item_parts.append(nxt.strip())
                        i += 1
                        continue
                    break
                items.append(" ".join(part for part in item_parts if part))
                if i < len(lines) and not lines[i].strip():
                    lookahead = i
                    while lookahead < len(lines) and not lines[lookahead].strip():
                        lookahead += 1
                    if lookahead < len(lines):
                        next_match = _list_match(lines[lookahead])
                        if next_match and _is_ordered(next_match) == ordered:
                            i = lookahead
                            continue
                    break
            rendered_items = "".join(f"<li>{inline_markdown(item)}</li>" for item in items)
            blocks.append(f"<{tag}>{rendered_items}</{tag}>")
            continue

        paragraph_lines = [stripped]
        i += 1
        while i < len(lines) and not _is_block_start(lines, i):
            paragraph_lines.append(lines[i].strip())
            i += 1
        paragraph = " ".join(part for part in paragraph_lines if part)
        blocks.append(f"<p>{inline_markdown(paragraph)}</p>")

    return "\n".join(blocks)


def markdown_to_html(markdown_text: str, title: str = "document") -> str:
    """Wrap rendered Markdown in a UTF-8 HTML document for LibreOffice."""
    body = markdown_to_body(markdown_text)
    return (
        "<!DOCTYPE html>\n"
        '<html lang="ru">\n'
        "<head>\n"
        '<meta charset="utf-8">\n'
        f"<title>{_escape_text(title)}</title>\n"
        "</head>\n"
        "<body>\n"
        f"{body}\n"
        "</body>\n"
        "</html>\n"
    )


def is_ole2_magic(prefix: bytes) -> bool:
    return prefix.startswith(OLE2_MAGIC)


def validate_doc(path: Path, *, check_file: bool = True) -> None:
    """Validate that path is an OLE2 Word 97-2003 compound document."""
    if not path.is_file():
        raise ValueError(f"{path}: converted document is missing")
    with path.open("rb") as handle:
        prefix = handle.read(len(OLE2_MAGIC))
    if not is_ole2_magic(prefix):
        raise ValueError(
            f"{path}: not an OLE2 compound document (magic {prefix.hex() or '<empty>'})"
        )
    if not check_file:
        return
    file_bin = shutil.which("file")
    if file_bin is None:
        return
    proc = subprocess.run(
        [file_bin, "-b", str(path)],
        capture_output=True,
        text=True,
        check=False,
    )
    description = proc.stdout.strip()
    if proc.returncode != 0 or DOC_SIGNATURE not in description:
        raise ValueError(
            f"{path}: file(1) did not report {DOC_SIGNATURE!r}: {description or proc.stderr.strip()}"
        )


def discover_pairs(docs_dir: Path) -> list[tuple[Path, Path]]:
    """Return sorted paired docs/*-rus.md and docs/*-rus.doc files."""
    pairs: list[tuple[Path, Path]] = []
    for source in sorted(docs_dir.glob("*-rus.md")):
        target = source.with_suffix(".doc")
        if target.is_file():
            pairs.append((source, target))
    return pairs


def resolve_pairs(docs_dir: Path, names: list[str]) -> list[tuple[Path, Path]]:
    """Resolve explicit base names, or discover all pairs when names is empty."""
    if not names:
        pairs = discover_pairs(docs_dir)
        if not pairs:
            raise ValueError(f"no paired *-rus.md/*-rus.doc files found in {docs_dir}")
        return pairs

    pairs: list[tuple[Path, Path]] = []
    seen: set[Path] = set()
    for raw_name in names:
        name = Path(raw_name).name
        if name.endswith(".md"):
            base = name[:-3]
        elif name.endswith(".doc"):
            base = name[:-4]
        else:
            base = name
        source = docs_dir / f"{base}.md"
        target = docs_dir / f"{base}.doc"
        if not source.is_file():
            raise ValueError(f"Markdown source not found: {source}")
        if not target.is_file():
            raise ValueError(f"paired target not found: {target}")
        if source in seen:
            continue
        seen.add(source)
        pairs.append((source, target))
    return pairs


def build_soffice_command(
    soffice: str, profile_dir: Path, out_dir: Path, html_path: Path
) -> list[str]:
    profile_uri = profile_dir.resolve().as_uri()
    return [
        soffice,
        "--headless",
        f"-env:UserInstallation={profile_uri}",
        "--convert-to",
        "doc:MS Word 97",
        "--outdir",
        str(out_dir),
        str(html_path),
    ]


def _atomic_replace(staged: Path, target: Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    mode = stat.S_IMODE(target.stat().st_mode) if target.exists() else 0o644
    fd, temp_name = tempfile.mkstemp(
        prefix=f".{target.name}.", suffix=".tmp", dir=str(target.parent)
    )
    temp_path = Path(temp_name)
    try:
        with os.fdopen(fd, "wb") as out_handle, staged.open("rb") as in_handle:
            shutil.copyfileobj(in_handle, out_handle)
            out_handle.flush()
            os.fsync(out_handle.fileno())
        os.chmod(temp_path, mode)
        os.replace(temp_path, target)
    except BaseException:
        try:
            temp_path.unlink()
        except FileNotFoundError:
            pass
        raise


def _convert_one(
    soffice: str,
    source: Path,
    work_dir: Path,
    staged_target: Path,
) -> None:
    profile_dir = work_dir / "profile"
    out_dir = work_dir / "out"
    profile_dir.mkdir(parents=True, exist_ok=True)
    out_dir.mkdir(parents=True, exist_ok=True)

    markdown_text = source.read_text(encoding="utf-8")
    html_path = work_dir / f"{source.stem}.html"
    html_path.write_text(
        markdown_to_html(markdown_text, title=source.stem), encoding="utf-8"
    )

    command = build_soffice_command(soffice, profile_dir, out_dir, html_path)
    proc = subprocess.run(command, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        detail = (proc.stderr or proc.stdout).strip() or "no diagnostic output"
        raise RuntimeError(
            f"LibreOffice conversion failed for {source} (exit {proc.returncode}): {detail}"
        )

    generated = out_dir / f"{source.stem}.doc"
    if not generated.is_file():
        outputs = ", ".join(sorted(p.name for p in out_dir.iterdir())) or "<none>"
        raise RuntimeError(
            f"LibreOffice did not produce {generated.name} for {source}; outdir contains: {outputs}"
        )
    validate_doc(generated)
    shutil.copyfile(generated, staged_target)


def regenerate(docs_dir: Path, pairs: list[tuple[Path, Path]], soffice: str) -> None:
    """Convert all pairs into staging first, then atomically replace targets."""
    with tempfile.TemporaryDirectory(prefix="regenerate-rus-docs-stage-") as stage_root_str, \
         tempfile.TemporaryDirectory(prefix="regenerate-rus-docs-work-") as work_root_str:
        stage_root = Path(stage_root_str)
        work_root = Path(work_root_str)

        staged: list[tuple[Path, Path]] = []
        total = len(pairs)
        for index, (source, target) in enumerate(pairs, start=1):
            print(f"[{index}/{total}] {source.name} -> {target}", flush=True)
            work_dir = work_root / f"{index:02d}-{source.stem}"
            work_dir.mkdir(parents=True, exist_ok=True)
            staged_target = stage_root / target.name
            _convert_one(soffice, source, work_dir, staged_target)
            staged.append((staged_target, target))

        for staged_target, target in staged:
            _atomic_replace(staged_target, target)
        print(f"regenerated {total} document(s) under {docs_dir}", flush=True)


def _run_self_test() -> None:
    sample = """# Заголовок

Абзац с **жирным**, *курсивом*, `код <x> & y` и [ссылкой](https://example.com/?a=1&b=2).

```cpp
if (a < b && c > d) { /* <tag> */ }
```

| Имя | Значение |
|---|---:|
| `<x>` | **40** |
| A \\| B | `a\\|b` |

- один
- два
  продолжение

1. первый
2. второй

> цитата с *курсивом*

---
<!-- architecture-facts:begin -->
"""
    rendered = markdown_to_html(sample, title="sample")
    if rendered != markdown_to_html(sample, title="sample"):
        raise AssertionError("Markdown rendering is not deterministic")
    expected_fragments = [
        "<h1>Заголовок</h1>",
        "<strong>жирным</strong>",
        "<em>курсивом</em>",
        "<code>код &lt;x&gt; &amp; y</code>",
        '<a href="https://example.com/?a=1&amp;b=2">ссылкой</a>',
        '<pre><code class="language-cpp">if (a &lt; b &amp;&amp; c &gt; d) { /* &lt;tag&gt; */ }</code></pre>',
        '<table border="1" cellspacing="0" cellpadding="4">',
        "<th>Имя</th>",
        '<th style="text-align: right">Значение</th>',
        "<td><code>&lt;x&gt;</code></td>",
        '<td style="text-align: right"><strong>40</strong></td>',
        "<td>A | B</td>",
        '<td style="text-align: right"><code>a|b</code></td>',
        "<ul><li>один</li><li>два продолжение</li></ul>",
        "<ol><li>первый</li><li>второй</li></ol>",
        "<blockquote>\n<p>цитата с <em>курсивом</em></p>\n</blockquote>",
        "<hr>",
        "<!-- architecture-facts:begin -->",
    ]
    for fragment in expected_fragments:
        if fragment not in rendered:
            raise AssertionError(f"expected fragment missing: {fragment}")

    if not is_ole2_magic(OLE2_MAGIC + b"rest"):
        raise AssertionError("OLE2 magic check rejected the canonical header")
    if is_ole2_magic(b"not-an-ole2-file"):
        raise AssertionError("OLE2 magic check accepted a non-OLE2 header")

    with tempfile.TemporaryDirectory(prefix="regenerate-rus-docs-selftest-") as tmp:
        tmp_path = Path(tmp)
        bad_doc = tmp_path / "bad.doc"
        bad_doc.write_bytes(b"not-ole2")
        try:
            validate_doc(bad_doc, check_file=False)
        except ValueError:
            pass
        else:
            raise AssertionError("validate_doc accepted a non-OLE2 file")

        docs_dir = tmp_path / "docs"
        docs_dir.mkdir()
        (docs_dir / "sample-rus.md").write_text("# Sample\n", encoding="utf-8")
        (docs_dir / "sample-rus.doc").write_bytes(OLE2_MAGIC)
        pairs = discover_pairs(docs_dir)
        if len(pairs) != 1 or pairs[0][0].name != "sample-rus.md" or pairs[0][1].name != "sample-rus.doc":
            raise AssertionError("pair discovery failed")
        explicit = resolve_pairs(docs_dir, ["sample-rus"])
        if explicit != pairs:
            raise AssertionError("explicit name resolution failed")

        # Missing LibreOffice fails before changing any target and names the
        # missing prerequisite. Use a temp docs directory and an explicit
        # failing lookup so the check never touches repository binaries.
        target = docs_dir / "sample-rus.doc"
        before = target.read_bytes()
        stderr = io.StringIO()
        with contextlib.redirect_stderr(stderr):
            exit_code = main([], docs_dir=docs_dir, which=lambda _name: None)
        if exit_code == 0:
            raise AssertionError("missing soffice did not fail")
        diagnostic = stderr.getvalue()
        if "LibreOffice" not in diagnostic or "no targets were modified" not in diagnostic:
            raise AssertionError(f"missing soffice diagnostic incomplete: {diagnostic!r}")
        if target.read_bytes() != before:
            raise AssertionError("missing soffice modified a target")

    command = build_soffice_command(
        "soffice",
        tmp_path / "profile",
        tmp_path / "out",
        tmp_path / "sample.html",
    )
    expected_args = [
        "--headless",
        f"-env:UserInstallation={(tmp_path / 'profile').resolve().as_uri()}",
        "--convert-to",
        "doc:MS Word 97",
        "--outdir",
        str(tmp_path / "out"),
        str(tmp_path / "sample.html"),
    ]
    if command[0] != "soffice" or command[1:] != expected_args:
        raise AssertionError(f"unexpected LibreOffice command: {command!r}")
    print("self-test passed")


def main(
    argv: list[str] | None = None,
    *,
    docs_dir: Path | None = None,
    which=shutil.which,
) -> int:
    parser = argparse.ArgumentParser(
        prog="regenerate-rus-docs.py",
        description=(
            "Regenerate Word 97-2003 docs/*-rus.doc exports from paired "
            "docs/*-rus.md Markdown sources. These binaries are manual "
            "release-checklist artifacts, not regenerated by fast gates or CI."
        ),
        epilog=(
            "Manual release checklist: after changing docs/*-rus.md, run this "
            "helper and commit the paired docs/*-rus.doc outputs.\n"
            "Examples:\n"
            "  python3 scripts/regenerate-rus-docs.py\n"
            "  python3 scripts/regenerate-rus-docs.py time-base-rus\n"
            "  python3 scripts/regenerate-rus-docs.py --self-test"
        ),
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "names",
        nargs="*",
        metavar="NAME",
        help=(
            "base name(s) such as time-base-rus (default: all paired "
            "docs/*-rus.md and docs/*-rus.doc files)"
        ),
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="run converter/validation self-tests without invoking LibreOffice "
             "(registered in CTest as nexigen_regenerate_rus_docs_selftest)",
    )
    args = parser.parse_args(argv)

    if args.self_test:
        if args.names:
            parser.error("--self-test does not accept NAME arguments")
        try:
            _run_self_test()
        except Exception as exc:  # noqa: BLE001 - report any self-test failure
            print(f"self-test failed: {exc}", file=sys.stderr)
            return 1
        return 0

    target_docs_dir = DOCS_DIR if docs_dir is None else docs_dir
    soffice = which("soffice")
    if soffice is None:
        print(
            "error: 'soffice' (LibreOffice) not found in PATH; install LibreOffice "
            "before regenerating docs/*-rus.doc (no targets were modified)",
            file=sys.stderr,
        )
        return 1

    try:
        pairs = resolve_pairs(target_docs_dir, args.names)
        regenerate(target_docs_dir, pairs, soffice)
    except Exception as exc:  # noqa: BLE001 - concise CLI diagnostic
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
