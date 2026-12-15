#include "display/renderer.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font_data.h"

namespace display {

void FrameBuffer::clear() {
  for (auto& p : pixels_) p = COLOR_BLACK;
}

void FrameBuffer::setPixel(int x, int y, RGB color) {
  if (x < 0 || y < 0 || x >= MATRIX_WIDTH || y >= MATRIX_HEIGHT) return;
  pixels_[y * MATRIX_WIDTH + x] = color;
}

RGB FrameBuffer::getPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= MATRIX_WIDTH || y >= MATRIX_HEIGHT) return COLOR_BLACK;
  return pixels_[y * MATRIX_WIDTH + x];
}

namespace {

// Authentic MTA subway route bullet colors (official brand hex values) -
// must stay in sync with ROUTE_COLORS in data/render_core.js.
struct RouteColorEntry {
  const char* route;
  RGB color;
};

const RouteColorEntry kRouteColors[] = {
    {"1", {0xEE, 0x35, 0x2E}}, {"2", {0xEE, 0x35, 0x2E}}, {"3", {0xEE, 0x35, 0x2E}},
    {"4", {0x00, 0x93, 0x3C}}, {"5", {0x00, 0x93, 0x3C}}, {"6", {0x00, 0x93, 0x3C}}, {"6X", {0x00, 0x93, 0x3C}},
    {"7", {0xB9, 0x33, 0xAD}}, {"7X", {0xB9, 0x33, 0xAD}},
    {"A", {0x00, 0x39, 0xA6}}, {"C", {0x00, 0x39, 0xA6}}, {"E", {0x00, 0x39, 0xA6}},
    {"B", {0xFF, 0x63, 0x19}}, {"D", {0xFF, 0x63, 0x19}}, {"F", {0xFF, 0x63, 0x19}},
    {"FX", {0xFF, 0x63, 0x19}}, {"M", {0xFF, 0x63, 0x19}},
    {"G", {0x6C, 0xBE, 0x45}},
    {"J", {0x99, 0x66, 0x33}}, {"Z", {0x99, 0x66, 0x33}},
    {"L", {0xA7, 0xA9, 0xAC}},
    {"N", {0xFC, 0xCC, 0x0A}}, {"Q", {0xFC, 0xCC, 0x0A}}, {"R", {0xFC, 0xCC, 0x0A}}, {"W", {0xFC, 0xCC, 0x0A}},
    {"S", {0x80, 0x81, 0x83}}, {"GS", {0x80, 0x81, 0x83}}, {"FS", {0x80, 0x81, 0x83}}, {"H", {0x80, 0x81, 0x83}},
    {"SIR", {0x00, 0x39, 0xA6}},
};
constexpr size_t kRouteColorsCount = sizeof(kRouteColors) / sizeof(kRouteColors[0]);
constexpr RGB kDefaultRouteColor{0x8E, 0x8E, 0x93};  // COLOR_GREY, unknown route fallback

// 8x8 rounded-square mask used as the route bullet background - must match
// BULLET_MASK_8 in render_core.js exactly.
const uint8_t kBulletMask8[8] = {
    0b01111110, 0b11111111, 0b11111111, 0b11111111,
    0b11111111, 0b11111111, 0b11111111, 0b01111110,
};

int findGlyphIndex(char ch) {
  for (size_t i = 0; i < FONT_GLYPH_COUNT; i++) {
    if (FONT_CHAR_INDEX[i].ch == ch) return FONT_CHAR_INDEX[i].glyph_index;
  }
  return -1;  // caller falls back to space
}

char toUpperAscii(char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; }

void drawGlyphClipped(FrameBuffer& fb, float x, int y, char ch, RGB color, int scale, int clipLeft, int clipRight) {
  int glyphIndex = findGlyphIndex(toUpperAscii(ch));
  if (glyphIndex < 0) glyphIndex = findGlyphIndex(' ');
  if (glyphIndex < 0) return;

  for (int ry = 0; ry < FONT_GLYPH_HEIGHT; ry++) {
    uint8_t rowBits = FONT_GLYPH_ROWS[glyphIndex][ry];
    for (int rx = 0; rx < FONT_GLYPH_WIDTH; rx++) {
      bool lit = (rowBits >> (FONT_GLYPH_WIDTH - 1 - rx)) & 1;
      if (!lit) continue;
      for (int sy = 0; sy < scale; sy++) {
        for (int sx = 0; sx < scale; sx++) {
          // floor before indexing - this is exactly the class of bug fixed in
          // render_core.js's setPixel (fractional scroll offsets); here the
          // int cast happens once, at the boundary, instead of relying on it
          // implicitly like the original JS bug did.
          int px = static_cast<int>(floorf(x)) + rx * scale + sx;
          if (px >= clipLeft && px < clipRight) {
            fb.setPixel(px, y + ry * scale + sy, color);
          }
        }
      }
    }
  }
}

void drawTextClipped(FrameBuffer& fb, float x, int y, const char* text, RGB color, int scale, int clipLeft, int clipRight) {
  float cx = x;
  int advance = (FONT_GLYPH_WIDTH + FONT_GLYPH_SPACING) * scale;
  for (const char* p = text; *p; p++) {
    if (cx + FONT_GLYPH_WIDTH * scale >= clipLeft && cx < clipRight) {
      drawGlyphClipped(fb, cx, y, *p, color, scale, clipLeft, clipRight);
    }
    cx += advance;
  }
}

int textWidth(const char* text, int scale) {
  size_t len = strlen(text);
  if (len == 0) return 0;
  int advance = (FONT_GLYPH_WIDTH + FONT_GLYPH_SPACING) * scale;
  return static_cast<int>(len) * advance - FONT_GLYPH_SPACING * scale;
}

void drawText(FrameBuffer& fb, int x, int y, const char* text, RGB color, int scale = 1) {
  drawTextClipped(fb, static_cast<float>(x), y, text, color, scale, -1000000, 1000000);
}

void drawScrollingText(FrameBuffer& fb, int x, int y, int width, const char* text, RGB color, int scale, float offsetPx) {
  int w = textWidth(text, scale);
  if (w <= width) {
    drawText(fb, x, y, text, color, scale);
    return;
  }
  int gap = (FONT_GLYPH_WIDTH + FONT_GLYPH_SPACING > 6 ? FONT_GLYPH_WIDTH + FONT_GLYPH_SPACING : 6) * scale;
  int period = w + gap;
  float scroll = fmodf(fmodf(offsetPx, period) + period, static_cast<float>(period));
  drawTextClipped(fb, x - scroll, y, text, color, scale, x, x + width);
  drawTextClipped(fb, x - scroll + period, y, text, color, scale, x, x + width);
}

RGB primaryColor(const DisplayState& state) { return state.has_text_color ? state.text_color : COLOR_WHITE; }

void drawRowBackground(FrameBuffer& fb, int y, int height) {
  for (int yy = y; yy < y + height; yy++)
    for (int xx = 0; xx < MATRIX_WIDTH; xx++) fb.setPixel(xx, yy, COLOR_BLACK);
}

void drawRouteBullet(FrameBuffer& fb, int x, int y, const char* routeId, int /*size*/ = 8) {
  RGB bg = routeColor(routeId);
  RGB fg = contrastTextColor(bg);
  for (int ry = 0; ry < 8; ry++) {
    for (int rx = 0; rx < 8; rx++) {
      if ((kBulletMask8[ry] >> (7 - rx)) & 1) fb.setPixel(x + rx, y + ry, bg);
    }
  }
  char label[3] = {0, 0, 0};
  label[0] = routeId[0];
  if (routeId[0] && routeId[1]) label[1] = routeId[1];
  int w = textWidth(label, 1);
  int lx = x + (8 - w) / 2;
  if (lx < x) lx = x;
  drawText(fb, lx, y + 1, label, fg, 1);
}

void formatCountdown(int minutes, char* out, size_t outSize) {
  if (minutes < 0) {
    strncpy(out, "--", outSize);
  } else if (minutes == 0) {
    strncpy(out, "DUE", outSize);
  } else if (minutes > 99) {
    strncpy(out, "99+", outSize);
  } else {
    snprintf(out, outSize, "%d", minutes);
  }
  out[outSize - 1] = '\0';
}

void renderStationHeader(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  const char* name = state.has_station ? state.station_name : "NO STATION";
  drawScrollingText(fb, 0, row.y, MATRIX_WIDTH, name, primaryColor(state), 1, state.scroll_offset);
}

void renderArrivalLine(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  if (row.arrival_index >= state.arrival_count) return;
  const Arrival& a = state.arrivals[row.arrival_index];

  drawRouteBullet(fb, 0, row.y, a.route);
  char countdownText[8];
  formatCountdown(a.minutes, countdownText, sizeof(countdownText));
  int countdownWidth = textWidth(countdownText, 1);
  int destX = 10;
  int destMaxWidth = MATRIX_WIDTH - destX - countdownWidth - 2;
  if (destMaxWidth < 0) destMaxWidth = 0;

  char dest[MAX_TEXT_LEN + 16];
  if (a.direction_label[0]) {
    snprintf(dest, sizeof(dest), "%s %s", a.direction_label, a.destination);
  } else {
    snprintf(dest, sizeof(dest), "%s", a.destination);
  }
  drawScrollingText(fb, destX, row.y + 1, destMaxWidth, dest, primaryColor(state), 1, state.scroll_offset);
  drawText(fb, MATRIX_WIDTH - countdownWidth, row.y + 1, countdownText, COLOR_AMBER, 1);
}

void renderSingleTrainHeader(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  if (state.arrival_count == 0) {
    drawText(fb, 2, row.y + 4, "NO DATA", COLOR_GREY, 1);
    return;
  }
  const Arrival& a = state.arrivals[0];
  drawRouteBullet(fb, 2, row.y, a.route);
  drawScrollingText(fb, 12, row.y + 4, MATRIX_WIDTH - 14, a.destination, primaryColor(state), 1, state.scroll_offset);
}

void renderSingleTrainCountdown(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  char text[8];
  formatCountdown(state.arrival_count > 0 ? state.arrivals[0].minutes : -1, text, sizeof(text));
  int scale = 2;
  int w = textWidth(text, scale);
  int x = (MATRIX_WIDTH - w) / 2;
  if (x < 0) x = 0;
  drawText(fb, x, row.y + 1, text, COLOR_AMBER, scale);
  if (state.arrival_count > 0 && state.arrivals[0].minutes > 0) {
    drawText(fb, x + w + 4, row.y + 7, "MIN", COLOR_GREY, 1);
  }
}

void renderClockTime(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  const char* time = state.clock_time[0] ? state.clock_time : "--:--";
  int scale = 2;
  int w = textWidth(time, scale);
  int x = (MATRIX_WIDTH - w) / 2;
  if (x < 0) x = 0;
  drawText(fb, x, row.y, time, primaryColor(state), scale);
}

void renderClockDate(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  int w = textWidth(state.clock_date, 1);
  int x = (MATRIX_WIDTH - w) / 2;
  if (x < 0) x = 0;
  drawText(fb, x, row.y, state.clock_date, COLOR_GREY, 1);
}

void renderNextTrainLine(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  drawRowBackground(fb, row.y, row.height);
  if (state.arrival_count == 0) {
    drawText(fb, 0, row.y, "NO UPCOMING TRAINS", COLOR_GREY, 1);
    return;
  }
  const Arrival& a = state.arrivals[0];
  drawRouteBullet(fb, 0, row.y, a.route);
  char countdownText[12];
  char countdownBase[8];
  formatCountdown(a.minutes, countdownBase, sizeof(countdownBase));
  snprintf(countdownText, sizeof(countdownText), "%s MIN", countdownBase);
  int countdownWidth = textWidth(countdownText, 1);
  drawText(fb, MATRIX_WIDTH - countdownWidth, row.y, countdownText, COLOR_AMBER, 1);
  int destMaxWidth = MATRIX_WIDTH - 10 - countdownWidth - 2;
  if (destMaxWidth < 0) destMaxWidth = 0;
  drawScrollingText(fb, 10, row.y, destMaxWidth, a.destination, primaryColor(state), 1, state.scroll_offset);
}

void renderStatusIconLine(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  RGB color = state.status_is_error ? COLOR_RED : COLOR_AMBER;
  const char* text = state.status_icon[0] ? state.status_icon : "!";
  int w = textWidth(text, 1);
  drawText(fb, MATRIX_WIDTH / 2 - w / 2, row.y, text, color, 1);
}

void renderStatusMessageLine(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  int w = textWidth(state.status_message, 1);
  int x = (MATRIX_WIDTH - w) / 2;
  if (x < 0) x = 0;
  drawText(fb, x, row.y, state.status_message, COLOR_WHITE, 1);
}

void renderStatusSubmessageLine(FrameBuffer& fb, const LayoutRow& row, const DisplayState& state) {
  int w = textWidth(state.status_submessage, 1);
  int x = (MATRIX_WIDTH - w) / 2;
  if (x < 0) x = 0;
  drawText(fb, x, row.y, state.status_submessage, COLOR_GREY, 1);
}

}  // namespace

