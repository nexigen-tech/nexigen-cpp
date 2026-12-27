#!/usr/bin/env bash
# nexigen - reclaim disk space from stale build trees and stray root files.
#
# Usage:
#   scripts/clean.sh                       # dry run: report what would go
#   scripts/clean.sh --yes                 # delete all non-kept trees/junk
#   scripts/clean.sh --builds --older-than 14          # safe dry run
#   scripts/clean.sh --builds --older-than 14 --yes
#   scripts/clean.sh --only build-verify --yes   # explicit tree (bypasses KEEP)
#   scripts/clean.sh --keep build-cov-com  # protect one more tree
#   scripts/clean.sh --list                # size/age/keep table only
#
# Targets (default: all three; --only implies --builds alone):
#   --builds   build trees (build, build-*) at the repo root that are not kept
#   --gcov     stray *.gcov files in the repo root (gcov run from the wrong cwd)
#   --junk     known leftovers: tmp/, gen.out, opencode_report.html, pub.log,
#              and skills/ when it is empty
#
# Options:
#   --keep NAME      add NAME to the keep list (repeatable)
#   --only NAME      consider only this build tree; repeatable; bypasses KEEP
#   --older-than N   only delete build trees with no file modified for N days
#   --list           print the build-tree table and exit
#   --yes            delete (without it nothing is touched)
#   --force          delete even if a process references the tree (use with care)
#   -h/--help
#
# Never touched: tracked files, html/, Testing/, graphify-out/, .git.
# Build trees are deleted only if untracked, directly under the repo root,
# matching build/build-*, not a symlink, and carrying a CMakeCache.txt
# (build-matrix is a recognized container of per-cell trees).
# Canonical warm trees are kept; deleted trees need a fresh cmake configure
# (scripts/build.sh builds existing trees and does not configure new ones).
# build-coverage-com is disposable: validate.sh recreates it fresh each run.
#
# Exit: 0 ok; 1 deletion failed; 2 usage/argument error.
set -u -o pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

# Trees used by AGENTS.md, scripts/validate.sh, CI docs and docs/agents.
# build-coverage-com is intentionally absent: validate.sh does `rm -rf` on it
# before every coverage-com run, so it is never a warm tree.
KEEP=(
    build
    build-verify build-release build-asan build-tsan
    build-coverage build-sanitize build-tidy build-viewers
    build-verify-lto build-verify-clang
    build-asan-com build-release-com build-tsan-com
    build-matrix
)
ONLY=()
DO_BUILDS=0
DO_GCOV=0
DO_JUNK=0
LIST=0
YES=0
FORCE=0
OLDER=0
REMOVE_FAILED=0

usage() {
    sed -n '2,36p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    exit 0
}

die() {
    echo "clean.sh: $*" >&2
    exit 2
}

is_build_name() {
    case "$1" in
        build|build-[A-Za-z0-9._-]*) return 0 ;;
        *) return 1 ;;
    esac
}

add_keep() {
    case "$1" in
        ''|*/*|.|..) die "--keep needs a plain build directory name, got: $1" ;;
    esac
    KEEP+=("$1")
}

add_only() {
    case "$1" in
        ''|*/*|.|..) die "--only needs a plain build directory name, got: $1" ;;
    esac
    is_build_name "$1" || die "--only must name build or build-*, got: $1"
    ONLY+=("$1")
}

while [ $# -gt 0 ]; do
    case "$1" in
        --builds) DO_BUILDS=1; shift ;;
        --gcov) DO_GCOV=1; shift ;;
        --junk) DO_JUNK=1; shift ;;
        --keep) add_keep "${2:?--keep needs a value}"; shift 2 ;;
        --keep=*) add_keep "${1#*=}"; shift ;;
        --only) add_only "${2:?--only needs a value}"; shift 2 ;;
        --only=*) add_only "${1#*=}"; shift ;;
        --older-than) OLDER="${2:?--older-than needs a value}"; shift 2 ;;
        --older-than=*) OLDER="${1#*=}"; shift ;;
        --list) LIST=1; shift ;;
        --yes) YES=1; shift ;;
        --force) FORCE=1; shift ;;
        -h|--help) usage ;;
        *) echo "unknown argument: $1 (see --help)" >&2; exit 2 ;;
    esac
done

case "$OLDER" in
    ''|*[!0-9]*) echo "--older-than must be a non-negative integer, got: $OLDER" >&2; exit 2 ;;
esac

if [ "${#ONLY[@]}" -gt 0 ] && [ $((DO_BUILDS + DO_GCOV + DO_JUNK)) -eq 0 ]; then
    DO_BUILDS=1
elif [ $((DO_BUILDS + DO_GCOV + DO_JUNK)) -eq 0 ]; then
    DO_BUILDS=1; DO_GCOV=1; DO_JUNK=1
fi
if [ "${#ONLY[@]}" -gt 0 ]; then
    DO_BUILDS=1
