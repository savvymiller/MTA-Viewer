// Pure-logic pixel renderer: the C++ sibling of data/render_core.js. Must
// never #include <Arduino.h> or any ESP32-specific header - that's what lets
// it compile and run as a native unit test (see platformio.ini [env:native]
// and scripts/check_no_arduino_includes.sh) before hardware exists, and lets
// Phase 7 doctest it on the Mac. The firmware glue (src/display/hub75_driver.cpp)
// wraps MatrixPanel_I2S_DMA and copies FrameBuffer pixels to the physical panel.
//
// Pixel semantics MUST stay identical to render_core.js - both are validated
// against the same hand-authored fixtures in tests/fixtures/pixels/*.json.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace display {

constexpr int MATRIX_WIDTH = 64;
constexpr int MATRIX_HEIGHT = 32;
constexpr int MAX_ARRIVALS_PER_STATE = 3;
constexpr size_t MAX_TEXT_LEN = 64;

struct RGB {
  uint8_t r = 0, g = 0, b = 0;
  bool operator==(const RGB& o) const { return r == o.r && g == o.g && b == o.b; }
};

constexpr RGB COLOR_BLACK{0, 0, 0};
constexpr RGB COLOR_WHITE{255, 255, 255};
constexpr RGB COLOR_AMBER{255, 176, 0};
constexpr RGB COLOR_GREY{142, 142, 147};
constexpr RGB COLOR_RED{255, 59, 48};

// A fixed 64x32x3-byte frame buffer - no dynamic allocation, matches the
// "bounded memory" requirement for an embedded target.
class FrameBuffer {
 public:
  void clear();
  // Coordinates are always int here (unlike the JS version's original bug):
  // there is no way to index this array with a fractional position, by
  // construction - callers must floor/round before calling.
  void setPixel(int x, int y, RGB color);
  RGB getPixel(int x, int y) const;

 private:
  RGB pixels_[MATRIX_WIDTH * MATRIX_HEIGHT];
};

RGB routeColor(const char* routeId);
RGB contrastTextColor(RGB bg);

enum class RowType {
  StationHeader,
  ArrivalLine,
  SingleTrainHeader,
  SingleTrainCountdown,
  ClockTime,
  ClockDate,
  NextTrainLine,
  StatusIconLine,
  StatusMessageLine,
  StatusSubmessageLine,
};

struct LayoutRow {
  RowType type;
  int y;
  int height;
  int arrival_index = 0;  // only meaningful for RowType::ArrivalLine
};

struct Layout {
  const LayoutRow* rows;
  size_t row_count;
};

struct Arrival {
  char route[8] = "";
  char destination[MAX_TEXT_LEN] = "";
  char direction_label[12] = "";  // "UPTOWN" / "DOWNTOWN" / ""
  int minutes = -1;               // -1 = unknown/no prediction
};

struct DisplayState {
  bool has_station = false;
  char station_name[MAX_TEXT_LEN] = "";

  Arrival arrivals[MAX_ARRIVALS_PER_STATE];
  int arrival_count = 0;

  char clock_time[8] = "";
  char clock_date[16] = "";

  bool status_is_error = false;
  char status_icon[4] = "";
  char status_message[32] = "";
  char status_submessage[32] = "";

  float scroll_offset = 0.0f;

  bool has_text_color = false;
  RGB text_color = COLOR_WHITE;
};

// Renders `state` into `fb` using `layout`. Pure function: identical inputs
// always produce identical pixels, and nothing outside `fb` is touched.
void renderFrame(FrameBuffer& fb, const DisplayState& state, const Layout& layout);

}  // namespace display
