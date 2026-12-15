# Vendored Protocol Buffer Schemas

These files are copied verbatim (not hand-modified) and compiled by both the Python tooling
(`scripts/gen_proto_python.sh`) and the Nanopb firmware tooling (`scripts/gen_proto_cpp.sh`).

## `gtfs-realtime.proto`

- Source: https://raw.githubusercontent.com/google/transit/master/gtfs-realtime/proto/gtfs-realtime.proto
- Fetched: 2026-12-15
- License: Apache 2.0 (header preserved in the file)
- This is the standard GTFS-Realtime schema (`transit_realtime` package), not NYC-specific.

## `nyct-subway.proto`

- Source: https://raw.githubusercontent.com/jonthornton/MTAPI/master/mtaproto/nyct-subway.proto
- Fetched: 2026-12-15
- Cross-checked byte-for-byte (message/field definitions identical, only trailing
  `option go_package` differs) against an independent mirror at
  https://raw.githubusercontent.com/jprobinson/gtfs/master/nyct-subway.proto to increase
  confidence this is the stable, unmodified MTA schema rather than a fork with drift.
- MTA itself does not publish a single stable canonical URL for this file (it's distributed
  as part of a reference bundle from their developer resources page); vendoring from a
  well-established community mirror is standard practice for this feed, but **this schema
  should be re-fetched and diffed if GTFS-RT decoding ever starts failing** - MTA has
  changed this extension before.
- Extends `transit_realtime.FeedHeader`, `transit_realtime.TripDescriptor`, and
  `transit_realtime.TripUpdate.StopTimeUpdate` via protobuf `extend` (field number 1001 in
  each case) with NYCT-specific fields: train ID, assignment status, direction
  (`NyctTripDescriptor`), and scheduled/actual track (`NyctStopTimeUpdate`).

## Regenerating bindings

```sh
scripts/gen_proto_python.sh   # -> simulator/_pb/ (gitignored, regenerated)
scripts/gen_proto_cpp.sh      # -> include/pb/*.pb.{h,c} (committed, Phase 5+)
```