fi

# This script, its parent shell and the tool runner are allowed to mention
# build-tree names on their command lines (for example via --only NAME).
ANCESTORS=" $$ "
SCRIPT_PID=$$
_anc="${PPID:-0}"
while [ -n "${_anc:-}" ] && [ "$_anc" -gt 1 ] 2>/dev/null; do
    case " $ANCESTORS " in
        *" $_anc "*) break ;;
    esac
    ANCESTORS+="$_anc "
    _anc=$(awk '/^PPid:/ { print $2 }' "/proc/$_anc/status" 2>/dev/null || true)
    [ -n "$_anc" ] || break
done
unset _anc

is_kept() {
    local n="$1" k
    for k in "${KEEP[@]}"; do
        [ "$k" = "$n" ] && return 0
    done
    return 1
}

is_only() {
    local n="$1" k
    for k in "${ONLY[@]}"; do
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

# Newest regular file mtime, not just the top directory mtime: object files
# live in nested directories and do not bump the tree root.
latest_mtime() {
    local dir="$1" latest
    latest=$(find "$dir" -type f -printf '%T@\n' 2>/dev/null \
        | awk 'BEGIN { m = 0 } { if ($1 + 0 > m) m = $1 + 0 } END { printf "%d", m }')
    case "$latest" in
        ''|0) stat -c %Y -- "$dir" 2>/dev/null || echo 0 ;;
        *) printf '%s\n' "$latest" ;;
    esac
}

age_days() {
    local dir="$1" latest days
    latest=$(latest_mtime "$dir")
    days=$(( ($(date +%s) - latest) / 86400 ))
    [ "$days" -ge 0 ] || days=0
    echo "$days"
}

# True when pid is this script or one of its children (command-substitution
# subshells inherit the script's command line and must not flag themselves).
is_own_pid() {
    local p="$1" pp
    while [ -n "$p" ] && [ "$p" -gt 1 ] 2>/dev/null; do
        [ "$p" = "$SCRIPT_PID" ] && return 0
        [ -d "/proc/$p" ] || return 0 # vanished between pgrep/find and check
        [ -r "/proc/$p/status" ] || return 1
        pp=$(awk '/^PPid:/ { print $2 }' "/proc/$p/status" 2>/dev/null || true)
        [ -n "$pp" ] && [ "$pp" != "$p" ] || return 1
        p="$pp"
    done
    return 1
}

# Print the pid of a process that references the tree, or return 1.
tree_in_use() {
    local dir="$1" name="$2" pid link target self_pid="${BASHPID:-$$}" cwd command_line
    for pid in $(pgrep -f -- "(^|[[:space:]])(\./)?${name}(/|[[:space:]]|$)|${dir}(/|[[:space:]]|$)" 2>/dev/null || true); do
        [ "$pid" = "$self_pid" ] && continue
        is_own_pid "$pid" && continue
        case " $ANCESTORS " in
            *" $pid "*) continue ;;
        esac
        cwd=$(readlink "/proc/$pid/cwd" 2>/dev/null || true)
        case "$cwd" in
            "$ROOT"|"$ROOT"/*) ;;
            *)
                command_line=$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null || true)
                case " $command_line " in
                    *" $dir "*) ;;
                    *" $dir/"*) ;;
                    *) continue ;;
                esac
                ;;
        esac
        printf '%s\n' "$pid"
        return 0
    done
    while IFS=$'\t' read -r link target; do
        case "$target" in
            "$dir"|"$dir"/*) ;;
            *) continue ;;
        esac
        pid=${link#/proc/}
        pid=${pid%/cwd}
        [ "$pid" = "$self_pid" ] && continue
        is_own_pid "$pid" && continue
        case " $ANCESTORS " in
            *" $pid "*) continue ;;
        esac
        printf '%s\n' "$pid"
        return 0
    done < <(find /proc/[0-9]*/cwd -maxdepth 0 -printf '%p\t%l\n' 2>/dev/null)
    return 1
}

FREED_KB=0
FREE_BEFORE=$(df -Pk "$ROOT" | awk 'NR==2 { print $4 }')

remove_path() { # remove_path <relative-path> <kb>
    local p="$1" kb="$2"
    if [ "$YES" -eq 1 ]; then
        if rm -rf -- "${ROOT:?}/$p"; then
            echo "  removed  $p ($(human "$kb"))"
        else
            echo "  ERROR    could not remove $p" >&2
            REMOVE_FAILED=1
        fi
    else
        echo "  would remove  $p ($(human "$kb"))"
    fi
    FREED_KB=$((FREED_KB + kb))
}

is_build_tree_dir() {
    local dir="$1" name="$2"
    [ -f "$dir/CMakeCache.txt" ] && return 0
    # build-matrix is a container of per-cell build trees, not a CMake tree
    # itself; it is a valid build tree for listing/--only cleanup.
    [ "$name" = "build-matrix" ] && return 0
    return 1
}

