// HUB75 GPIO mapping for the Waveshare ESP32-S3-RGB-Matrix controller.
//
// Confirmed directly from the manufacturer's bundled Arduino library source
// (platforms/esp32s3/esp32s3-default-pins.hpp, shipped with every example in
// https://github.com/waveshareteam/ESP32-S3-RGB-Matrix), not guessed or taken
// from docs prose (which omits the pinout entirely). Cross-checked against
// the bundled example sketch, which only overrides the E pin (to the same
// value as this default) and the panel driver type - i.e. Waveshare's own
// examples rely on these exact defaults. See docs/WIRING.md.
#pragma once

#define PIN_HUB75_R1 4
#define PIN_HUB75_G1 5
#define PIN_HUB75_B1 6
#define PIN_HUB75_R2 7
#define PIN_HUB75_G2 15
#define PIN_HUB75_B2 16
#define PIN_HUB75_A 18
#define PIN_HUB75_B 8
#define PIN_HUB75_C 3
#define PIN_HUB75_D 42
#define PIN_HUB75_E 9
#define PIN_HUB75_LAT 40
#define PIN_HUB75_OE 2
#define PIN_HUB75_CLK 41

// Panel driver chip for the Waveshare 64x32 P2.5 panel sold with this
// controller, per the manufacturer's example (HUB75_I2S_CFG::FM6126A).
// clkphase must be false for this driver (overriding the library default of
// true) - also taken directly from the example sketch.
#define PANEL_DRIVER_IS_FM6126A 1
#define PANEL_CLKPHASE false

#define PANEL_WIDTH 64
#define PANEL_HEIGHT 32
#define PANEL_CHAIN_LENGTH 1
