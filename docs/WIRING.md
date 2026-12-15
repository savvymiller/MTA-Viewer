# Hardware Wiring

## Hardware

- Waveshare ESP32-S3-RGB-Matrix controller (ESP32-S3-N32R16: 32MB flash, 16MB octal PSRAM)
- Waveshare 64×32 P2.5 RGB HUB75 LED matrix panel (160×80mm)
- 5V power supply, sized for the panel (HUB75 64×32 panels can draw several amps at full
  white/full brightness - use the power supply Waveshare specifies for this panel, not a
  generic phone charger)

## Physical Connections

This controller board is sold specifically for driving a single HUB75 panel and has an
onboard HUB75 IDC connector with all 14 signal pins already routed to the GPIOs below -
**no manual GPIO-to-panel wiring is expected**. Physical setup should be:

1. Connect the panel to the controller's onboard HUB75 ribbon connector.
2. Connect 5V power to the panel (and/or the controller, per Waveshare's power-in
   diagram for this specific kit - confirm from the physical board silkscreen/manual once
   hardware is in hand, since this detail wasn't independently verifiable from the Mac).
3. Connect the controller to your Mac via USB-C for the first flash.

**This step (confirming the power-input topology matches what's assumed above) is on
`docs/HARDWARE_CHECKLIST.md` precisely because it couldn't be verified without the
physical board.**

## GPIO Pin Mapping (confirmed, not guessed)

Source: `platforms/esp32s3/esp32s3-default-pins.hpp`, bundled with every example in
Waveshare's own `ESP32-S3-RGB-Matrix` repository - read directly from the library source,
not reconstructed from documentation prose (which omits the pinout entirely). Cross-checked
against `01_SimpleTestShapes.ino`, which only overrides the `E` pin (to the same value as
the default) and the panel driver type, confirming Waveshare's own examples rely on exactly
these defaults. See `include/pin_map.h` for the corresponding firmware constants.

| HUB75 Signal | GPIO |
|---|---|
| R1 | 4 |
| G1 | 5 |
| B1 | 6 |
| R2 | 7 |
| G2 | 15 |
| B2 | 16 |
| A | 18 |
| B | 8 |
| C | 3 |
| D | 42 |
| E | 9 |
| LAT (STB) | 40 |
| OE | 2 |
| CLK | 41 |

## Panel Driver Chip

The bundled example configures `HUB75_I2S_CFG::FM6126A` as the driver type with
`clkphase = false` (overriding the library's default of `true`). This is the driver chip
for the specific 64×32 P2.5 panel Waveshare sells alongside this controller - if a
different panel is ever substituted, this may need to change (see
`src/display/hub75_driver.cpp`).

## Flagged Assumptions (verify against `docs/HARDWARE_CHECKLIST.md` once hardware arrives)

- FM6126A is actually the correct driver chip for the panel that ships with this kit.
- The onboard HUB75 connector really does pre-wire all 14 pins per the table above with no
  user wiring required.
- The power-input topology (where 5V actually connects) matches typical Waveshare kits of
  this type.
