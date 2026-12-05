#!/usr/bin/env bash
# Install the repository git hooks (pre-commit, pre-push).
#
# The hooks live in .githooks/ and are enabled through the repo-local
# core.hooksPath setting, so no file is copied into .git/hooks and an update to
# a hook takes effect immediately. Idempotent.
set -eu

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

chmod +x .githooks/pre-commit .githooks/pre-push scripts/run-quality-gates.sh
git config core.hooksPath .githooks

missing=()
command -v python3 >/dev/null 2>&1 || missing+=("python3")
command -v clang-format >/dev/null 2>&1 || missing+=("clang-format")
command -v lizard >/dev/null 2>&1 || missing+=("lizard (pip install lizard)")

echo "git hooks installed: core.hooksPath=.githooks"
if [ "${#missing[@]}" -gt 0 ]; then
    echo "warning: missing tools:" >&2
    printf '  - %s\n' "${missing[@]}" >&2
    echo "the pre-commit hook will fail until they are installed" >&2
fi
