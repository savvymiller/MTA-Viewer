// Pure-logic arrival filtering/sorting/countdown computation - the C++
// sibling of simulator/arrivals.py. No Arduino/ESP32 includes (see
// scripts/check_no_arduino_includes.sh), so it's host-testable.
//
// Destination names are expected to already be resolved by the caller (the
// Phase 6 gtfs_parser.cpp glue, which has access to the on-device
// stations.json via ArduinoJson) - this module only filters, sorts, and
// computes countdowns, to keep it simple and bounded-memory.
#pragma once

#include <stddef.h>

namespace gtfs {

constexpr size_t MAX_ROUTE_LEN = 8;
constexpr size_t MAX_DESTINATION_LEN = 64;
constexpr long MAX_PAST_SECONDS = 30;
constexpr long MAX_FUTURE_SECONDS = 2 * 60 * 60;

struct RawEvent {
  char route[MAX_ROUTE_LEN] = "";
  char direction = '?';  // 'N', 'S', or '?'
  long arrival_epoch = -1;
  long departure_epoch = -1;
  char destination[MAX_DESTINATION_LEN] = "";
};

struct Arrival {
  char route[MAX_ROUTE_LEN] = "";
  char direction = '?';
  char destination[MAX_DESTINATION_LEN] = "";
  int minutes = 0;
  long arrival_epoch = 0;
};

const char* directionLabel(char direction);

// Filters `events` (routeFilter/directionFilter may be empty/'\0' to mean "no
// filter"), excludes predictions too far in the past/future, sorts the
// result chronologically, and writes up to `maxOutArrivals` entries into
// `outArrivals`. Returns the number of arrivals written.
int buildArrivals(const RawEvent* events, int eventCount,
                   const char* const* routeFilter, int routeFilterCount,
                   char directionFilter, long nowEpoch,
                   Arrival* outArrivals, int maxOutArrivals);

}  // namespace gtfs
