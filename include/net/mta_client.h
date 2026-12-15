// Glue: fetches a raw MTA GTFS-Realtime feed over HTTPS with real
// certificate verification, timeouts, and retry backoff. Arduino/ESP32-
// specific (WiFiClientSecure, HTTPClient) - never compiled into [env:native].
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace net {

// Fetches `url` into `buffer` (caller-owned, bounded - a response bigger
// than bufferSize fails rather than growing unbounded). Retries on
// transient failures (timeout, connection reset, 5xx) with exponential
// backoff, up to a fixed attempt cap (see mta_client.cpp) - never retries
// forever. A 4xx response is NOT retried (it won't succeed on retry).
//
// Returns the number of bytes written to `buffer`, or -1 on failure after
// exhausting retries.
int fetchFeed(const char* url, uint8_t* buffer, size_t bufferSize);

}  // namespace net
