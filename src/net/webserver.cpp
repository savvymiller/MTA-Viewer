#include "net/webserver.h"

#include <ArduinoJson.h>
#include <AsyncJson.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <WiFi.h>

#include <time.h>

#include "config/psram_json_allocator.h"
#include "config/settings.h"
#include "config/station_db.h"
#include "gtfs/arrivals_service.h"
#include "net/wifi_manager.h"

namespace net {

namespace {

AsyncWebServer g_server(80);
bool g_restartRequested = false;
long g_lastMtaUpdateEpoch = 0;  // 0 = never

String getParam(AsyncWebServerRequest* request, const char* name, const String& fallback) {
  if (!request->hasParam(name)) return fallback;
  return request->getParam(name)->value();
}

void configToJson(const config::Config& c, JsonObject out) {
  JsonArray stationsArr = out["stations"].to<JsonArray>();
  for (int i = 0; i < c.station_count; i++) {
    JsonObject s = stationsArr.add<JsonObject>();
    s["complex_id"] = c.stations[i].complex_id;
    JsonArray routesArr = s["routes"].to<JsonArray>();
    for (int r = 0; r < c.stations[i].route_count; r++) routesArr.add(c.stations[i].routes[r]);
    char dir[2] = {c.stations[i].direction, '\0'};
    s["direction"] = c.stations[i].direction == 'B' ? "both" : String(dir);
  }
  out["display_mode"] = c.display_mode;
  out["destination_style"] = c.destination_style;
  out["num_arrivals"] = c.num_arrivals;
  out["brightness"] = c.brightness;
  out["text_color"] = c.text_color;
  out["scroll_speed"] = c.scroll_speed;
  out["rotation_interval_sec"] = c.rotation_interval_sec;
  out["clock_enabled"] = c.clock_enabled;
  JsonObject night = out["night_dimming"].to<JsonObject>();
  night["enabled"] = c.night_dimming.enabled;
  night["start_hour"] = c.night_dimming.start_hour;
  night["end_hour"] = c.night_dimming.end_hour;
  night["dim_brightness"] = c.night_dimming.dim_brightness;
}

char parseDirection(const char* s) {
  if (strcmp(s, "N") == 0) return 'N';
  if (strcmp(s, "S") == 0) return 'S';
  return 'B';  // "both", or anything unrecognized - validated separately
}

// Merges `in` (a partial or full config object, as POSTed) onto `base`
// (normally config::currentConfig()) to produce a full candidate, mirroring
// simulator/config_schema.py's merge_with_defaults - fields absent from `in`
// keep their value from `base`.
config::Config jsonToConfig(JsonObjectConst in, const config::Config& base) {
  config::Config out = base;

  if (in["stations"].is<JsonArrayConst>()) {
    out.station_count = 0;
    for (JsonObjectConst s : in["stations"].as<JsonArrayConst>()) {
      if (out.station_count >= config::MAX_STATIONS) break;
      config::StationConfigEntry& entry = out.stations[out.station_count++];
      entry = config::StationConfigEntry();
      strncpy(entry.complex_id, s["complex_id"] | "", sizeof(entry.complex_id) - 1);
      entry.route_count = 0;
      if (s["routes"].is<JsonArrayConst>()) {
        for (JsonVariantConst r : s["routes"].as<JsonArrayConst>()) {
          if (entry.route_count >= config::MAX_ROUTES_PER_STATION) break;
          strncpy(entry.routes[entry.route_count++], r.as<const char*>(), 7);
        }
      }
      entry.direction = parseDirection(s["direction"] | "both");
    }
  }

  if (in["display_mode"].is<const char*>()) strncpy(out.display_mode, in["display_mode"], sizeof(out.display_mode) - 1);
  if (in["destination_style"].is<const char*>()) strncpy(out.destination_style, in["destination_style"], sizeof(out.destination_style) - 1);
  if (in["num_arrivals"].is<int>()) out.num_arrivals = in["num_arrivals"];
  if (in["brightness"].is<int>()) out.brightness = in["brightness"];
  if (in["text_color"].is<const char*>()) strncpy(out.text_color, in["text_color"], sizeof(out.text_color) - 1);
  if (in["scroll_speed"].is<int>()) out.scroll_speed = in["scroll_speed"];
  if (in["rotation_interval_sec"].is<int>()) out.rotation_interval_sec = in["rotation_interval_sec"];
  if (in["clock_enabled"].is<bool>()) out.clock_enabled = in["clock_enabled"];
  if (in["night_dimming"].is<JsonObjectConst>()) {
    JsonObjectConst nd = in["night_dimming"];
    if (nd["enabled"].is<bool>()) out.night_dimming.enabled = nd["enabled"];
    if (nd["start_hour"].is<int>()) out.night_dimming.start_hour = nd["start_hour"];
    if (nd["end_hour"].is<int>()) out.night_dimming.end_hour = nd["end_hour"];
    if (nd["dim_brightness"].is<int>()) out.night_dimming.dim_brightness = nd["dim_brightness"];
  }
  return out;
}

void handleGetConfig(AsyncWebServerRequest* request) {
  JsonDocument doc;
  configToJson(config::currentConfig(), doc.to<JsonObject>());
  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

void handleGetStations(AsyncWebServerRequest* request) {
  // Reads from station_db's already-parsed, PSRAM-resident document rather
  // than re-opening and re-parsing data/stations.json per request. The
  // original version here did both (re-parse the ~90KB file into a fresh
  // regular-heap JsonDocument AND build a full second copy for the filtered
  // response) and reliably crashed/rebooted the board on physical hardware -
  // internal SRAM is scarce once Wi-Fi is running. Still builds one filtered
  // output copy (unavoidable - the response only contains matching stations),
  // but that copy is PSRAM-backed too. See docs/ARCHITECTURE.md.
  String q = getParam(request, "q", "");
  q.toLowerCase();

  JsonDocument out(config::PsramJsonAllocator::instance());
  JsonArray outArr = out["stations"].to<JsonArray>();
  JsonArray allStations = stations::rawDocument()["stations"];
  for (JsonObject station : allStations) {
    if (q.isEmpty()) {
      outArr.add(station);
      continue;
    }
    String name = station["name"].as<const char*>();
    name.toLowerCase();
    if (name.indexOf(q) >= 0) outArr.add(station);
  }

  String body;
  serializeJson(out, body);
  request->send(200, "application/json", body);
}

void handleGetArrivals(AsyncWebServerRequest* request) {
  const config::Config& cfg = config::currentConfig();

  String complexId = getParam(request, "station", "");
  String routesCsv = getParam(request, "routes", "");
  String directionStr = getParam(request, "direction", "");
  int limit = getParam(request, "limit", String(cfg.num_arrivals)).toInt();

  const config::StationConfigEntry* configuredEntry = nullptr;
  for (int i = 0; i < cfg.station_count; i++) {
    if (complexId == cfg.stations[i].complex_id) configuredEntry = &cfg.stations[i];
  }
  if (complexId.isEmpty()) {
    if (cfg.station_count == 0) {
      request->send(400, "application/json", R"({"error":"no station specified and none configured"})");
      return;
    }
    configuredEntry = &cfg.stations[0];
    complexId = configuredEntry->complex_id;
  }

  const char* stationName = stations::lookupStationName(complexId.c_str());
  if (!stationName) {
    request->send(404, "application/json", R"({"error":"unknown station"})");
    return;
  }

  const char* routePtrs[config::MAX_ROUTES_PER_STATION];
  int routeCount = 0;
  char routeBuf[config::MAX_ROUTES_PER_STATION][8];
  if (!routesCsv.isEmpty()) {
    int start = 0;
    while (start < static_cast<int>(routesCsv.length()) && routeCount < config::MAX_ROUTES_PER_STATION) {
      int comma = routesCsv.indexOf(',', start);
      String tok = comma < 0 ? routesCsv.substring(start) : routesCsv.substring(start, comma);
      strncpy(routeBuf[routeCount], tok.c_str(), 7);
      routePtrs[routeCount] = routeBuf[routeCount];
      routeCount++;
      if (comma < 0) break;
      start = comma + 1;
    }
  } else if (configuredEntry) {
    for (int i = 0; i < configuredEntry->route_count; i++) routePtrs[routeCount++] = configuredEntry->routes[i];
  }

  char direction = directionStr.isEmpty() ? (configuredEntry ? configuredEntry->direction : 'B')
                                          : parseDirection(directionStr.c_str());

  auto result = gtfs_service::fetchArrivals(complexId.c_str(), routePtrs, routeCount, direction, limit);

  JsonDocument doc;
  if (!result.ok) {
    doc["source"] = "error";
    doc["station"].to<JsonObject>()["complex_id"] = complexId;
    doc["station"]["name"] = stationName;
    doc["arrivals"].to<JsonArray>();
    doc["error"] = result.errorMessage;
  } else {
    g_lastMtaUpdateEpoch = time(nullptr);
    doc["source"] = "live";
    doc["station"].to<JsonObject>()["complex_id"] = complexId;
    doc["station"]["name"] = stationName;
    JsonArray arr = doc["arrivals"].to<JsonArray>();
    for (int i = 0; i < result.arrivalCount; i++) {
      JsonObject a = arr.add<JsonObject>();
      a["route"] = result.arrivals[i].route;
      char dir[2] = {result.arrivals[i].direction, '\0'};
      a["direction"] = dir;
      // destination_style "direction" bakes the direction word into
      // destination (see src/gtfs/arrivals_service.cpp); direction_label is
      // blanked here so consumers that combine the two fields (the firmware
      // renderer, the website preview) don't show it twice.
      bool directionBakedIntoDestination = strcmp(config::currentConfig().destination_style, "direction") == 0;
      a["direction_label"] = directionBakedIntoDestination ? "" : gtfs::directionLabel(result.arrivals[i].direction);
      a["destination"] = result.arrivals[i].destination;
      a["minutes"] = result.arrivals[i].minutes;
      a["arrival_epoch"] = result.arrivals[i].arrival_epoch;
    }
    // Non-null when some (not all) feeds failed this cycle - source is still
    // "live" (we got real data for the routes whose feed succeeded), but
    // surfacing this means a partial failure is visible instead of just
    // silently missing routes with no explanation.
    doc["error"] = result.errorMessage[0] ? result.errorMessage : nullptr;
  }
  doc["generated_at"] = time(nullptr);

  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

void handleGetStatus(AsyncWebServerRequest* request) {
  JsonDocument doc;
  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["connected"] = isConnected();
  wifi["ssid"] = isConnected() ? WiFi.SSID() : String("");
  doc["ip"] = isConnected() ? WiFi.localIP().toString() : String("0.0.0.0");
  if (g_lastMtaUpdateEpoch > 0) {
    doc["last_mta_update"] = g_lastMtaUpdateEpoch;
  } else {
    doc["last_mta_update"] = nullptr;
  }
  doc["firmware_version"] = "0.6.0-dev";
  doc["uptime_sec"] = millis() / 1000;

  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

void registerApiRoutes() {
  g_server.on("/api/config", HTTP_GET, handleGetConfig);
  g_server.on("/api/stations", HTTP_GET, handleGetStations);
  g_server.on("/api/arrivals", HTTP_GET, handleGetArrivals);
  g_server.on("/api/status", HTTP_GET, handleGetStatus);

  g_server.on("/api/restart", HTTP_POST, [](AsyncWebServerRequest* request) {
    request->send(202, "application/json", R"({"restarting":true})");
    g_restartRequested = true;
  });

  auto* configHandler = new AsyncCallbackJsonWebHandler(
      "/api/config", [](AsyncWebServerRequest* request, JsonVariant& json) {
        config::Config candidate = jsonToConfig(json.as<JsonObjectConst>(), config::currentConfig());

        char errors[config::ERROR_BUFFER_SIZE];
        if (!config::applyConfig(candidate, errors, sizeof(errors))) {
          JsonDocument errDoc;
          errDoc["errors"].to<JsonArray>().add(errors);
          String body;
          serializeJson(errDoc, body);
          request->send(400, "application/json", body);
          return;
        }

        JsonDocument doc;
        configToJson(config::currentConfig(), doc.to<JsonObject>());
        String body;
        serializeJson(doc, body);
        request->send(200, "application/json", body);
      });
  g_server.addHandler(configHandler);
}

void registerWifiSetupRoutes() {
  g_server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (state() != WifiState::kApSetupMode) {
      // Not in setup mode: fall through to the real config site rather than
      // letting this handler's registration shadow serveStatic()'s "/".
      request->send(LittleFS, "/index.html", "text/html");
      return;
    }
    request->send(200, "text/html", R"HTML(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Subway Display Setup</title></head>
<body style="font-family:sans-serif;max-width:360px;margin:2rem auto;padding:0 1rem">
<h1>Wi-Fi Setup</h1>
<p>Connect this device to your Wi-Fi network.</p>
<form method="POST" action="/api/wifi">
<label>Network name (SSID)<br><input name="ssid" required style="width:100%"></label><br><br>
<label>Password<br><input name="password" type="password" style="width:100%"></label><br><br>
<button type="submit">Connect</button>
</form>
</body></html>)HTML");
  });

  g_server.on("/api/wifi", HTTP_POST, [](AsyncWebServerRequest* request) {
    if (!request->hasParam("ssid", true)) {
      request->send(400, "application/json", R"({"error":"ssid required"})");
      return;
    }
    String ssid = request->getParam("ssid", true)->value();
    String password = request->hasParam("password", true) ? request->getParam("password", true)->value() : "";
    request->send(200, "application/json", R"({"connecting":true})");
    saveCredentialsAndConnect(ssid.c_str(), password.c_str());
  });
}

}  // namespace

void beginWebServer() {
  registerApiRoutes();
  registerWifiSetupRoutes();
  g_server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
  g_server.begin();
}

bool restartRequested() { return g_restartRequested; }

}  // namespace net
