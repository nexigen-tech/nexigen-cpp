#!/usr/bin/env bash
# Shared static quality-gate runner for .githooks/pre-commit and pre-push.
#
# Runs the same whole-tree checks CI runs, with no build step:
#   complexity (CCN <= 15 over include/ src/ tests/ tools/ benchmarks/)
#   naming (PascalCase types/enums/concepts)
#   result-value (no .value() on non-Result receivers)
#   JSON field vocabulary (single definition site in core)
#   safety traceability (mandate table stays complete)
#   module layering (rank table, foreign detail, shrink-only baseline)
#   layering review rules (no library entry point, no sibling daemon name, no bare detail)
#   architecture docs (module ranks, the diagram and active/archived change facts)
#   docs links (active docs + normative specs: links; prose paths and legacy tokens)
#   detail privacy (a public header does not include its module's detail/)
#   link graph (target map, include-versus-link, rank direction, unused links)
#   module namespace (a public header declares its names in its module namespace)
#   viewer duplication (a viewer does not re-fork a shared viewer file)
#   RTTI policy (production sources are free of RTTI constructs, ADR 0048)
#   JSON-free headers (listed headers never reach the nlohmann/json.hpp parser)
#
# Usage:
#   scripts/run-quality-gates.sh                 # whole tree, no formatting
#   scripts/run-quality-gates.sh --format-staged # also clang-format the index
#
# SKIP_QUALITY_GATES=1 bypasses every check (use for an emergency commit; the
# pre-push hook then runs the same gates against the whole tree again).
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

FORMAT_STAGED=0
if [ "${1:-}" = "--format-staged" ]; then
    FORMAT_STAGED=1
fi

if [ "${SKIP_QUALITY_GATES:-0}" = "1" ]; then
    echo "quality gates: skipped (SKIP_QUALITY_GATES=1)"
    exit 0
fi

die() {
    echo "quality gates: $*" >&2
    exit 1
}

command -v python3 >/dev/null 2>&1 || die "python3 not found"

if [ "$FORMAT_STAGED" -eq 1 ]; then
    command -v clang-format >/dev/null 2>&1 || die "clang-format not found"
    mapfile -t staged < <(git diff --cached --name-only --diff-filter=ACMRT \
        | grep -E '\.(cpp|hpp|cc|h)$' || true)
    if [ "${#staged[@]}" -gt 0 ]; then
        if ! clang-format --dry-run --Werror "${staged[@]}"; then
            printf 'quality gates: staged C++ files need formatting:\n' >&2
            printf '  clang-format -i %s\n' "${staged[@]}" >&2
            exit 1
        fi
    fi
fi

for gate in check_complexity check_naming check_result_value check_safety_traceability check_ratchet check_flake_policy check_traceability check_vocabulary check_build_budget check_definitions_support check_layering check_layering_review_rules check_architecture_docs check_docs_links check_detail_privacy check_link_graph check_json_free check_header_closure check_com_dependencies check_header_prints check_public_surface check_module_namespace check_viewer_duplication check_rtti_policy; do
    echo "quality gates: ${gate}"
    python3 "cmake/${gate}.py" || exit 1
done

echo "quality gates: json_free_cycles"
python3 cmake/json_free_candidates.py --cycles || exit 1

echo "quality gates: scenario_map"
python3 cmake/gen_scenario_map.py --check || exit 1

echo "quality gates: check_json_field_vocabulary"
python3 cmake/check_json_field_vocabulary.py --root . || exit 1

echo "quality gates: green"
