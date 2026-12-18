// Firmware entry point. Ties together the modules built across Phase 5/6:
// display rendering (display::), GTFS arrivals (gtfs::/gtfs_service::),
// device configuration (config::), and networking (net::).
//
// Network I/O (MTA feed fetches, which can take seconds over a slow Wi-Fi
// connection) runs on a dedicated FreeRTOS task pinned to core 0, separate
// from the render loop on core 1 - so a slow/stalled HTTPS request can never
// block frame rendering. The two communicate through a small mutex-protected
// cache rather than calling into each other directly.
#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <string.h>
#include <time.h>

#include "config/settings.h"
#include "config/station_db.h"
#include "display/hub75_driver.h"
#include "display/renderer.h"
#include "gtfs/arrivals_service.h"
#include "net/webserver.h"
#include "net/wifi_manager.h"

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

const LayoutRow kSingleTrainRows[] = {
    {RowType::SingleTrainHeader, 0, 16, 0},
    {RowType::SingleTrainCountdown, 16, 16, 0},
};
const Layout kSingleTrain{kSingleTrainRows, 2};

const LayoutRow kClockRows[] = {
    {RowType::ClockTime, 0, 16, 0},
    {RowType::ClockDate, 16, 8, 0},
    {RowType::NextTrainLine, 24, 8, 0},
};
const Layout kClock{kClockRows, 3};

const LayoutRow kStatusRows[] = {
    {RowType::StatusIconLine, 2, 8, 0},
    {RowType::StatusMessageLine, 13, 8, 0},
    {RowType::StatusSubmessageLine, 23, 8, 0},
};
const Layout kStatusLayout{kStatusRows, 3};

// --- Shared state between the network task and the render loop ---
SemaphoreHandle_t g_stateMutex;
// One slot PER CONFIGURED STATION, not a single shared "latest" value.
// Originally this was one shared g_latestArrivals/g_latestStationName pair,
// updated by whichever station networkTask happened to be fetching when it
// finished - but a single multi-route station fetch (several sequential
// HTTPS+TLS round trips) can easily take longer than a short
// rotation_interval_sec, so by the time a fetch completed, rotation could
// already have moved on to a DIFFERENT slot, and that slot would briefly
// render a different station's (or the clock's "next train" line's) stale
// data under its own name - looking like a station got skipped or the
// numbers were "weird". Each station now only ever shows its own
// last-known-good data, never another station's.
gtfs_service::ArrivalsResult g_arrivalsByStation[config::MAX_STATIONS];
char g_stationNameByStation[config::MAX_STATIONS][64] = {{0}};
bool g_haveArrivalsByStation[config::MAX_STATIONS] = {false};
// Written by loop() (the fast ~60fps render loop, which owns rotation
// timing - see below), read by networkTask() to know which station to
// fetch next. Ranges over [0, station_count + (clock slot ? 1 : 0)); a
// value == station_count means "the clock rotation slot", which
// networkTask() (which only ever fetches real stations) maps back to a
// station index via modulo.
std::atomic<int> g_rotationIndex{0};

constexpr uint32_t kNetworkPollIntervalMs = 15000;