RGB routeColor(const char* routeId) {
  for (size_t i = 0; i < kRouteColorsCount; i++) {
    if (strcmp(kRouteColors[i].route, routeId) == 0) return kRouteColors[i].color;
  }
  return kDefaultRouteColor;
}

RGB contrastTextColor(RGB bg) {
  float luminance = 0.2126f * bg.r + 0.7152f * bg.g + 0.0722f * bg.b;
  return luminance > 150.0f ? RGB{0, 0, 0} : COLOR_WHITE;
}

void renderFrame(FrameBuffer& fb, const DisplayState& state, const Layout& layout) {
  fb.clear();
  for (size_t i = 0; i < layout.row_count; i++) {
    const LayoutRow& row = layout.rows[i];
    switch (row.type) {
      case RowType::StationHeader: renderStationHeader(fb, row, state); break;
      case RowType::ArrivalLine: renderArrivalLine(fb, row, state); break;
      case RowType::SingleTrainHeader: renderSingleTrainHeader(fb, row, state); break;
      case RowType::SingleTrainCountdown: renderSingleTrainCountdown(fb, row, state); break;
      case RowType::ClockTime: renderClockTime(fb, row, state); break;
      case RowType::ClockDate: renderClockDate(fb, row, state); break;
      case RowType::NextTrainLine: renderNextTrainLine(fb, row, state); break;
      case RowType::StatusIconLine: renderStatusIconLine(fb, row, state); break;
      case RowType::StatusMessageLine: renderStatusMessageLine(fb, row, state); break;
      case RowType::StatusSubmessageLine: renderStatusSubmessageLine(fb, row, state); break;
    }
  }
}

}  // namespace display
