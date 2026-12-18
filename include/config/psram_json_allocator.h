// An ArduinoJson Allocator that services allocations from PSRAM instead of
// the ESP32-S3's scarce internal SRAM (320KB total, much of it already
// claimed by the Wi-Fi/TCP stack). data/stations.json is ~90KB of JSON,
// which ArduinoJson's in-memory representation typically expands beyond
// (per-node overhead) - large enough that parsing/duplicating it in regular
// heap caused a real crash-and-reboot on physical hardware (confirmed via
// uptime dropping after hitting GET /api/stations - see docs/ARCHITECTURE.md).
// Any JsonDocument holding station data should use this allocator.
#pragma once

#include <ArduinoJson.h>
#include <esp_heap_caps.h>

namespace config {

class PsramJsonAllocator : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override {
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  }
  void deallocate(void* ptr) override { heap_caps_free(ptr); }
  void* reallocate(void* ptr, size_t new_size) override {
    return heap_caps_realloc(ptr, new_size, MALLOC_CAP_SPIRAM);
  }

  static ArduinoJson::Allocator* instance() {
    static PsramJsonAllocator allocator;
    return &allocator;
  }
};

}  // namespace config