clean_builds() {
    local d name kb age kept kept_kb=0 n_del=0 n_keep=0 n_skip=0
    local tracked in_use_pid
    echo "== build trees =="
    for d in "$ROOT"/build "$ROOT"/build-*; do
        [ -e "$d" ] || [ -L "$d" ] || continue
        name="$(basename -- "$d")"
        is_build_name "$name" || continue
        if [ "${#ONLY[@]}" -gt 0 ] && ! is_only "$name"; then
            continue
        fi
        if [ -L "$d" ]; then
            if [ "$LIST" -eq 0 ]; then
                echo "  skip     $name (symlink, not a build tree)"
            fi
            n_skip=$((n_skip + 1))
            continue
        fi
        [ -d "$d" ] || continue
        kept=0
        if is_kept "$name"; then
            kept=1
        fi
        if [ "${#ONLY[@]}" -gt 0 ] && is_only "$name"; then
            kept=0 # explicit --only overrides the keep list
        fi
        if [ "$LIST" -eq 1 ]; then
            if [ "$kept" -eq 0 ] && ! is_build_tree_dir "$d" "$name"; then
                continue
            fi
            kb=$(size_kb "$d")
            age=$(age_days "$d")
            if [ "$kept" -eq 1 ]; then
                printf '  %-26s %10s  %4sd  keep\n' "$name" "$(human "$kb")" "$age"
            else
                printf '  %-26s %10s  %4sd  stale\n' "$name" "$(human "$kb")" "$age"
            fi
            continue
        fi
        if [ "$kept" -eq 1 ]; then
            kb=$(size_kb "$d")
            n_keep=$((n_keep + 1))
            kept_kb=$((kept_kb + kb))
            continue
        fi
        if ! is_build_tree_dir "$d" "$name"; then
            echo "  skip     $name (no CMakeCache.txt, not a build tree)"
            n_skip=$((n_skip + 1))
            continue
        fi
        kb=$(size_kb "$d")
        tracked=$(git ls-files -- "$name" | head -n 1)
        if [ -n "$tracked" ]; then
            echo "  skip     $name (contains tracked files: $tracked)"
            n_skip=$((n_skip + 1))
            continue
        fi
        if [ "$OLDER" -gt 0 ]; then
            age=$(age_days "$d")
            if [ "$age" -lt "$OLDER" ]; then
                echo "  skip     $name (last modified ${age}d ago, < ${OLDER}d)"
                n_skip=$((n_skip + 1))
                continue
            fi
        fi
        in_use_pid=""
        if in_use_pid=$(tree_in_use "$d" "$name"); then
            :
        else
            in_use_pid=""
        fi
        if [ -n "$in_use_pid" ] && [ "$FORCE" -eq 0 ]; then
            echo "  skip     $name (in use by pid $in_use_pid; stop it or pass --force)"
            n_skip=$((n_skip + 1))
            continue
        fi
        if [ -n "$in_use_pid" ]; then
            echo "  warn     $name is in use by pid $in_use_pid (--force)"
        fi
        remove_path "$name" "$kb"
        n_del=$((n_del + 1))
    done
    if [ "$LIST" -eq 0 ]; then
        if [ "${#ONLY[@]}" -gt 0 ]; then
            echo "  -> $n_del selected by --only, $n_keep kept, $n_skip skipped"
        else
            echo "  -> $n_del tree(s) selected, $n_keep kept ($(human "$kept_kb")), $n_skip skipped"
        fi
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
        total=$((total + kb))
        n=$((n + 1))
        if [ "$YES" -eq 1 ]; then
            if rm -f -- "$f"; then
                : # removed silently like before; summary below reports the count
            else
                echo "  ERROR    could not remove $(basename "$f")" >&2
                REMOVE_FAILED=1
            fi
        fi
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
        if [ -n "$(git ls-files -- "$p" | head -n 1)" ]; then
            echo "  skip     $p (tracked)"
            continue
        fi
        kb=$(size_kb "$p")
        remove_path "$p" "$kb"
    done
    if [ -d skills ] && [ -z "$(ls -A skills)" ] && [ -z "$(git ls-files -- skills | head -n 1)" ]; then
        if [ "$YES" -eq 1 ]; then
            if rmdir -- skills; then
                echo "  removed  skills (empty directory)"
            else
                echo "  ERROR    could not remove skills" >&2
                REMOVE_FAILED=1
            fi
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
if [ "$REMOVE_FAILED" -ne 0 ]; then
    echo "clean.sh: one or more paths could not be removed" >&2
    exit 1
fi
if [ "$YES" -eq 1 ]; then
    echo "reclaimed ~$(human "$FREED_KB"); free space $(human "$FREE_BEFORE") -> $(human "$(df -Pk "$ROOT" | awk 'NR==2 { print $4 }')")"
else
    echo "dry run: would reclaim ~$(human "$FREED_KB") (pass --yes to delete)"
fi
