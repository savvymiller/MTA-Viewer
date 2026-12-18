#include "net/mta_client.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "net/mta_root_ca.h"

namespace net {

namespace {
constexpr int kMaxAttempts = 3;
constexpr uint32_t kBaseBackoffMs = 500;
constexpr uint32_t kConnectTimeoutMs = 8000;
// Separate from kConnectTimeoutMs on purpose: this is an INACTIVITY timeout
// for the body-read phase (reset on every byte received), not a fixed total
// duration. A real ~50-65KB feed over home Wi-Fi + TLS, especially when
// several feeds are fetched back-to-back for a multi-division station
// complex, can legitimately take longer than 8s without actually being
// stalled - confirmed on physical hardware as the cause of inconsistent,
// randomly-missing routes (see docs/ARCHITECTURE.md): a shared fixed 8s
// deadline cut slow-but-progressing downloads off mid-stream, and the
// truncated result was silently accepted as success (see below).
constexpr uint32_t kReadInactivityTimeoutMs = 8000;
}  // namespace

int fetchFeed(const char* url, uint8_t* buffer, size_t bufferSize) {
  for (int attempt = 0; attempt < kMaxAttempts; attempt++) {
    if (attempt > 0) {
      uint32_t backoff = kBaseBackoffMs << (attempt - 1);  // 500ms, 1000ms, ...
      delay(backoff);
    }

    WiFiClientSecure client;
    client.setCACert(MTA_ROOT_CA_PEM);
    client.setTimeout(kConnectTimeoutMs);

    HTTPClient http;
    http.setConnectTimeout(kConnectTimeoutMs);
    http.setTimeout(kConnectTimeoutMs);
    if (!http.begin(client, url)) {
      continue;  // malformed URL or TLS context setup failure - retry won't help a malformed URL, but begin() failures here are rare/transient in practice
    }

    int status = http.GET();
    if (status != HTTP_CODE_OK) {
      http.end();
      if (status >= 400 && status < 500) return -1;  // client error, retrying won't help
      continue;  // timeout (negative status), 5xx, etc. - worth retrying
    }

    int contentLength = http.getSize();
    if (contentLength > static_cast<int>(bufferSize)) {
      http.end();
      return -1;  // response too large for the caller's bounded buffer
    }

    WiFiClient* stream = http.getStreamPtr();
    size_t totalRead = 0;
    uint32_t lastProgressMs = millis();
    while (http.connected() && totalRead < bufferSize) {
      if (millis() - lastProgressMs > kReadInactivityTimeoutMs) break;  // genuinely stalled, not just slow
      size_t avail = stream->available();
      if (avail == 0) {
        delay(10);
        continue;
      }
      size_t toRead = avail < (bufferSize - totalRead) ? avail : (bufferSize - totalRead);
      int n = stream->readBytes(buffer + totalRead, toRead);
      if (n <= 0) break;
      totalRead += n;
      lastProgressMs = millis();
      if (contentLength > 0 && totalRead >= static_cast<size_t>(contentLength)) break;
    }
    http.end();

    // A truncated response (fewer bytes than the server promised) is NOT a
    // success - it previously was, and decoding a cut-off protobuf buffer
    // silently yielded an unpredictable, incomplete subset of entities
    // rather than a clean failure. Only trust totalRead on its own when the
    // server didn't give us a length to check against (e.g. chunked).
    bool complete = contentLength <= 0 || totalRead >= static_cast<size_t>(contentLength);
    if (totalRead > 0 && complete) return static_cast<int>(totalRead);
    // else: zero bytes, or a truncated read - both treated as transient and retried
  }
  return -1;
}

}  // namespace net
