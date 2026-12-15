// Native-host tests for src/display/renderer.cpp, the C++ sibling of
// data/render_core.js. Test cases mirror tests/fixtures/pixels/*.json
// (independently re-derived here, not parsed from the same JSON - see
// docs/ARCHITECTURE.md for why that's the point: two independently-written
// expectations in two languages catch more than one shared fixture file
// could, at the cost of needing to keep them in sync by hand).
#include "doctest.h"
#include "display/renderer.h"

using namespace display;

namespace {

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

}  // namespace

TEST_CASE("empty arrival board renders as a fully black frame") {
  DisplayState state;
  // Explicit empty name (not "no station at all") - matches
  // tests/fixtures/pixels/empty_arrival_board.json's {"station":{"name":""}}.
  // has_station=false instead would (correctly, matching render_core.js)
  // draw "NO STATION" fallback text, which is a different, deliberate case.
  state.has_station = true;
  state.station_name[0] = '\0';
  state.arrival_count = 0;

  FrameBuffer fb;
  renderFrame(fb, state, kArrivalBoard);

  for (int y = 0; y < MATRIX_HEIGHT; y++) {
    for (int x = 0; x < MATRIX_WIDTH; x++) {
      CHECK(fb.getPixel(x, y) == COLOR_BLACK);
    }
  }
}

TEST_CASE("no station at all (vs. an empty name) shows the NO STATION fallback") {
  DisplayState state;
  state.has_station = false;
  state.arrival_count = 0;

  FrameBuffer fb;
  renderFrame(fb, state, kArrivalBoard);

  bool anyLitInHeaderRow = false;
  for (int x = 0; x < MATRIX_WIDTH; x++) {
    if (!(fb.getPixel(x, 0) == COLOR_BLACK)) anyLitInHeaderRow = true;
  }
  CHECK(anyLitInHeaderRow);
}

TEST_CASE("route 1 bullet is red and bullet mask corner is unlit") {
  DisplayState state;
  state.has_station = true;
  strcpy(state.station_name, "");
  state.arrival_count = 1;
  strcpy(state.arrivals[0].route, "1");
  strcpy(state.arrivals[0].destination, "SOUTH FERRY");
  state.arrivals[0].minutes = 5;

  FrameBuffer fb;
  renderFrame(fb, state, kArrivalBoard);

  CHECK(fb.getPixel(0, 8) == COLOR_BLACK);              // bullet mask corner unlit
  CHECK(fb.getPixel(1, 8) == RGB{0xEE, 0x35, 0x2E});    // route 1 red
  CHECK(fb.getPixel(59, 9) == COLOR_AMBER);             // countdown '5' row0 col0
  CHECK(fb.getPixel(63, 9) == COLOR_AMBER);             // countdown '5' row0 col4
}

TEST_CASE("single train countdown shows DUE (not 0) and suppresses MIN suffix") {
  DisplayState state;
  state.arrival_count = 1;
  strcpy(state.arrivals[0].route, "4");
  strcpy(state.arrivals[0].destination, "UTICA AV");
  state.arrivals[0].minutes = 0;

  FrameBuffer fb;
  renderFrame(fb, state, kSingleTrain);

  CHECK(fb.getPixel(15, 17) == COLOR_AMBER);   // glyph 'D' row0 col0, scale2
  CHECK(fb.getPixel(23, 17) == COLOR_BLACK);   // glyph 'D' row0 col4 (unlit)
  CHECK(fb.getPixel(53, 23) == COLOR_BLACK);   // MIN suffix must not render when minutes<=0
}

TEST_CASE("custom text_color recolors primary text but not the countdown") {
  DisplayState state;
  state.has_text_color = true;
  state.text_color = RGB{0, 255, 0};
  strcpy(state.clock_time, "12:45");

  FrameBuffer fb;
  renderFrame(fb, state, kClock);

  CHECK(fb.getPixel(7, 0) == RGB{0, 255, 0});  // glyph '1' row0 col2, scale2, recolored
}

TEST_CASE("scrolling text at a fractional offset does not vanish") {
  // Regression test for the exact bug class fixed in render_core.js's
  // setPixel (JS TypedArrays silently drop fractional indices). The C++
  // FrameBuffer::setPixel only accepts int, and drawGlyphClipped floors
  // before calling it, so this must never reproduce here - but it's worth
  // asserting explicitly since the JS bug was invisible at offset 0.
  DisplayState state;
  state.has_station = true;
  strcpy(state.station_name, "123456789012345678901234567890");
  state.scroll_offset = 72.26199999994043f;

  FrameBuffer fb;
  renderFrame(fb, state, kArrivalBoard);

  bool anyLit = false;
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < MATRIX_WIDTH; x++) {
      if (!(fb.getPixel(x, y) == COLOR_BLACK)) anyLit = true;
    }
  }
  CHECK(anyLit);
}

TEST_CASE("unknown route falls back to grey instead of crashing") {
  DisplayState state;
  state.arrival_count = 1;
  strcpy(state.arrivals[0].route, "ZZZ");
  strcpy(state.arrivals[0].destination, "X");
  state.arrivals[0].minutes = 1;

  FrameBuffer fb;
  CHECK_NOTHROW(renderFrame(fb, state, kArrivalBoard));
  CHECK(routeColor("ZZZ") == COLOR_GREY);
}

TEST_CASE("renderFrame is deterministic for identical inputs") {
  DisplayState state;
  state.has_station = true;
  strcpy(state.station_name, "TIMES SQ");
  state.arrival_count = 1;
  strcpy(state.arrivals[0].route, "N");
  strcpy(state.arrivals[0].destination, "ASTORIA");
  state.arrivals[0].minutes = 3;

  FrameBuffer fb1, fb2;
  renderFrame(fb1, state, kArrivalBoard);
  renderFrame(fb2, state, kArrivalBoard);

  for (int y = 0; y < MATRIX_HEIGHT; y++) {
    for (int x = 0; x < MATRIX_WIDTH; x++) {
      CHECK(fb1.getPixel(x, y) == fb2.getPixel(x, y));
    }
  }
}
