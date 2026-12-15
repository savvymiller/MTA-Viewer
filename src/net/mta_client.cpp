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
    uint32_t deadline = millis() + kConnectTimeoutMs;
    while (http.connected() && totalRead < bufferSize && millis() < deadline) {
      size_t avail = stream->available();
      if (avail == 0) {
        delay(10);
        continue;
      }
      size_t toRead = avail < (bufferSize - totalRead) ? avail : (bufferSize - totalRead);
      int n = stream->readBytes(buffer + totalRead, toRead);
      if (n <= 0) break;
      totalRead += n;
      if (contentLength > 0 && totalRead >= static_cast<size_t>(contentLength)) break;
    }
    http.end();

    if (totalRead > 0) return static_cast<int>(totalRead);
    // zero bytes read is treated as a transient failure worth retrying
  }
  return -1;
}

}  // namespace net
