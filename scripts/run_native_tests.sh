#!/usr/bin/env bash
# `pio test -e native` builds and runs tests/native/*.cpp correctly, but
# PlatformIO's own result-summary table expects Unity-style test markers in
# stdout and doesn't understand doctest's output - it reports "0 test cases,
# SKIPPED" even when the binary ran and passed every assertion. This wrapper
# builds via `pio test` (so scons/link errors still surface normally) and then
# treats the compiled binary's own exit code as the source of truth.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

export PATH="$HOME/Library/Python/3.11/bin:$PATH"
pio test -e native

echo
echo "--- native test binary output (authoritative pass/fail) ---"
./.pio/build/native/program
