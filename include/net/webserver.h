// Glue: ESPAsyncWebServer routes mirroring docs/API.md exactly (the same
// contract simulator/sim_server.py implements), plus a minimal AP-mode Wi-Fi
// setup page. Arduino/ESP32-specific - never compiled into [env:native].
#pragma once

namespace net {

// Registers all routes and starts the server on port 80. Call once from
// setup(), after LittleFS, station_db, and settings are all initialized.
void beginWebServer();

// Set by the POST /api/restart handler; main.cpp's loop() checks this and
// calls ESP.restart() outside the request handler itself so the HTTP
// response has a chance to flush first.
bool restartRequested();

}  // namespace net
