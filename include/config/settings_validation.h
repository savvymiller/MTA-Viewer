// Pure config validation logic - the C++ sibling of
// simulator/config_schema.py's validate_config(). No Arduino/ESP32 includes;
// NVS persistence is handled by the Phase 6 glue (src/config/settings.cpp).
#pragma once

#include <stddef.h>

namespace config {

constexpr int MAX_STATIONS = 8;
constexpr int MAX_ROUTES_PER_STATION = 16;
constexpr size_t ERROR_BUFFER_SIZE = 512;

struct StationConfigEntry {
  char complex_id[16] = "";
  char routes[MAX_ROUTES_PER_STATION][8] = {};
  int route_count = 0;
  char direction = 'B';  // 'B' (both), 'N', or 'S'
};

struct NightDimming {
  bool enabled = false;
  int start_hour = 23;
  int end_hour = 6;
  int dim_brightness = 20;
};

struct Config {
  StationConfigEntry stations[MAX_STATIONS];
  int station_count = 0;
  char display_mode[16] = "arrival_board";
  // What an arrival's destination text shows: "terminal" (actual terminal
  // station name, e.g. "Van Cortlandt Park-242 St") or "direction" (the
  // train's direction + terminal borough, e.g. "UPTOWN The Bronx") - some
  // users find the terminal name less useful than just knowing which way the
  // train is headed.
  char destination_style[16] = "terminal";
  int num_arrivals = 3;
  int brightness = 80;
  char text_color[8] = "#FFFFFF";
  int scroll_speed = 20;
  int rotation_interval_sec = 10;
  bool clock_enabled = true;
  NightDimming night_dimming;
};

// Looks up whether `complexId` is a known station and, if so, writes its
// supported route codes into `outRoutes`/`outRouteCount`. Implemented against
// the real on-device stations.json in Phase 6 glue; tests supply a fake.
using StationLookupFn = bool (*)(const char* complexId, char outRoutes[][8], int maxRoutes, int* outRouteCount);

// Validates `candidate`. Returns true iff valid. On failure, writes a
// semicolon-joined, human-readable list of problems into `errorsOut`
// (truncated to fit; always null-terminated).
bool validateConfig(const Config& candidate, StationLookupFn lookupStation, char* errorsOut, size_t errorsOutSize);

}  // namespace config
