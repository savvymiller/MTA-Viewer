// GTFS-Realtime protobuf decoding - the C++ sibling of simulator/gtfs_client.py
// (extract_stop_events). Built on Nanopb (portable C, no Arduino dependency),
// so this stays host-testable like the rest of the pure-logic modules even
// though it isn't pure in the strictest sense (it does real protobuf work).
//
// Known limitation: the NYCT extension fields (train_id, is_assigned) are
// NOT decoded here, unlike the Python side. Nanopb's extension mechanism
// requires wiring a pb_extension_t onto each individual sub-message instance
// before it's decoded, which doesn't compose cleanly with eagerly decoding a
// whole repeated array of entities in one pb_decode() call. Those fields are
// purely informational (never consumed by rendering or arrival filtering -
// direction comes from which stop_id suffix matched, not the NYCT direction
// enum), so this was a deliberate scope cut, not an oversight. Revisit if a
// future feature needs them.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace gtfs {

constexpr size_t STOP_ID_LEN = 8;
constexpr size_t ROUTE_ID_LEN = 8;
constexpr int MAX_DECODED_EVENTS = 64;

struct DecodedStopEvent {
  char route[ROUTE_ID_LEN] = "";
  char direction = '?';        // derived from the matched stop_id's N/S suffix
  long arrival_epoch = -1;     // -1 if not present in the feed
  long departure_epoch = -1;   // -1 if not present in the feed
  char destination_stop_id[STOP_ID_LEN] = "";  // last stop in the trip's
                                                // remaining stops - a raw stop
                                                // ID, not yet resolved to a
                                                // station name (that requires
                                                // the stations DB, which is
                                                // the caller's job)
};

// Size, in bytes, the caller must provide as `scratchBuffer` (big enough to
// hold one decoded transit_realtime_FeedMessage). Kept as a function rather
// than a compile-time constant so callers don't need gtfs-realtime.pb.h
// themselves just to size a buffer.
size_t decodedFeedMessageSize();

// Decodes a raw GTFS-Realtime FeedMessage from `data`/`len` using
// `scratchBuffer` (>= decodedFeedMessageSize() bytes, caller-owned - on the
// ESP32 this should be allocated from PSRAM; see src/net/mta_client.cpp) and
// extracts every StopTimeUpdate whose stop_id is in `targetStopIds`.
//
// Returns the number of events written to `outEvents` (bounded by
// `maxOutEvents`), or -1 if the buffer failed to decode as a valid
// FeedMessage. `outFeedTimestampEpoch` receives the feed header's own
// timestamp for staleness checks.
int decodeFeedAndExtractEvents(const uint8_t* data, size_t len,
                                void* scratchBuffer, size_t scratchBufferSize,
                                const char* const* targetStopIds, int targetStopIdCount,
                                DecodedStopEvent* outEvents, int maxOutEvents,
                                long* outFeedTimestampEpoch);

}  // namespace gtfs
