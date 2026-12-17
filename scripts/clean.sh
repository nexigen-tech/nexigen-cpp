#!/usr/bin/env bash
# nexigen - reclaim disk space from stale build trees and stray root files.
#
# Usage:
#   scripts/clean.sh                       # dry run: report what would go
#   scripts/clean.sh --yes                 # actually delete
#   scripts/clean.sh --builds --older-than 14 --yes
#   scripts/clean.sh --keep build-cov-com  # protect one more tree
#   scripts/clean.sh --list                # size/age/keep table only
#
# Targets (default: all three):
#   --builds   build trees (build, build-*) at the repo root that are not kept
#   --gcov     stray *.gcov files in the repo root (gcov run from the wrong cwd)
#   --junk     known leftovers: tmp/, gen.out, opencode_report.html, pub.log,
#              and skills/ when it is empty
#
# Options:
#   --keep NAME      add NAME to the keep list (repeatable)
#   --older-than N   only delete build trees not modified for N days
#   --list           print the build-tree table and exit
#   --yes            delete (without it nothing is touched)
#   -h/--help
#
# Never touched: tracked files, html/, Testing/, graphify-out/, .git.
# Build trees are deleted only if untracked, directly under the repo root,
# and carrying a CMakeCache.txt. Deleted trees rebuild with scripts/build.sh.
#
# Exit: 0 ok; 2 usage/argument error.
set -u -o pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# Trees referenced by AGENTS.md, scripts/validate.sh, CI docs and docs/agents.
KEEP=(
    build build-verify build-tidy build-coverage build-sanitize
    build-asan-com build-release-com build-tsan-com
    build-verify-lto build-verify-clang build-viewers build-matrix
)

DO_BUILDS=0
DO_GCOV=0
DO_JUNK=0
LIST=0
YES=0
OLDER=0

usage() {
    sed -n '2,28p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --builds) DO_BUILDS=1; shift ;;
        --gcov) DO_GCOV=1; shift ;;
        --junk) DO_JUNK=1; shift ;;
        --keep) KEEP+=("${2:?--keep needs a value}"); shift 2 ;;
        --keep=*) KEEP+=("${1#*=}"); shift ;;
        --older-than) OLDER="${2:?--older-than needs a value}"; shift 2 ;;
        --older-than=*) OLDER="${1#*=}"; shift ;;
        --list) LIST=1; shift ;;
        --yes) YES=1; shift ;;
        -h|--help) usage ;;
        *) echo "unknown argument: $1 (see --help)" >&2; exit 2 ;;
    esac
done

case "$OLDER" in
    ''|*[!0-9]*) echo "--older-than must be a non-negative integer, got: $OLDER" >&2; exit 2 ;;
esac

if [ $((DO_BUILDS + DO_GCOV + DO_JUNK)) -eq 0 ]; then
    DO_BUILDS=1; DO_GCOV=1; DO_JUNK=1
fi

is_kept() {
    local n="$1" k
    for k in "${KEEP[@]}"; do
        [ "$k" = "$n" ] && return 0
    done
    return 1
}

size_kb() { du -sk -- "$1" 2>/dev/null | cut -f1; }

human() { # human <kb>
    awk -v k="$1" 'BEGIN {
        if (k >= 1048576) printf "%.1f GiB", k / 1048576;
        else if (k >= 1024) printf "%.1f MiB", k / 1024;
        else printf "%d KiB", k }'
}

age_days() { # age_days <path>: days since last modification
    local m
    m=$(stat -c %Y -- "$1")
    echo $(( ($(date +%s) - m) / 86400 ))
}

free_kb() { df -Pk "$ROOT" | awk 'NR==2 {print $4}'; }

FREED_KB=0
FREE_BEFORE=$(free_kb)

remove_path() { # remove_path <relative-path> <kb>
    local p="$1" kb="$2"
    if [ "$YES" -eq 1 ]; then
        rm -rf -- "${ROOT:?}/$p"
        echo "  removed  $p ($(human "$kb"))"
    else
        echo "  would remove  $p ($(human "$kb"))"
    fi
    FREED_KB=$((FREED_KB + kb))
}

