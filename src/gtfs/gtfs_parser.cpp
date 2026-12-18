#include "gtfs/gtfs_parser.h"

#include <pb_decode.h>
#include <string.h>

#include "gtfs-realtime.pb.h"

namespace gtfs {

size_t decodedFeedMessageSize() { return sizeof(transit_realtime_FeedMessage); }

namespace {

bool stopIdMatches(const char* stopId, const char* const* targetStopIds, int count) {
  for (int i = 0; i < count; i++) {
    if (strcmp(stopId, targetStopIds[i]) == 0) return true;
  }
  return false;
}

char directionFromStopId(const char* stopId) {
  size_t len = strlen(stopId);
  if (len == 0) return '?';
  char last = stopId[len - 1];
  return (last == 'N' || last == 'S') ? last : '?';
}

}  // namespace

int decodeFeedAndExtractEvents(const uint8_t* data, size_t len,
                                void* scratchBuffer, size_t scratchBufferSize,
                                const char* const* targetStopIds, int targetStopIdCount,
                                DecodedStopEvent* outEvents, int maxOutEvents,
                                long* outFeedTimestampEpoch) {
  if (scratchBufferSize < sizeof(transit_realtime_FeedMessage)) return -1;

  // This memset is NOT just defensive hygiene - it's load-bearing. Every
  // message in gtfs-realtime.proto declares an `extensions` range, so nanopb
  // generates a `pb_extension_t *extensions` member on every nested struct
  // (FeedMessage, FeedHeader, FeedEntity, TripUpdate, TripDescriptor,
  // StopTimeUpdate, ...). Plain pb_decode() (no PB_DECODE_NOINIT) resets most
  // fields cheaply via pb_field_set_to_default(), but for an EXTENSION-typed
  // field that function does `pb_extension_t *ext = *(pb_extension_t* const
  // *)field->pData; while (ext != NULL) { ... ext->type->decode ... }` - it
  // WALKS whatever pointer is already sitting in that struct member instead
  // of just nulling it. On reused, non-zeroed PSRAM (this buffer is
  // heap_caps_malloc'd, not calloc'd, and reused call to call) that pointer
  // is garbage, and dereferencing it is a wild-pointer crash
  // ("Guru Meditation Error ... LoadProhibited", confirmed on physical
  // hardware when a `memset`-less version of this function was tried).
  // Not something worth hand-nulling field by field across every nesting
  // level instead - see src/gtfs/arrivals_service.cpp's feed loop for the
  // actual fix to the watchdog-starvation issue this was blamed for.
  auto* msg = reinterpret_cast<transit_realtime_FeedMessage*>(scratchBuffer);
  memset(msg, 0, sizeof(transit_realtime_FeedMessage));

  pb_istream_t stream = pb_istream_from_buffer(data, len);
  if (!pb_decode(&stream, transit_realtime_FeedMessage_fields, msg)) {
    return -1;
  }

  if (outFeedTimestampEpoch) {
    *outFeedTimestampEpoch = msg->header.has_timestamp ? static_cast<long>(msg->header.timestamp) : 0;
  }

  int count = 0;
  for (pb_size_t i = 0; i < msg->entity_count && count < maxOutEvents; i++) {
    const auto& entity = msg->entity[i];
    if (!entity.has_trip_update) continue;
    const auto& tu = entity.trip_update;

    if (tu.trip.has_schedule_relationship &&
        tu.trip.schedule_relationship == transit_realtime_TripDescriptor_ScheduleRelationship_CANCELED) {
      continue;
    }
    if (tu.stop_time_update_count == 0) continue;

    const auto& lastStop = tu.stop_time_update[tu.stop_time_update_count - 1];
    const char* destinationStopId = lastStop.has_stop_id ? lastStop.stop_id : "";

    for (pb_size_t j = 0; j < tu.stop_time_update_count && count < maxOutEvents; j++) {
      const auto& stu = tu.stop_time_update[j];
      if (!stu.has_stop_id) continue;
      if (!stopIdMatches(stu.stop_id, targetStopIds, targetStopIdCount)) continue;
      if (stu.has_schedule_relationship &&
          stu.schedule_relationship == transit_realtime_TripUpdate_StopTimeUpdate_ScheduleRelationship_SKIPPED) {
        continue;
      }

      long arrival = (stu.has_arrival && stu.arrival.has_time) ? static_cast<long>(stu.arrival.time) : -1;
      long departure = (stu.has_departure && stu.departure.has_time) ? static_cast<long>(stu.departure.time) : -1;
      if (arrival < 0 && departure < 0) continue;  // no usable prediction at all

      DecodedStopEvent& out = outEvents[count];
      strncpy(out.route, tu.trip.has_route_id ? tu.trip.route_id : "", sizeof(out.route) - 1);
      out.route[sizeof(out.route) - 1] = '\0';
      out.direction = directionFromStopId(stu.stop_id);
      out.arrival_epoch = arrival;
      out.departure_epoch = departure;
      strncpy(out.destination_stop_id, destinationStopId, sizeof(out.destination_stop_id) - 1);
      out.destination_stop_id[sizeof(out.destination_stop_id) - 1] = '\0';
      count++;
    }
  }

  return count;
}

}  // namespace gtfs
