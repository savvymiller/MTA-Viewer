#!/usr/bin/env bash
# Lint: pure-logic modules (compiled into [env:native]) must never include
# Arduino/ESP32-specific headers - that's what keeps them host-testable.
# Run from repo root. Exits non-zero (and prints offenders) on violation.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

PURE_FILES=(
  "src/display/renderer.cpp"
  "include/display/renderer.h"
  "src/gtfs/arrivals.cpp"
  "include/gtfs/arrivals.h"
  "src/config/settings_validation.cpp"
  "include/config/settings_validation.h"
  "src/gtfs/gtfs_parser.cpp"
  "include/gtfs/gtfs_parser.h"
)

FORBIDDEN_PATTERN='^[[:space:]]*#include[[:space:]]*[<"](Arduino\.h|WiFi\.h|Preferences\.h|ESPAsyncWebServer\.h|FS\.h|LittleFS\.h)[>"]'

failed=0
for f in "${PURE_FILES[@]}"; do
  if [ ! -f "$f" ]; then
    echo "WARNING: $f does not exist (yet) - skipping"
    continue
  fi
  if grep -nE "$FORBIDDEN_PATTERN" "$f"; then
    echo "FAIL: $f includes an Arduino/ESP32 header - it must stay host-compilable"
    failed=1
  fi
done

if [ "$failed" -eq 0 ]; then
  echo "OK: no pure-logic module includes an Arduino/ESP32 header"
fi
exit $failed
