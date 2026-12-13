#!/usr/bin/env python3
"""Check that the architecture documents state the ranks of `cmake/layering.tsv`.

`cmake/layering.tsv` is the authority: this gate verifies that every ranked
module appears exactly once in each listed document, with its real rank, in the
`R<n>` notation, and that the module map in `docs/architecture.md` places every
module under the subgraph whose label names its rank.

A rank row is `| R<n> | `module` | ...`, where the module cell is one backticked
name or a comma-separated list of backticked names. `nexigen::` is an optional
prefix and a name maps to a module by its leading segment (`hw::can` -> `hw`).
An `L<n>` cell is an error by itself: a second numbering is not allowed.

The mermaid check reads `subgraph <id>["ранг <n> · …"]` blocks and node labels
`["<module><br/>…"]`; `core` is the only node allowed to carry its rank in the
label (`core · ранг 0`), every other ranked node must sit in a `ранг <n>`
subgraph, and `tools/*` is skipped. An unparsable diagram fails instead of
passing.

Usage:
  check_architecture_docs.py [--root DIR] [--table PATH] [--docs PATH ...]
                             [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path
from typing import NamedTuple

DEFAULT_TABLE = "cmake/layering.tsv"
DEFAULT_DOCS = (
    "docs/architecture.md",
    "docs/project-brief.md",
    "docs/project-overview-rus.md",
)
DIAGRAM_DOC = "docs/architecture.md"
TABLE_HEADER = "# module\trank\tnote"

RANK_ROW = re.compile(r"^([RL])(\d+)$")
BACKTICK = re.compile(r"^`([^`]+)`$")
MERMAID_BLOCK = re.compile(r"```mermaid[ \t]*\n(.*?)```", re.S)
SUBGRAPH = re.compile(r'^subgraph\s+([A-Za-z0-9_]+)\s*\[\s*"ранг\s+(\d+)\s*·')
NODE = re.compile(r'^([A-Za-z0-9_]+)\s*\[\s*"([^"]*)"\s*\]')
LABEL_RANK = re.compile(r'^([A-Za-z0-9_:*/-]+)\s*·\s*ранг\s+(\d+)\b')


class RankRow(NamedTuple):
    line: int
    rank: int
    modules: list[str]


def parse_table(text: str) -> tuple[dict[str, int], list[str]]:
    ranks: dict[str, int] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == TABLE_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"layering:{number}: expected 3 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        module, rank_text, note = (cell.strip() for cell in cells)
        if not module or not rank_text or not note:
            errors.append(f"layering:{number}: module, rank and note are required")
            continue
        try:
            rank = int(rank_text)
        except ValueError:
            errors.append(f"layering:{number}: rank '{rank_text}' is not an integer")
            continue
        if rank < 0:
            errors.append(f"layering:{number}: rank '{rank}' is negative")
            continue
        if module in ranks:
            errors.append(f"layering:{number}: module '{module}' is declared twice")
            continue
        ranks[module] = rank
    if not header_seen:
        errors.append("layering: missing the '# module<TAB>rank<TAB>note' header")
    return ranks, errors


def module_key(name: str) -> str:
    """Map a documented module name to its row in `cmake/layering.tsv`."""
    name = name.strip()
    if name.startswith("nexigen::"):
        name = name[len("nexigen::"):]
    return name.split("::", 1)[0]


def parse_rank_rows(doc: str, text: str) -> tuple[list[RankRow], list[str]]:
    rows: list[RankRow] = []
    errors: list[str] = []
    for number, raw in enumerate(text.splitlines(), start=1):
        stripped = raw.strip()
        if not stripped.startswith("|"):
            continue
        cells = [cell.strip() for cell in stripped.strip("|").split("|")]
        if len(cells) < 2:
            continue
        match = RANK_ROW.match(cells[0])
        if match is None:
            continue
        letter, rank_text = match.group(1), match.group(2)
        if letter == "L":
            errors.append(
                f"{doc}:{number}: rank cell `{cells[0]}` uses the old level "
                f"numbering; the rank table is the only numbering (use `R<n>`)")
            continue
        modules: list[str] = []
        for token in cells[1].split(","):
            token = token.strip()
            backticked = BACKTICK.match(token)
            if backticked is None:
                modules = []
                break
            modules.append(backticked.group(1).strip())
        if not modules:
            errors.append(
                f"{doc}:{number}: expected a rank row of the form "
                f"'| R<n> | `module` |' or a comma-separated list of backticked "
                f"modules, got '{cells[1]}'")
            continue
        rows.append(RankRow(number, int(rank_text), modules))
    return rows, errors


def check_document(doc: str, text: str, ranks: dict[str, int]) -> list[str]:
    errors: list[str] = []
    rows, row_errors = parse_rank_rows(doc, text)
    errors.extend(row_errors)
    if not rows and not row_errors:
        errors.append(f"{doc}: no module rank rows found "
                      f"(expected '| R<n> | `module` |')")
    seen: dict[str, int] = {}
    for row in rows:
        for name in row.modules:
            module = module_key(name)
            if module not in ranks:
                errors.append(f"{doc}:{row.line}: module `{name}` is not in "
                              f"{DEFAULT_TABLE}")
                continue
            if module in seen:
                errors.append(f"{doc}:{row.line}: module `{module}` is already "
                              f"listed at line {seen[module]} (one row per module)")
                continue
            seen[module] = row.line
            if row.rank != ranks[module]:
                errors.append(f"{doc}:{row.line}: {module} is documented as "
                              f"R{row.rank}, but {DEFAULT_TABLE} says "
                              f"R{ranks[module]}")
    for module in sorted(ranks, key=lambda name: (ranks[name], name)):
        if module not in seen:
            errors.append(f"{doc}: missing module `{module}` "
                          f"(rank R{ranks[module]})")
    return errors


def check_diagram(doc: str, text: str, ranks: dict[str, int]) -> list[str]:
    errors: list[str] = []
    block: str | None = None
    start = 0
    for match in MERMAID_BLOCK.finditer(text):
        if "subgraph" in match.group(1) and "ранг" in match.group(1):
            block = match.group(1)
            start = match.start(1)
            break
    if block is None:
        return [f"{doc}: unparsable mermaid map; no "
                f"`subgraph <id>[\"ранг <n> · …\"]` labels found; expected the "
                f"shape `subgraph rank7[\"ранг 7 · …\"]` with node labels "
                f"`[\"<module><br/>…\"]`"]
    start_line = text[:start].count("\n") + 1
    current_id: str | None = None
    current_rank: int | None = None
    seen: dict[str, int] = {}
    parsed = 0
    for index, raw in enumerate(block.splitlines()):
        line_no = start_line + index
        line = raw.strip()
        if line == "" or line.startswith("%%"):
            continue
        subgraph = SUBGRAPH.match(line)
        if subgraph:
            current_id = subgraph.group(1)
            current_rank = int(subgraph.group(2))
            parsed += 1
            continue
        if line == "end":
            current_id = None
            current_rank = None
            continue
        if "subgraph" in line:
            errors.append(f"{doc}:{line_no}: unparsable subgraph; expected "
                          f"`subgraph <id>[\"ранг <n> · …\"]`")
            continue
        node = NODE.match(line)
        if node is None:
            continue
        label = node.group(2)
        if label.strip().startswith("tools"):
            continue
        ranked = LABEL_RANK.match(label)
        if ranked:
            name = ranked.group(1)
            label_rank = int(ranked.group(2))
            if module_key(name) != "core" or current_rank is not None:
                errors.append(f"{doc}:{line_no}: only the standalone `core` node "
                              f"may carry its rank in the label; `{name}` must "
                              f"sit in a `ранг <n>` subgraph")
                continue
            where = "standalone"
        else:
            name = label.split("<br/>", 1)[0].strip()
            if name == "":
                errors.append(f"{doc}:{line_no}: unparsable node label; "
                              f"expected `<module><br/>…`")
                continue
            if current_rank is None:
                errors.append(f"{doc}:{line_no}: node `{name}` is outside a "
                              f"`ранг <n>` subgraph")
                continue
            label_rank = current_rank
            where = f"in subgraph `{current_id}` (ранг {current_rank})"
        module = module_key(name)
        if module not in ranks:
            errors.append(f"{doc}:{line_no}: diagram lists `{name}`, which is "
                          f"not in {DEFAULT_TABLE}")
            continue
        if module in seen:
            errors.append(f"{doc}:{line_no}: diagram lists `{module}` twice "
                          f"(first at line {seen[module]})")
            continue
        seen[module] = line_no
        parsed += 1
        if label_rank != ranks[module]:
            errors.append(f"{doc}:{line_no}: `{module}` sits {where}, but "
                          f"{DEFAULT_TABLE} says R{ranks[module]}")
    if parsed == 0:
        errors.append(f"{doc}: the mermaid map is unparsable; expected "
                      f"`subgraph <id>[\"ранг <n> · …\"]` and "
                      f"`[\"<module><br/>…\"]` nodes")
    for module in sorted(ranks, key=lambda name: (ranks[name], name)):
        if module not in seen:
            errors.append(f"{doc}: diagram is missing module `{module}` "
                          f"(rank R{ranks[module]})")
    return errors


def relative_name(root: Path, path: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return str(path)


def run(root: Path, table_path: Path, doc_paths: list[Path]) -> int:
    if table_path.is_file():
        ranks, errors = parse_table(table_path.read_text(encoding="utf-8"))
    else:
        ranks, errors = {}, [f"architecture-docs: rank table not found: {table_path}"]
    checked = 0
    for path in doc_paths:
        name = relative_name(root, path)
        if not path.is_file():
            errors.append(f"{name}: document not found")
            continue
        text = path.read_text(encoding="utf-8")
        errors.extend(check_document(name, text, ranks))
        if name == DIAGRAM_DOC:
            errors.extend(check_diagram(name, text, ranks))
        checked += 1
    if errors:
        for message in errors:
            print(message)
        print(f"architecture-docs: {len(errors)} mismatch(es)")
        return 1
    print(f"architecture-docs: ok ({len(ranks)} modules x {checked} document(s) "
          f"and the diagram)")
    return 0


# Synthetic tree used by --self-test; it never reads the repository.
SELFTEST_RANKS = {
    "core": 0,
    "runtime": 1,
    "chrono": 2,
    "com": 2,
    "contracts": 3,
    "diagnostics": 3,
    "logging": 3,
    "metrics": 3,
    "tracing": 3,
    "recorder": 4,
    "phm": 4,
    "sm": 4,
    "app": 5,
    "synchro": 5,
    "exec": 6,
    "hw": 6,
    "hub": 7,
    "canopen": 7,
}


def _doc_text(ranks: dict[str, int]) -> str:
    groups: dict[int, list[str]] = {}
    for module, rank in ranks.items():
        groups.setdefault(rank, []).append(module)
    lines = ["# Document", "", "| Слой | Модули | Назначение |", "|---|---|---|"]
    for rank in sorted(groups):
        modules = ", ".join(f"`{module}`" for module in sorted(groups[rank]))
        lines.append(f"| R{rank} | {modules} | purpose |")
    return "\n".join(lines) + "\n"


def _diagram_text(ranks: dict[str, int],
                  placement: dict[str, int] | None = None) -> str:
    placement = placement or {}
    groups: dict[int, list[str]] = {}
    for module, rank in ranks.items():
        target = placement.get(module, rank)
        if target == 0:
            continue
        groups.setdefault(target, []).append(module)
    lines = ["```mermaid", "flowchart TB"]
    for rank in sorted(groups, reverse=True):
        lines.append(f'    subgraph rank{rank}["ранг {rank} · group"]')
        for module in sorted(groups[rank]):
            lines.append(f'        N_{module.upper()}["{module}<br/>purpose"]')
        lines.append("    end")
        lines.append("")
    lines.append('    CORE["core · ранг 0<br/>purpose"]')
    lines.append("```")
    return "\n".join(lines) + "\n"


def _selftest() -> int:
    ranks = dict(SELFTEST_RANKS)
    doc = _doc_text(ranks)
    diagram = _diagram_text(ranks)
    cases: list[tuple[str, bool]] = []

    def expect(name: str, errors: list[str], needle: str) -> None:
        cases.append((name, any(needle in error for error in errors)))

    cases.append(("passing document", not check_document("doc.md", doc, ranks)))
    cases.append(("passing diagram", not check_diagram("diagram.md", diagram, ranks)))

    wrong_rank = doc.replace("| R6 | `exec`, `hw` |", "| R3 | `exec`, `hw` |")
    expect("wrong rank", check_document("doc.md", wrong_rank, ranks),
           "exec is documented as R3")

    missing = _doc_text({m: r for m, r in ranks.items() if m != "runtime"})
    expect("missing module", check_document("doc.md", missing, ranks),
           "missing module `runtime`")

    duplicate = doc + "| R4 | `recorder` | again |\n"
    expect("duplicate row", check_document("doc.md", duplicate, ranks),
           "already listed")

    old_level = doc.replace("| R0 | `core` |", "| L0 | `core` |")
    expect("L<n> cell", check_document("doc.md", old_level, ranks),
           "rank table is the only numbering")

    misplaced = _diagram_text(ranks, {"exec": 5})
    expect("misplaced diagram node", check_diagram("diagram.md", misplaced, ranks),
           "`exec` sits in subgraph")

    ranked_label = diagram.replace('HUB["hub<br/>purpose"]',
                                   'HUB["hub · ранг 4<br/>purpose"]')
    expect("rank label outside core",
           check_diagram("diagram.md", ranked_label, ranks),
           "only the standalone `core` node")

    unparsable = ("```mermaid\nflowchart TB\n"
                  '    subgraph rank7["обсерватория"]\n'
                  '        HUB["hub<br/>purpose"]\n'
                  "    end\n```\n")
    expect("unparsable diagram", check_diagram("diagram.md", unparsable, ranks),
           "unparsable")

    failed = [name for name, ok in cases if not ok]
    for name, ok in cases:
        print(f"self-test: {'ok  ' if ok else 'FAIL'} {name}")
    if failed:
        print(f"self-test: {len(failed)} scenario(s) failed")
        return 1
    print(f"self-test: ok ({len(cases)} scenarios)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--table", default=DEFAULT_TABLE)
    parser.add_argument("--docs", nargs="+", default=list(DEFAULT_DOCS))
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return _selftest()
    root = Path(args.root).resolve()
    table = Path(args.table)
    if not table.is_absolute():
        table = root / table
    docs = []
    for doc in args.docs:
        path = Path(doc)
        if not path.is_absolute():
            path = root / path
        docs.append(path)
    return run(root, table, docs)


if __name__ == "__main__":
    sys.exit(main())