void networkTask(void*) {
  for (;;) {
    net::poll();

    if (net::isConnected()) {
      const config::Config& cfg = config::currentConfig();
      if (cfg.station_count > 0) {
        // Rotation timing/advancing is owned by loop() (fast, ~60fps -
        // precise down to ~16ms, versus this task's own 15s poll cadence,
        // which previously made any rotation_interval_sec under ~15s have
        // no effect at all, and longer ones imprecise/rounded up). This
        // task just fetches data for whichever station loop() currently has
        // selected. A value of g_rotationIndex == station_count means "the
        // clock rotation slot" (no station of its own) - modulo maps that
        // back to a real station so the clock's "next train" line still
        // shows fresh-ish data from one of the configured stations.
        // Captured BEFORE the (potentially slow) fetch below, not after -
        // g_rotationIndex can keep advancing while this fetch is in flight,
        // but the result we get back is only ever valid for the station we
        // actually asked about, so that's the slot it must be written to.
        int fetchStationIdx = g_rotationIndex.load() % cfg.station_count;
        const auto& entry = cfg.stations[fetchStationIdx];
        const char* routePtrs[config::MAX_ROUTES_PER_STATION];
        for (int i = 0; i < entry.route_count; i++) routePtrs[i] = entry.routes[i];

        auto result = gtfs_service::fetchArrivals(entry.complex_id, routePtrs, entry.route_count,
                                                   entry.direction, cfg.num_arrivals);

        xSemaphoreTake(g_stateMutex, portMAX_DELAY);
        g_arrivalsByStation[fetchStationIdx] = result;
        const char* name = stations::lookupStationName(entry.complex_id);
        strncpy(g_stationNameByStation[fetchStationIdx], name ? name : "", sizeof(g_stationNameByStation[fetchStationIdx]) - 1);
        g_haveArrivalsByStation[fetchStationIdx] = true;
        xSemaphoreGive(g_stateMutex);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(kNetworkPollIntervalMs));
  }
}

// Mirrors data/app.js's isNightNow()/effectiveBrightness() - that JS version
// only ever affected the browser preview; nothing in the firmware itself
// applied night_dimming to the physical panel at all, so the config was
// saved/validated/round-tripped correctly but had zero real effect.
bool isNightNow(int hour) {
  const auto& nd = config::currentConfig().night_dimming;
  if (!nd.enabled) return false;
  if (nd.start_hour == nd.end_hour) return false;
  if (nd.start_hour < nd.end_hour) return hour >= nd.start_hour && hour < nd.end_hour;
  return hour >= nd.start_hour || hour < nd.end_hour;  // wraps past midnight
}

int effectiveBrightnessPercent(int hour) {
  const auto& cfg = config::currentConfig();
  return isNightNow(hour) ? cfg.night_dimming.dim_brightness : cfg.brightness;
}

DisplayState buildDisplayState() {
  DisplayState state;
  const config::Config& cfg = config::currentConfig();
  if (cfg.text_color[0]) {
    state.has_text_color = true;
    unsigned int r, g, b;
    sscanf(cfg.text_color, "#%02x%02x%02x", &r, &g, &b);
    state.text_color = RGB{static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b)};
  }

  time_t now = time(nullptr);
  struct tm local;
  localtime_r(&now, &local);
  strftime(state.clock_time, sizeof(state.clock_time), "%H:%M", &local);
  strftime(state.clock_date, sizeof(state.clock_date), "%a %b %d", &local);

  if (!net::isConnected()) {
    state.status_is_error = true;
    strcpy(state.status_icon, "!");
    strcpy(state.status_message, "CONNECTING");
    strcpy(state.status_submessage, "TO WI-FI");
    return state;
  }

  if (cfg.station_count == 0) {
    // Distinct from "LOADING ARRIVALS": with zero stations configured,
    // networkTask() never calls fetchArrivals() at all, so g_haveArrivals
    // would never become true - "LOADING" implies something is in progress
    // and about to resolve, which is actively misleading here. Found on
    // real hardware: the panel showed "LOADING ARRIVALS" indefinitely on a
    // freshly-flashed device before any station had been configured.
    strcpy(state.status_icon, "!");
    strcpy(state.status_message, "NO STATION");
    strcpy(state.status_submessage, "CONFIGURED");
    return state;
  }

  // The station currently on screen - same index networkTask() uses to
  // decide what to fetch (see its comment on g_rotationIndex). Reading the
  // per-station slot this resolves to (rather than one shared "latest"
  // value) is what guarantees a station only ever shows its own data.
  int displayStationIdx = g_rotationIndex.load() % cfg.station_count;

  xSemaphoreTake(g_stateMutex, portMAX_DELAY);
  bool haveArrivals = g_haveArrivalsByStation[displayStationIdx];
  gtfs_service::ArrivalsResult arrivals = g_arrivalsByStation[displayStationIdx];
  char stationName[64];
  strncpy(stationName, g_stationNameByStation[displayStationIdx], sizeof(stationName));
  xSemaphoreGive(g_stateMutex);

  if (!haveArrivals) {
    strcpy(state.status_icon, "!");
    strcpy(state.status_message, "LOADING");
    strcpy(state.status_submessage, "ARRIVALS");
    return state;
  }
  if (!arrivals.ok) {
    state.status_is_error = true;
    strcpy(state.status_icon, "!");
    strcpy(state.status_message, "MTA FEED");
    strcpy(state.status_submessage, "UNAVAILABLE");
    return state;
  }

  state.has_station = true;
  strncpy(state.station_name, stationName, sizeof(state.station_name) - 1);
  state.arrival_count = arrivals.arrivalCount;
  for (int i = 0; i < arrivals.arrivalCount; i++) {
    strncpy(state.arrivals[i].route, arrivals.arrivals[i].route, sizeof(state.arrivals[i].route) - 1);
    strncpy(state.arrivals[i].destination, arrivals.arrivals[i].destination, sizeof(state.arrivals[i].destination) - 1);
    // destination_style "direction" already bakes the direction word into
    // destination above (see src/gtfs/arrivals_service.cpp) to stay under
    // the no-scroll character budget - direction_label stays blank so the
    // renderer doesn't prefix it a second time.
    bool directionBakedIntoDestination = strcmp(config::currentConfig().destination_style, "direction") == 0;
    const char* label = directionBakedIntoDestination ? "" : gtfs::directionLabel(arrivals.arrivals[i].direction);
    strncpy(state.arrivals[i].direction_label, label, sizeof(state.arrivals[i].direction_label) - 1);
    state.arrivals[i].minutes = arrivals.arrivals[i].minutes;
  }
  return state;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);

  if (!LittleFS.begin()) {
    Serial.println("FATAL: LittleFS mount failed - was the filesystem image ever uploaded? (pio run -t uploadfs)");
  }
  if (!stations::begin()) {
    Serial.println("FATAL: station database failed to load - arrivals/config validation will not work");
  }
  config::beginSettings();

  if (!g_driver.begin()) {
    Serial.println("FATAL: HUB75 panel init failed (DMA allocation?)");
  }

  g_stateMutex = xSemaphoreCreateMutex();

  net::begin();  // Wi-Fi: STA with saved creds, or AP setup mode
  net::beginWebServer();

  // 8192 bytes was not enough - confirmed via a real "Stack canary watchpoint
  // triggered (network)" panic on physical hardware: this task's call chain
  // (WiFiClientSecure/TLS handshake -> HTTPClient -> ArduinoJson -> nanopb
  // decode, all nested) uses more stack than that, and mbedTLS's handshake
  // alone is known to be stack-hungry. 24576 leaves real headroom rather
  // than just inching past the observed failure.
  xTaskCreatePinnedToCore(networkTask, "network", 24576, nullptr, 1, nullptr, /*core=*/0);
}

