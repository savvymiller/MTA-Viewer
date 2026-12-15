// Glue: wraps MatrixPanel_I2S_DMA for the confirmed Waveshare pin mapping
// (see include/pin_map.h). Unlike display/renderer.h, this file is firmware-
// only (ESP32/Arduino-specific) and is never compiled into [env:native].
#pragma once

#include <stdint.h>

#include "display/renderer.h"

namespace display {

class Hub75Driver {
 public:
  // Initializes the HUB75 panel. Returns false if allocation/init failed
  // (e.g. DMA memory exhaustion) - caller should treat that as a fatal boot
  // error (see docs/HARDWARE_CHECKLIST.md).
  bool begin();

  // Copies `fb` to the physical panel and sets overall brightness (0-255).
  // Safe brightness ceiling is enforced here, not trusted from caller input.
  void show(const FrameBuffer& fb, uint8_t brightness255);

 private:
  void* panel_ = nullptr;  // actually MatrixPanel_I2S_DMA*; opaque here so
                            // this header doesn't drag the HUB75 library's
                            // own headers into every file that includes it.
};

}  // namespace display
