#!/usr/bin/env bash
# Compiles proto/*.proto into Nanopb C bindings for the firmware
# (include/pb/*.pb.{h,c}, committed - unlike the Python bindings, which are
# gitignored, these are checked in since there's no Python-equivalent build
# step in the PlatformIO build graph).
#
# Uses grpc_tools.protoc (already a dev dependency, see requirements-dev.txt)
# to produce a FileDescriptorSet, then PlatformIO's vendored
# nanopb_generator.py (pulled in by the Nanopb lib_dep, Phase 5) to turn that
# into C structs bounded by proto/*.options.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# Lives under lib/, not include/, so PlatformIO's library auto-discovery
# actually compiles the generated .pb.c files - a bare include/ directory is
# headers-only as far as the build graph is concerned (see docs/ARCHITECTURE.md).
OUT_DIR="$ROOT/lib/pb_generated"
NANOPB_GENERATOR="$ROOT/.pio/libdeps/esp32-s3/Nanopb/generator/nanopb_generator.py"

if [ ! -f "$NANOPB_GENERATOR" ]; then
  echo "error: $NANOPB_GENERATOR not found - run 'pio run -e esp32-s3' at least once" \
       "to let PlatformIO install the Nanopb library dependency first." >&2
  exit 1
fi

mkdir -p "$OUT_DIR"

# nanopb_generator only emits output for a FileDescriptorProto it considers a
# "primary request", not one present purely to satisfy another file's import -
# so gtfs-realtime.proto and nyct-subway.proto (which imports it) must be
# compiled in two SEPARATE invocations, not bundled into one descriptor set,
# or the generator silently skips gtfs-realtime.pb.{h,c} entirely.
generate_one() {
  local proto_file="$1"
  local descriptor
  descriptor="$(mktemp -t subway_display_proto.XXXXXX)"
  python3 -m grpc_tools.protoc -I "$ROOT/proto" --include_imports -o "$descriptor" "$proto_file"
  python3 "$NANOPB_GENERATOR" -I "$ROOT/proto" -D "$OUT_DIR" "$descriptor"
  rm -f "$descriptor"
}

generate_one "$ROOT/proto/gtfs-realtime.proto"
generate_one "$ROOT/proto/nyct-subway.proto"

echo "generated $OUT_DIR/gtfs-realtime.pb.{h,c} and $OUT_DIR/nyct-subway.pb.{h,c}"
