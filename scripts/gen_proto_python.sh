#!/usr/bin/env bash
# Compiles proto/*.proto into Python bindings for the local simulator / dev tooling.
# Output is gitignored (simulator/_pb/) and regenerated on demand - never hand-edit it.
#
# Requires: pip install --user grpcio-tools  (see requirements-dev.txt)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$ROOT/simulator/_pb"

mkdir -p "$OUT_DIR"
touch "$OUT_DIR/__init__.py"

python3 -m grpc_tools.protoc \
  -I "$ROOT/proto" \
  --python_out="$OUT_DIR" \
  "$ROOT/proto/gtfs-realtime.proto" \
  "$ROOT/proto/nyct-subway.proto"

echo "generated $OUT_DIR/gtfs_realtime_pb2.py and $OUT_DIR/nyct_subway_pb2.py"
