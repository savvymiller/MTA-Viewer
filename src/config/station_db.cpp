#include "config/station_db.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include <string.h>

#include "config/psram_json_allocator.h"

namespace stations {

namespace {

// ~90KB of JSON; ArduinoJson v7's JsonDocument grows as needed and frees
// unused capacity after parsing, so no need to pre-size this precisely.
// Backed by PSRAM (config::PsramJsonAllocator), not internal SRAM - see
// include/config/psram_json_allocator.h for why that matters on real
// hardware (it doesn't on [env:native], which has no such constraint).
JsonDocument g_doc(config::PsramJsonAllocator::instance());
bool g_loaded = false;

JsonObject findStation(const char* complexId) {
  if (!g_loaded) return JsonObject();
  for (JsonObject station : g_doc["stations"].as<JsonArray>()) {
    if (strcmp(station["complex_id"], complexId) == 0) return station;
  }
  return JsonObject();
}

bool routeListContains(JsonArray routes, const char* route) {
  for (JsonVariant r : routes) {
    if (strcmp(r.as<const char*>(), route) == 0) return true;
  }
  return false;
}

bool anyRouteMatches(JsonArray stopRoutes, const char* const* wanted, int wantedCount) {
  for (int i = 0; i < wantedCount; i++) {
    if (routeListContains(stopRoutes, wanted[i])) return true;
  }
  return false;
}

}  // namespace

bool begin() {
  File f = LittleFS.open("/stations.json", "r");
  if (!f) {
    Serial.println("FATAL: /stations.json not found in LittleFS image");
    return false;
  }
  DeserializationError err = deserializeJson(g_doc, f);
  f.close();
  if (err) {
    Serial.printf("FATAL: /stations.json parse error: %s\n", err.c_str());
    return false;
  }
  g_loaded = true;
  return true;
}

JsonDocument& rawDocument() { return g_doc; }

bool lookupRoutes(const char* complexId, char outRoutes[][8], int maxRoutes, int* outRouteCount) {
  JsonObject station = findStation(complexId);
  if (station.isNull()) return false;

  *outRouteCount = 0;
  JsonArray routes = station["routes"];
  for (JsonVariant r : routes) {
    if (*outRouteCount >= maxRoutes) break;
    strncpy(outRoutes[*outRouteCount], r.as<const char*>(), 7);
    outRoutes[*outRouteCount][7] = '\0';
    (*outRouteCount)++;
  }
  return true;
}

const char* lookupStationName(const char* complexId) {
  JsonObject station = findStation(complexId);
  if (station.isNull()) return nullptr;
  return station["name"].as<const char*>();
}

const char* lookupStopName(const char* parentStopId) {
  if (!g_loaded) return "Unknown";
  JsonArray allStations = g_doc["stations"];
  for (JsonObject station : allStations) {
    JsonArray stops = station["stops"];
    for (JsonObject stop : stops) {
      if (strcmp(stop["parent_stop_id"], parentStopId) == 0) {
        return station["name"].as<const char*>();
      }
    }
  }
  return "Unknown";
}

const char* lookupStopBorough(const char* parentStopId) {
  if (!g_loaded) return "";
  JsonArray allStations = g_doc["stations"];
  for (JsonObject station : allStations) {
    JsonArray stops = station["stops"];
    for (JsonObject stop : stops) {
      if (strcmp(stop["parent_stop_id"], parentStopId) == 0) {
        const char* borough = station["borough"].as<const char*>();
        return borough ? borough : "";
      }
    }
  }
  return "";
}

int targetStopIds(const char* complexId, const char* const* routes, int routeCount,
                   char direction, char outStopIds[][gtfs::STOP_ID_LEN], int maxStopIds) {
  JsonObject station = findStation(complexId);
  if (station.isNull()) return 0;

  int count = 0;
  JsonArray stops = station["stops"];
  for (JsonObject stop : stops) {
    JsonArray stopRoutes = stop["routes"];
    if (!anyRouteMatches(stopRoutes, routes, routeCount)) continue;

    if ((direction == 'B' || direction == 'N') && !stop["north_stop_id"].isNull() && count < maxStopIds) {
      strncpy(outStopIds[count], stop["north_stop_id"].as<const char*>(), gtfs::STOP_ID_LEN - 1);
      outStopIds[count][gtfs::STOP_ID_LEN - 1] = '\0';
      count++;
    }
    if ((direction == 'B' || direction == 'S') && !stop["south_stop_id"].isNull() && count < maxStopIds) {
      strncpy(outStopIds[count], stop["south_stop_id"].as<const char*>(), gtfs::STOP_ID_LEN - 1);
      outStopIds[count][gtfs::STOP_ID_LEN - 1] = '\0';
      count++;
    }
  }
  return count;
}

}  // namespace stations
