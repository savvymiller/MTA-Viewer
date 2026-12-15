// Glue: ties together net::mta_client (HTTPS fetch), net::gtfs_feeds (route
// -> feed mapping), gtfs::gtfs_parser (protobuf decode), config::station_db
// (destination name resolution), and gtfs::arrivals (filter/sort/countdown)
// into the single call net/webserver.cpp needs for GET /api/arrivals. The
// C++ sibling of simulator/sim_server.py's _fetch_arrivals(). ESP32-specific
// (PSRAM allocation) - never compiled into [env:native].
#pragma once

#include "gtfs/arrivals.h"

namespace gtfs_service {

struct ArrivalsResult {
  bool ok = false;
  char errorMessage[128] = "";
  gtfs::Arrival arrivals[3];
  int arrivalCount = 0;
};

// `direction` is 'B' (both), 'N', or 'S' - matches config::StationConfigEntry.
ArrivalsResult fetchArrivals(const char* complexId, const char* const* routes, int routeCount,
                             char direction, int limit);

}  // namespace gtfs_service
