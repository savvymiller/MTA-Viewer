// Shared pixel-rendering core for the browser simulator AND the config-site live
// preview. This module has a sibling implementation in src/display/renderer.cpp
// for the firmware — both are validated against the same fixtures in
// tests/fixtures/pixels/*.json (see tests/js/render_core.test.js and
// tests/native/test_renderer.cpp). Keep pixel semantics identical between them.
import { FONT } from "./font.js";

export const MATRIX_WIDTH = 64;
export const MATRIX_HEIGHT = 32;

// Authentic MTA subway route bullet colors (official brand hex values).
export const ROUTE_COLORS = {
  "1": "#EE352E", "2": "#EE352E", "3": "#EE352E",
  "4": "#00933C", "5": "#00933C", "6": "#00933C", "6X": "#00933C",
  "7": "#B933AD", "7X": "#B933AD",
  "A": "#0039A6", "C": "#0039A6", "E": "#0039A6",
  "B": "#FF6319", "D": "#FF6319", "F": "#FF6319", "FX": "#FF6319", "M": "#FF6319",
  "G": "#6CBE45",
  "J": "#996633", "Z": "#996633",
  "L": "#A7A9AC",
  "N": "#FCCC0A", "Q": "#FCCC0A", "R": "#FCCC0A", "W": "#FCCC0A",
  "S": "#808183", "GS": "#808183", "FS": "#808183", "H": "#808183",
  "SIR": "#0039A6",
};

export const COLOR_WHITE = "#FFFFFF";
export const COLOR_BLACK = "#000000";
export const COLOR_RED = "#FF3B30";
export const COLOR_AMBER = "#FFB000";
export const COLOR_GREEN = "#34C759";
export const COLOR_GREY = "#8E8E93";

export function hexToRgb(hex) {
  const n = parseInt(hex.slice(1), 16);
  return [(n >> 16) & 0xff, (n >> 8) & 0xff, n & 0xff];
}

// Perceived-luminance contrast pick: light bullet backgrounds (yellow, light
// green) get black text, everything darker gets white text.
export function contrastTextColor(bgHex) {
  const [r, g, b] = hexToRgb(bgHex);
  const luminance = 0.2126 * r + 0.7152 * g + 0.0722 * b;
  return luminance > 150 ? COLOR_BLACK : COLOR_WHITE;
}

export function createFrameBuffer() {
  return new Uint8ClampedArray(MATRIX_WIDTH * MATRIX_HEIGHT * 3);
}

export function clearFrameBuffer(fb) {
  fb.fill(0);
}

export function setPixel(fb, x, y, hex) {
  // Pixel coordinates can arrive as floats (e.g. from scroll offsets driven by
  // real elapsed time). A Uint8ClampedArray silently no-ops on a non-integer
  // index, so without flooring here, scrolling text would vanish whenever the
  // scroll offset wasn't a whole number.
  const xi = Math.floor(x);
  const yi = Math.floor(y);
  if (xi < 0 || yi < 0 || xi >= MATRIX_WIDTH || yi >= MATRIX_HEIGHT) return;
  const [r, g, b] = hexToRgb(hex);
  const i = (yi * MATRIX_WIDTH + xi) * 3;
  fb[i] = r;
  fb[i + 1] = g;
  fb[i + 2] = b;
}

export function getPixel(fb, x, y) {
  const xi = Math.floor(x);
  const yi = Math.floor(y);
  const i = (yi * MATRIX_WIDTH + xi) * 3;
  return [fb[i], fb[i + 1], fb[i + 2]];
}

export function fillRect(fb, x, y, w, h, hex) {
  for (let yy = y; yy < y + h; yy++) {
    for (let xx = x; xx < x + w; xx++) setPixel(fb, xx, yy, hex);
  }
}

// Glyph bit convention: row value's bit (width-1-col) is pixel at that column
// (column 0 = most significant bit). Must match include/font_data.h exactly.
export function drawGlyph(fb, x, y, ch, hex, scale = 1) {
  const rows = FONT.glyphs[ch] ?? FONT.glyphs[" "];
  for (let ry = 0; ry < FONT.height; ry++) {
    const rowBits = rows[ry];
    for (let rx = 0; rx < FONT.width; rx++) {
      const lit = (rowBits >> (FONT.width - 1 - rx)) & 1;
      if (!lit) continue;
      for (let sy = 0; sy < scale; sy++) {
        for (let sx = 0; sx < scale; sx++) {
          setPixel(fb, x + rx * scale + sx, y + ry * scale + sy, hex);
        }
      }
    }
  }
}

export function textWidth(text, scale = 1) {
  if (text.length === 0) return 0;
  const glyphAdvance = (FONT.width + FONT.spacing) * scale;
  return text.length * glyphAdvance - FONT.spacing * scale;
}

export function drawText(fb, x, y, text, hex, scale = 1) {
  let cx = x;
  const advance = (FONT.width + FONT.spacing) * scale;
  for (const ch of text.toUpperCase()) {
    drawGlyph(fb, cx, y, ch, hex, scale);
    cx += advance;
  }
  return cx - x;
}

