// Phase 5 firmware skeleton: proves the full toolchain (vendored HUB75 lib,
// custom board/partition table, pure-logic renderer) compiles and links for
// the real target. Wi-Fi, the GTFS client, the web server, and NVS-backed
// config all land in Phase 6 (src/net/, src/config/settings.cpp) - this main
// loop just renders a static demo frame so there's something to see on the
// panel the moment hardware arrives, before any of that exists.
#include <Arduino.h>

#include "display/hub75_driver.h"
#include "display/renderer.h"

using namespace display;

namespace {

Hub75Driver g_driver;

const LayoutRow kArrivalBoardRows[] = {
    {RowType::StationHeader, 0, 8, 0},
    {RowType::ArrivalLine, 8, 8, 0},
    {RowType::ArrivalLine, 16, 8, 1},
    {RowType::ArrivalLine, 24, 8, 2},
};
const Layout kArrivalBoard{kArrivalBoardRows, 4};

DisplayState demoState() {
  DisplayState state;
  state.has_station = true;
  strncpy(state.station_name, "FIRMWARE BRING-UP", sizeof(state.station_name) - 1);
  state.arrival_count = 1;
  strncpy(state.arrivals[0].route, "1", sizeof(state.arrivals[0].route) - 1);
  strncpy(state.arrivals[0].destination, "HARDWARE NOT YET CONNECTED", sizeof(state.arrivals[0].destination) - 1);
  state.arrivals[0].minutes = -1;
  return state;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  if (!g_driver.begin()) {
    Serial.println("FATAL: HUB75 panel init failed (DMA allocation?)");
  }
}

void loop() {
  static DisplayState state = demoState();
  static FrameBuffer fb;
  static uint32_t lastMs = 0;

  uint32_t now = millis();
  state.scroll_offset += (now - lastMs) * 0.02f;  // ~20px/s
  lastMs = now;

  renderFrame(fb, state, kArrivalBoard);
  g_driver.show(fb, 180);

  delay(16);
}
