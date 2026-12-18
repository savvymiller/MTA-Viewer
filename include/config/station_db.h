// Glue: loads data/stations.json (shipped in the LittleFS image, see
// docs/FLASHING.md) into memory once at boot and answers the lookups the
// rest of the firmware needs. Arduino/ESP32-specific (LittleFS, ArduinoJson) -
// never compiled into [env:native].
#pragma once

#include <ArduinoJson.h>
#include <stddef.h>

#include "config/settings_validation.h"
#include "gtfs/gtfs_parser.h"

namespace stations {

// Parses data/stations.json from LittleFS. Must be called after LittleFS is
// mounted. Returns false (logs via Serial) if the file is missing/corrupt -
// callers should treat that as a fatal boot error, same as a HUB75 init
// failure, since nothing useful can render without it.
bool begin();

// Matches config::StationLookupFn - usable directly as the lookup callback
// for config::validateConfig().
bool lookupRoutes(const char* complexId, char outRoutes[][8], int maxRoutes, int* outRouteCount);

// Station display name, or nullptr if complexId is unknown.
const char* lookupStationName(const char* complexId);

// The full parsed stations document (loaded once by begin(), resident in
// PSRAM for the rest of the firmware's uptime). GET /api/stations reads
// from this directly instead of re-opening and re-parsing data/stations.json
// per request - re-parsing the ~90KB file on every request (plus building a
// second full copy for the filtered response) is what caused a real
// out-of-memory crash-and-reboot on physical hardware, see
// docs/ARCHITECTURE.md.
JsonDocument& rawDocument();

// Station name for a single GTFS parent stop ID (used to resolve arrival
// destinations - a trip's terminal stop_id isn't necessarily the same
// "station" the user configured, e.g. a train terminating elsewhere).
// Returns "Unknown" (never nullptr) if the stop ID isn't in the DB, matching
// simulator/arrivals.py's _destination_name() fallback.
const char* lookupStopName(const char* parentStopId);

// Borough code ("M"/"Bx"/"Bk"/"Q"/"SI") of the station containing the given
// GTFS parent stop ID, or "" if the stop ID isn't in the DB / has no
// recorded borough. Used to resolve the "direction" destination_style
// (config::Config::destination_style) - see src/gtfs/arrivals_service.cpp.
const char* lookupStopBorough(const char* parentStopId);

// For the given complex + selected routes + direction, writes the matching
// direction-specific stop IDs (e.g. "127N") to query the live feed for, one
// per underlying GTFS parent stop that serves at least one selected route.
// Mirrors simulator/sim_server.py's _target_stop_ids().
int targetStopIds(const char* complexId, const char* const* routes, int routeCount,
                   char direction, char outStopIds[][gtfs::STOP_ID_LEN], int maxStopIds);

}  // namespace stations
