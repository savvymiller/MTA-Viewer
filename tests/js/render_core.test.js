import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { fileURLToPath } from "node:url";
import path from "node:path";

import {
  createFrameBuffer,
  renderFrame,
  getPixel,
  MATRIX_WIDTH,
  MATRIX_HEIGHT,
} from "../../data/render_core.js";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const FIXTURES_DIR = path.join(__dirname, "..", "fixtures", "pixels");
const layouts = JSON.parse(readFileSync(path.join(__dirname, "..", "..", "data", "layouts.json"), "utf8"));

function loadFixtures() {
  return readdirSync(FIXTURES_DIR)
    .filter((f) => f.endsWith(".json"))
    .map((f) => ({ file: f, data: JSON.parse(readFileSync(path.join(FIXTURES_DIR, f), "utf8")) }));
}

for (const { file, data } of loadFixtures()) {
  test(`pixel fixture: ${file} - ${data.description}`, () => {
    const layout = layouts[data.layout_id];
    assert.ok(layout, `layout ${data.layout_id} must exist in data/layouts.json`);

    const fb = createFrameBuffer();
    renderFrame(fb, data.state, layout);

    if (data.all_zero) {
      assert.ok(fb.every((v) => v === 0), "expected an all-black frame");
    }

    for (const check of data.checks ?? []) {
      const actual = getPixel(fb, check.x, check.y);
      assert.deepEqual(
        [...actual],
        check.rgb,
        `pixel (${check.x},${check.y}) expected ${check.rgb} got [${actual}] - ${check.note ?? ""}`
      );
    }

    if (data.checks_any_lit) {
      const { x_range, y_range } = data.checks_any_lit;
      let anyLit = false;
      for (let y = y_range[0]; y <= y_range[1]; y++) {
        for (let x = x_range[0]; x <= x_range[1]; x++) {
          const [r, g, b] = getPixel(fb, x, y);
          if (r > 2 || g > 2 || b > 2) anyLit = true;
        }
      }
      assert.ok(anyLit, `expected at least one lit pixel in x${x_range}/y${y_range} - ${data.checks_any_lit.note ?? ""}`);
    }
  });
}

test("frame buffer dimensions are exactly 64x32 (hardware-accurate, not upscaled)", () => {
  const fb = createFrameBuffer();
  assert.equal(MATRIX_WIDTH, 64);
  assert.equal(MATRIX_HEIGHT, 32);
  assert.equal(fb.length, 64 * 32 * 3);
});

test("renderFrame is deterministic for identical inputs", () => {
  const layout = layouts.arrival_board;
  const state = { station: { name: "TIMES SQ" }, arrivals: [{ route: "N", destination: "ASTORIA", minutes: 3 }] };
  const fb1 = renderFrame(createFrameBuffer(), state, layout);
  const fb2 = renderFrame(createFrameBuffer(), state, layout);
  assert.deepEqual([...fb1], [...fb2]);
});

test("unknown route id falls back to grey bullet instead of throwing", () => {
  const layout = layouts.arrival_board;
  const state = { station: { name: "" }, arrivals: [{ route: "ZZZ", destination: "X", minutes: 1 }] };
  assert.doesNotThrow(() => renderFrame(createFrameBuffer(), state, layout));
});
