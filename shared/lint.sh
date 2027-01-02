#!/usr/bin/env bash
# Linters and static analysis for the whole repository, the same locally as in CI (.github/workflows/lint.yml).
#   shared/lint.sh            the fast checks: ruff, codespell, shellcheck, actionlint, changelogs
#   shared/lint.sh --tidy     clang-tidy and cppcheck on both engines (configures build-lint/ folders; slower)
#   shared/lint.sh --all      both
# The tools: pip install -r shared/lint-requirements.txt, and cppcheck from the system's packages (apt install
# cppcheck). Suppressions sit next to the code they excuse, with their reason.
set -euo pipefail
cd "$(dirname "$0")/.."

fast=1 tidy=0
case "${1:-}" in
  --tidy) fast=0 tidy=1 ;;
  --all) tidy=1 ;;
  "") ;;
  *) echo "usage: shared/lint.sh [--tidy|--all]" >&2; exit 2 ;;
esac

step() { printf '\n== %s\n' "$1"; }

if [ "$fast" = 1 ]; then
  step "ruff (ruff.toml)"
  ruff check .
  step "codespell (.codespellrc)"
  git ls-files -z | xargs -0 codespell
  step "shellcheck"
  git ls-files -z '*.sh' | xargs -0 shellcheck
  step "actionlint (with shellcheck on every run: step)"
  actionlint
  step "changelogs (every version has a section)"
  for plugin in limiter master-bus; do bash shared/release.sh notes "$plugin" > /dev/null; done
fi

if [ "$tidy" = 1 ]; then
  jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
  for engine in limiter/cpp master-bus/engine; do
    build="$engine/build-lint"
    cmake -S "$engine" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > /dev/null
    cmake --build "$build" > /dev/null  # generated headers (doctest main, fixtures) must exist
    step "clang-tidy (.clang-tidy): $engine"
    python3 -c 'import json, sys; print("\n".join(e["file"] for e in json.load(open(sys.argv[1]))
                if "/third_party/" not in e["file"]))' "$build/compile_commands.json" |
      xargs -P "$jobs" -I{} clang-tidy -p "$build" --quiet {}
    step "cppcheck: $engine"
    cppcheck --project="$build/compile_commands.json" --enable=warning,performance,portability --inline-suppr \
      --error-exitcode=1 --quiet -j "$jobs" -i "$engine/third_party" -i "$engine/build-lint"
  done
fi
echo
echo "lint: all clean"
