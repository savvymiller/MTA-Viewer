#include "display/hub75_driver.h"

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "pin_map.h"

namespace display {

namespace {
// Never drive the panel at full 255 - that's a lot of simultaneous current
// draw on a 5V supply sized for typical use, not a worst-case all-white
// frame. Matches the "safe brightness limits" firmware requirement.
constexpr uint8_t kMaxSafeBrightness = 220;
}  // namespace

bool Hub75Driver::begin() {
  HUB75_I2S_CFG::i2s_pins pins = {
      PIN_HUB75_R1, PIN_HUB75_G1, PIN_HUB75_B1, PIN_HUB75_R2, PIN_HUB75_G2, PIN_HUB75_B2,
      PIN_HUB75_A,  PIN_HUB75_B,  PIN_HUB75_C,  PIN_HUB75_D,  PIN_HUB75_E,
      PIN_HUB75_LAT, PIN_HUB75_OE, PIN_HUB75_CLK,
  };
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN_LENGTH, pins);
  cfg.driver = HUB75_I2S_CFG::FM6126A;  // confirmed panel driver chip, see include/pin_map.h
  cfg.clkphase = PANEL_CLKPHASE;

  auto* dma_display = new MatrixPanel_I2S_DMA(cfg);
  if (!dma_display->begin()) {
    delete dma_display;
    panel_ = nullptr;
    return false;
  }
  dma_display->setBrightness8(kMaxSafeBrightness);
  dma_display->clearScreen();
  panel_ = dma_display;
  return true;
}

void Hub75Driver::show(const FrameBuffer& fb, uint8_t brightness255) {
  if (!panel_) return;
  auto* dma_display = static_cast<MatrixPanel_I2S_DMA*>(panel_);

  uint8_t clamped = brightness255 > kMaxSafeBrightness ? kMaxSafeBrightness : brightness255;
  dma_display->setBrightness8(clamped);

  for (int y = 0; y < MATRIX_HEIGHT; y++) {
    for (int x = 0; x < MATRIX_WIDTH; x++) {
      RGB px = fb.getPixel(x, y);
      dma_display->drawPixelRGB888(x, y, px.r, px.g, px.b);
    }
  }
}

}  // namespace display