// Clips to [x, x+width) and applies a pixel scroll offset for marquee text.
export function drawScrollingText(fb, x, y, width, text, hex, scale, offsetPx) {
  const full = text.toUpperCase();
  const w = textWidth(full, scale);
  if (w <= width) {
    drawText(fb, x, y, full, hex, scale);
    return;
  }
  const gap = Math.max(FONT.width + FONT.spacing, 6) * scale;
  const period = w + gap;
  const scroll = ((offsetPx % period) + period) % period;
  drawTextClipped(fb, x - scroll, y, full, hex, scale, x, x + width);
  drawTextClipped(fb, x - scroll + period, y, full, hex, scale, x, x + width);
}

function drawTextClipped(fb, x, y, text, hex, scale, clipLeft, clipRight) {
  let cx = x;
  const advance = (FONT.width + FONT.spacing) * scale;
  for (const ch of text) {
    if (cx + FONT.width * scale >= clipLeft && cx < clipRight) {
      drawGlyphClipped(fb, cx, y, ch, hex, scale, clipLeft, clipRight);
    }
    cx += advance;
  }
}

function drawGlyphClipped(fb, x, y, ch, hex, scale, clipLeft, clipRight) {
  const rows = FONT.glyphs[ch] ?? FONT.glyphs[" "];
  for (let ry = 0; ry < FONT.height; ry++) {
    const rowBits = rows[ry];
    for (let rx = 0; rx < FONT.width; rx++) {
      const lit = (rowBits >> (FONT.width - 1 - rx)) & 1;
      if (!lit) continue;
      for (let sy = 0; sy < scale; sy++) {
        for (let sx = 0; sx < scale; sx++) {
          const px = x + rx * scale + sx;
          if (px >= clipLeft && px < clipRight) setPixel(fb, px, y + ry * scale + sy, hex);
        }
      }
    }
  }
}

// 8x8 rounded-square mask used as the route bullet background.
const BULLET_MASK_8 = [
  "01111110",
  "11111111",
  "11111111",
  "11111111",
  "11111111",
  "11111111",
  "11111111",
  "01111110",
];

export function drawRouteBullet(fb, x, y, routeId, size = 8) {
  const bg = ROUTE_COLORS[routeId] ?? COLOR_GREY;
  const fg = contrastTextColor(bg);
  for (let ry = 0; ry < 8; ry++) {
    for (let rx = 0; rx < 8; rx++) {
      if (BULLET_MASK_8[ry][rx] === "1") setPixel(fb, x + rx, y + ry, bg);
    }
  }
  const label = routeId.length > 2 ? routeId.slice(0, 2) : routeId;
  const w = textWidth(label, 1);
  drawText(fb, x + Math.max(0, Math.floor((8 - w) / 2)), y + 1, label, fg, 1);
}

function formatCountdown(minutes) {
  if (minutes == null) return "--";
  if (minutes <= 0) return "DUE";
  if (minutes > 99) return "99+";
  return String(minutes);
}

function drawRowBackground(fb, y, height) {
  fillRect(fb, 0, y, MATRIX_WIDTH, height, COLOR_BLACK);
}

// User-configurable primary text color (config site "Text color" setting).
// Countdown (amber), secondary labels (grey), and status/error screens stay
// fixed to match real subway sign conventions and keep error text legible
// regardless of the user's chosen color.
function primaryColor(state) {
  return state.text_color || COLOR_WHITE;
}

function renderStationHeader(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const name = state.station?.name ?? "NO STATION";
  drawScrollingText(fb, 0, row.y, MATRIX_WIDTH, name, primaryColor(state), 1, state.scroll_offset ?? 0);
}

// Shared by renderArrivalLine (arrival board) and renderNextTrainLine (clock
// screen's bottom row) - the two must look identical, see docs/ARCHITECTURE.md.
function renderArrivalRow(fb, y, arrival, state) {
  drawRouteBullet(fb, 0, y, arrival.route, 8);
  const countdownText = formatCountdown(arrival.minutes);
  const countdownWidth = textWidth(countdownText, 1);
  const destX = 10;
  const destMaxWidth = MATRIX_WIDTH - destX - countdownWidth - 2;
  // direction_label ("UPTOWN"/"DOWNTOWN"), not the raw single-letter
  // direction - matches src/display/renderer.cpp's renderArrivalRow, which
  // the live API's destination_style="direction" config option (full
  // direction word + borough, e.g. "UPTOWN The Bronx") depends on.
  const dest = (arrival.direction_label ? arrival.direction_label + " " : "") + (arrival.destination ?? "");
  drawScrollingText(fb, destX, y + 1, Math.max(destMaxWidth, 0), dest, primaryColor(state), 1, state.scroll_offset ?? 0);
  drawText(fb, MATRIX_WIDTH - countdownWidth, y + 1, countdownText, COLOR_AMBER, 1);
}

