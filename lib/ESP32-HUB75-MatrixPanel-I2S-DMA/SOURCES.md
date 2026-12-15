# Vendored: ESP32-HUB75-MatrixPanel-I2S-DMA

Copied verbatim from the manufacturer's example bundle:

- Source: https://github.com/waveshareteam/ESP32-S3-RGB-Matrix
  (`example/arduino_v3.3.7/01_SimpleTestShapes/`)
- Fetched: 2026-12-15
- Upstream project: mrfaptastic/ESP32-HUB75-MatrixPanel-DMA (MIT licensed) -
  Waveshare bundles a copy per-example rather than depending on it via a
  package manager; this repo vendors Waveshare's exact copy (not a fresh pull
  from mrfaptastic upstream) specifically because Waveshare's copy is the one
  proven to work with this board's `esp32s3-default-pins.hpp` defaults and
  `platforms/esp32s3/` GDMA driver glue.

Requires `Adafruit GFX Library` + `Adafruit BusIO` (see platformio.ini
`lib_deps`) unless built with `-DNO_GFX`.

Do not hand-edit these files. If the pinout or driver behavior ever needs to
change, re-vendor from the same upstream example directory and re-diff.
