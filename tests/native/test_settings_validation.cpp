#include "doctest.h"
#include "config/settings_validation.h"

#include <cstring>

using namespace config;

namespace {

// Fake station DB: complex "611" = Times Sq (many routes), "294" = 238 St (route 1 only).
bool fakeLookup(const char* complexId, char outRoutes[][8], int maxRoutes, int* outRouteCount) {
  if (strcmp(complexId, "611") == 0) {
    const char* routes[] = {"1", "2", "3", "7", "A", "C", "E", "N", "Q", "R", "W"};
    int n = sizeof(routes) / sizeof(routes[0]);
    *outRouteCount = n < maxRoutes ? n : maxRoutes;
    for (int i = 0; i < *outRouteCount; i++) strcpy(outRoutes[i], routes[i]);
    return true;
  }
  if (strcmp(complexId, "294") == 0) {
    strcpy(outRoutes[0], "1");
    *outRouteCount = 1;
    return true;
  }
  return false;
}

Config validConfig() {
  Config c;
  c.station_count = 1;
  strcpy(c.stations[0].complex_id, "611");
  c.stations[0].route_count = 3;
  strcpy(c.stations[0].routes[0], "1");
  strcpy(c.stations[0].routes[1], "2");
  strcpy(c.stations[0].routes[2], "3");
  c.stations[0].direction = 'B';
  return c;
}

}  // namespace

TEST_CASE("default-shaped valid config passes") {
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(validConfig(), fakeLookup, errors, sizeof(errors));
  CHECK(ok);
  CHECK(strlen(errors) == 0);
}

TEST_CASE("unknown station rejected") {
  Config c = validConfig();
  strcpy(c.stations[0].complex_id, "999");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "not a known station") != nullptr);
}

TEST_CASE("route not served by station rejected") {
  Config c = validConfig();
  strcpy(c.stations[0].complex_id, "294");
  c.stations[0].route_count = 1;
  strcpy(c.stations[0].routes[0], "Z");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "not served by this station") != nullptr);
}

TEST_CASE("invalid direction rejected") {
  Config c = validConfig();
  c.stations[0].direction = 'X';
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
}

TEST_CASE("brightness out of range rejected") {
  Config c = validConfig();
  c.brightness = 150;
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "brightness") != nullptr);
}

TEST_CASE("num_arrivals out of range rejected") {
  Config c = validConfig();
  c.num_arrivals = 4;
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
}

TEST_CASE("invalid display_mode rejected (status is not user-selectable)") {
  Config c = validConfig();
  strcpy(c.display_mode, "status");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
}

TEST_CASE("invalid destination_style rejected") {
  Config c = validConfig();
  strcpy(c.destination_style, "bogus");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "destination_style") != nullptr);
}

TEST_CASE("destination_style of 'direction' is accepted") {
  Config c = validConfig();
  strcpy(c.destination_style, "direction");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK(ok);
}

TEST_CASE("invalid text_color rejected") {
  Config c = validConfig();
  strcpy(c.text_color, "white");
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
}

TEST_CASE("night_dimming hour out of range rejected") {
  Config c = validConfig();
  c.night_dimming.start_hour = 24;
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "start_hour") != nullptr);
}

TEST_CASE("multiple errors are all reported, not just the first") {
  Config c = validConfig();
  c.brightness = 200;
  c.num_arrivals = 9;
  char errors[ERROR_BUFFER_SIZE];
  bool ok = validateConfig(c, fakeLookup, errors, sizeof(errors));
  CHECK_FALSE(ok);
  CHECK(strstr(errors, "brightness") != nullptr);
  CHECK(strstr(errors, "num_arrivals") != nullptr);
}