function renderArrivalLine(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const arrival = state.arrivals?.[row.arrival_index];
  if (!arrival) return;
  renderArrivalRow(fb, row.y, arrival, state);
}

function renderSingleTrainHeader(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const arrival = state.arrivals?.[0];
  if (!arrival) {
    drawText(fb, 2, row.y + 4, "NO DATA", COLOR_GREY, 1);
    return;
  }
  drawRouteBullet(fb, 2, row.y, arrival.route, 8);
  const scale = 1;
  const dest = arrival.destination ?? "";
  drawScrollingText(fb, 12, row.y + 4, MATRIX_WIDTH - 14, dest, primaryColor(state), scale, state.scroll_offset ?? 0);
}

function renderSingleTrainCountdown(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const arrival = state.arrivals?.[0];
  const text = arrival ? formatCountdown(arrival.minutes) : "--";
  const scale = 2;
  const w = textWidth(text, scale);
  const x = Math.max(0, Math.floor((MATRIX_WIDTH - w) / 2));
  drawText(fb, x, row.y + 1, text, COLOR_AMBER, scale);
  if (arrival && arrival.minutes != null && arrival.minutes > 0) {
    drawText(fb, x + w + 4, row.y + 7, "MIN", COLOR_GREY, 1);
  }
}

function renderClockTime(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const time = state.clock?.time ?? "--:--";
  const scale = 2;
  const w = textWidth(time, scale);
  const x = Math.max(0, Math.floor((MATRIX_WIDTH - w) / 2));
  drawText(fb, x, row.y, time, primaryColor(state), scale);
}

function renderClockDate(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const date = state.clock?.date ?? "";
  const w = textWidth(date, 1);
  const x = Math.max(0, Math.floor((MATRIX_WIDTH - w) / 2));
  drawText(fb, x, row.y, date, COLOR_GREY, 1);
}

function renderNextTrainLine(fb, row, state) {
  drawRowBackground(fb, row.y, row.height);
  const arrival = state.arrivals?.[0];
  if (!arrival) {
    drawText(fb, 0, row.y, "NO UPCOMING TRAINS", COLOR_GREY, 1);
    return;
  }
  renderArrivalRow(fb, row.y, arrival, state);
}

function renderStatusIconLine(fb, row, state) {
  const color = state.status?.severity === "error" ? COLOR_RED : COLOR_AMBER;
  const text = state.status?.icon ?? "!";
  drawText(fb, Math.floor(MATRIX_WIDTH / 2 - textWidth(text, 1) / 2), row.y, text, color, 1);
}

function renderStatusMessageLine(fb, row, state) {
  const text = state.status?.message ?? "";
  const w = textWidth(text, 1);
  const x = Math.max(0, Math.floor((MATRIX_WIDTH - w) / 2));
  drawText(fb, x, row.y, text, COLOR_WHITE, 1);
}

function renderStatusSubmessageLine(fb, row, state) {
  const text = state.status?.submessage ?? "";
  const w = textWidth(text, 1);
  const x = Math.max(0, Math.floor((MATRIX_WIDTH - w) / 2));
  drawText(fb, x, row.y, text, COLOR_GREY, 1);
}

const ROW_RENDERERS = {
  station_header: renderStationHeader,
  arrival_line: renderArrivalLine,
  single_train_header: renderSingleTrainHeader,
  single_train_countdown: renderSingleTrainCountdown,
  clock_time: renderClockTime,
  clock_date: renderClockDate,
  next_train_line: renderNextTrainLine,
  status_icon_line: renderStatusIconLine,
  status_message_line: renderStatusMessageLine,
  status_submessage_line: renderStatusSubmessageLine,
};

// Renders `state` using the named layout (from layouts.json) into frame buffer `fb`.
// Pure function of (fb contents aside): same inputs always produce the same pixels.
export function renderFrame(fb, state, layout) {
  clearFrameBuffer(fb);
  if (!layout) return fb;
  for (const row of layout.rows) {
    const renderer = ROW_RENDERERS[row.type];
    if (renderer) renderer(fb, row, state);
  }
  return fb;
}

// Browser-preview only - the physical panel's brightness is controlled
// entirely by the hardware driver's PWM register (src/display/hub75_driver.cpp),
// which this has no effect on. A plain linear `fb[i] * brightness01` made the
// canvas preview go unreadably dark (e.g. can't make out clock digits) at low
// slider values; floor the dim at MIN_VISIBLE_FACTOR so lowering the slider
// still visibly dims the preview "for effect" without losing legibility.
const MIN_VISIBLE_FACTOR = 0.45;

export function applyBrightness(fb, brightness01) {
  const out = new Uint8ClampedArray(fb.length);
  const factor = MIN_VISIBLE_FACTOR + (1 - MIN_VISIBLE_FACTOR) * brightness01;
  for (let i = 0; i < fb.length; i++) out[i] = fb[i] * factor;
  return out;
}