void loop() {
  if (net::restartRequested()) {
    delay(500);  // let the HTTP response for POST /api/restart flush first
    ESP.restart();
  }

  static FrameBuffer fb;
  static float scrollOffset = 0;
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  scrollOffset += (now - lastMs) * (config::currentConfig().scroll_speed / 1000.0f);
  lastMs = now;

  // Rotation timing lives here (the fast ~60fps loop), not in networkTask
  // (which only runs its body every 15s) - see networkTask()'s comment.
  // "Include Clock mode in rotation" adds one extra slot at the end of the
  // station cycle (index == station_count) that shows Clock mode regardless
  // of the stations' own display_mode, rather than gating clock_enabled
  // being just a dropdown-visibility toggle with no real effect.
  const config::Config& cfgForRotation = config::currentConfig();
  bool clockSlotExists = cfgForRotation.clock_enabled && cfgForRotation.station_count > 0;
  int totalRotationSlots = cfgForRotation.station_count + (clockSlotExists ? 1 : 0);
  static uint32_t lastRotationAdvanceMs = 0;
  if (totalRotationSlots > 0 &&
      now - lastRotationAdvanceMs > static_cast<uint32_t>(cfgForRotation.rotation_interval_sec) * 1000) {
    lastRotationAdvanceMs = now;
    g_rotationIndex = (g_rotationIndex.load() + 1) % totalRotationSlots;
  }
  bool showClockSlot = clockSlotExists && g_rotationIndex.load() == cfgForRotation.station_count;

  DisplayState state = buildDisplayState();
  state.scroll_offset = scrollOffset;

  const Layout* layout = &kArrivalBoard;
  if (state.status_message[0]) {
    layout = &kStatusLayout;
  } else if (showClockSlot) {
    layout = &kClock;
  } else {
    const char* mode = config::currentConfig().display_mode;
    if (strcmp(mode, "single_train") == 0) layout = &kSingleTrain;
    else if (strcmp(mode, "clock") == 0) layout = &kClock;
  }
  renderFrame(fb, state, *layout);

  time_t nowTime = time(nullptr);
  struct tm local;
  localtime_r(&nowTime, &local);
  int brightnessPercent = effectiveBrightnessPercent(local.tm_hour);
  g_driver.show(fb, static_cast<uint8_t>(brightnessPercent * 255 / 100));

  delay(16);
}