clean_builds() {
    local d name kb age tracked kept_kb=0 n_del=0 n_keep=0 n_skip=0
    echo "== build trees =="
    for d in "$ROOT"/build "$ROOT"/build-*; do
        [ -d "$d" ] || continue
        name="$(basename "$d")"
        case "$name" in
            build|build-[A-Za-z0-9._-]*) ;;
            *) continue ;;
        esac
        kb=$(size_kb "$d")
        age=$(age_days "$d")
        if [ "$LIST" -eq 1 ]; then
            if is_kept "$name"; then
                printf '  %-26s %10s  %4sd  keep\n' "$name" "$(human "$kb")" "$age"
            else
                printf '  %-26s %10s  %4sd  stale\n' "$name" "$(human "$kb")" "$age"
            fi
            continue
        fi
        if is_kept "$name"; then
            n_keep=$((n_keep + 1)); kept_kb=$((kept_kb + kb))
            continue
        fi
        if [ ! -f "$d/CMakeCache.txt" ]; then
            echo "  skip     $name (no CMakeCache.txt, not a build tree)"
            n_skip=$((n_skip + 1)); continue
        fi
        tracked=$(git ls-files -- "$name" | head -1)
        if [ -n "$tracked" ]; then
            echo "  skip     $name (contains tracked files: $tracked)"
            n_skip=$((n_skip + 1)); continue
        fi
        if [ "$OLDER" -gt 0 ] && [ "$age" -lt "$OLDER" ]; then
            echo "  skip     $name (modified ${age}d ago, < ${OLDER}d)"
            n_skip=$((n_skip + 1)); continue
        fi
        if pgrep -f -- "$d/" >/dev/null 2>&1; then
            echo "  warn     $name has running processes (binaries stay until they exit)"
        fi
        remove_path "$name" "$kb"
        n_del=$((n_del + 1))
    done
    if [ "$LIST" -eq 0 ]; then
        echo "  -> $n_del tree(s) selected, $n_keep kept ($(human "$kept_kb")), $n_skip skipped"
    fi
}

clean_gcov() {
    local f kb n=0 total=0
    echo "== stray *.gcov in repo root =="
    for f in "$ROOT"/*.gcov; do
        [ -f "$f" ] || continue
        if [ -n "$(git ls-files -- "$(basename "$f")")" ]; then
            continue
        fi
        kb=$(size_kb "$f")
        total=$((total + kb)); n=$((n + 1))
        if [ "$YES" -eq 1 ]; then rm -f -- "$f"; fi
    done
    FREED_KB=$((FREED_KB + total))
    if [ "$YES" -eq 1 ]; then
        echo "  removed  $n file(s) ($(human "$total"))"
    else
        echo "  would remove  $n file(s) ($(human "$total"))"
    fi
}

clean_junk() {
    local p kb
    echo "== known leftovers =="
    for p in tmp gen.out opencode_report.html pub.log; do
        [ -e "$p" ] || continue
        if [ -n "$(git ls-files -- "$p" | head -1)" ]; then
            echo "  skip     $p (tracked)"
            continue
        fi
        kb=$(size_kb "$p")
        remove_path "$p" "$kb"
    done
    if [ -d skills ] && [ -z "$(ls -A skills)" ] && [ -z "$(git ls-files -- skills | head -1)" ]; then
        if [ "$YES" -eq 1 ]; then
            rmdir -- skills
            echo "  removed  skills (empty directory)"
        else
            echo "  would remove  skills (empty directory)"
        fi
    fi
}

if [ "$LIST" -eq 1 ]; then
    clean_builds
    exit 0
fi

[ "$DO_BUILDS" -eq 1 ] && clean_builds
[ "$DO_GCOV" -eq 1 ] && clean_gcov
[ "$DO_JUNK" -eq 1 ] && clean_junk

echo
if [ "$YES" -eq 1 ]; then
    echo "reclaimed ~$(human "$FREED_KB"); free space $(human "$FREE_BEFORE") -> $(human "$(free_kb)")"
else
    echo "dry run: would reclaim ~$(human "$FREED_KB") (pass --yes to delete)"
fi
