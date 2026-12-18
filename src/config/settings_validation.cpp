#include "config/settings_validation.h"

#include <cstdio>
#include <cstring>

namespace config {

namespace {

class ErrorCollector {
 public:
  ErrorCollector(char* buf, size_t size) : buf_(buf), size_(size) { buf_[0] = '\0'; }

  void add(const char* msg) {
    any_ = true;
    size_t len = strlen(buf_);
    if (len > 0 && len + 2 < size_) {
      strcat(buf_, "; ");
      len += 2;
    }
    if (len < size_ - 1) {
      strncat(buf_, msg, size_ - len - 1);
    }
  }

  bool any() const { return any_; }

 private:
  char* buf_;
  size_t size_;
  bool any_ = false;
};

bool isHexColor(const char* s) {
  if (strlen(s) != 7 || s[0] != '#') return false;
  for (int i = 1; i < 7; i++) {
    char c = s[i];
    bool hex = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
    if (!hex) return false;
  }
  return true;
}

bool routeServedBy(char routes[][8], int routeCount, const char* route) {
  for (int i = 0; i < routeCount; i++) {
    if (strcmp(routes[i], route) == 0) return true;
  }
  return false;
}

void validateStation(const StationConfigEntry& entry, int index, StationLookupFn lookupStation, ErrorCollector& errors) {
  char knownRoutes[MAX_ROUTES_PER_STATION][8];
  int knownRouteCount = 0;
  if (!lookupStation(entry.complex_id, knownRoutes, MAX_ROUTES_PER_STATION, &knownRouteCount)) {
    char msg[64];
    snprintf(msg, sizeof(msg), "stations[%d].complex_id is not a known station", index);
    errors.add(msg);
    return;
  }

  if (entry.route_count == 0) {
    char msg[64];
    snprintf(msg, sizeof(msg), "stations[%d].routes must be non-empty", index);
    errors.add(msg);
  } else {
    for (int i = 0; i < entry.route_count; i++) {
      if (!routeServedBy(knownRoutes, knownRouteCount, entry.routes[i])) {
        char msg[96];
        snprintf(msg, sizeof(msg), "stations[%d].routes contains a route not served by this station", index);
        errors.add(msg);
        break;
      }
    }
  }

  if (entry.direction != 'B' && entry.direction != 'N' && entry.direction != 'S') {
    char msg[64];
    snprintf(msg, sizeof(msg), "stations[%d].direction must be B, N, or S", index);
    errors.add(msg);
  }
}

bool isValidDisplayMode(const char* mode) {
  return strcmp(mode, "arrival_board") == 0 || strcmp(mode, "single_train") == 0 || strcmp(mode, "clock") == 0;
}

bool isValidDestinationStyle(const char* style) {
  return strcmp(style, "terminal") == 0 || strcmp(style, "direction") == 0;
}

}  // namespace

bool validateConfig(const Config& c, StationLookupFn lookupStation, char* errorsOut, size_t errorsOutSize) {
  ErrorCollector errors(errorsOut, errorsOutSize);

  for (int i = 0; i < c.station_count; i++) {
    validateStation(c.stations[i], i, lookupStation, errors);
  }

  if (!isValidDisplayMode(c.display_mode)) errors.add("display_mode must be arrival_board, single_train, or clock");
  if (!isValidDestinationStyle(c.destination_style)) errors.add("destination_style must be terminal or direction");
  if (c.num_arrivals < 1 || c.num_arrivals > 3) errors.add("num_arrivals must be between 1 and 3");
  if (c.brightness < 0 || c.brightness > 100) errors.add("brightness must be between 0 and 100");
  if (!isHexColor(c.text_color)) errors.add("text_color must be a '#RRGGBB' hex string");
  if (c.scroll_speed < 0 || c.scroll_speed > 60) errors.add("scroll_speed must be between 0 and 60");
  if (c.rotation_interval_sec < 5 || c.rotation_interval_sec > 300) errors.add("rotation_interval_sec must be between 5 and 300");

  if (c.night_dimming.start_hour < 0 || c.night_dimming.start_hour > 23) errors.add("night_dimming.start_hour must be between 0 and 23");
  if (c.night_dimming.end_hour < 0 || c.night_dimming.end_hour > 23) errors.add("night_dimming.end_hour must be between 0 and 23");
  if (c.night_dimming.dim_brightness < 0 || c.night_dimming.dim_brightness > 100) errors.add("night_dimming.dim_brightness must be between 0 and 100");

  return !errors.any();
}

}  // namespace config
