#include "gtfs/arrivals_service.h"

#include <esp_heap_caps.h>
#include <time.h>

#include <string.h>

#include "config/station_db.h"
#include "gtfs/gtfs_parser.h"
#include "net/gtfs_feeds.h"
#include "net/mta_client.h"

namespace gtfs_service {

namespace {

// Real recorded feeds (tests/fixtures/gtfs/*.pb) were 49-65KB; this leaves
// generous headroom for a busier feed without growing unbounded.
constexpr size_t kFeedBufferSize = 256 * 1024;
constexpr int kMaxFeedsPerRequest = net::FEED_COUNT;  // worst case: every feed, for a multi-division complex
constexpr int kMaxStopIds = 16;
constexpr int kMaxDecodedPerFeed = gtfs::MAX_DECODED_EVENTS;
constexpr int kMaxCombinedEvents = kMaxDecodedPerFeed * 4;  // generous; buildArrivals bounds its own output separately

void appendUniqueFeedUrl(const char* url, const char* urls[], int* count) {
  if (!url) return;
  for (int i = 0; i < *count; i++) {
    if (strcmp(urls[i], url) == 0) return;
  }
  if (*count < kMaxFeedsPerRequest) urls[(*count)++] = url;
}

const char* feedNameForUrl(const char* url) {
  for (int i = 0; i < net::FEED_COUNT; i++) {
    if (strcmp(net::FEEDS[i].url, url) == 0) return net::FEEDS[i].name;
  }
  return "?";
}

}  // namespace

ArrivalsResult fetchArrivals(const char* complexId, const char* const* routes, int routeCount,
                             char direction, int limit) {
  ArrivalsResult result;

  char stopIds[kMaxStopIds][gtfs::STOP_ID_LEN];
  int stopIdCount = stations::targetStopIds(complexId, routes, routeCount, direction, stopIds, kMaxStopIds);
  if (stopIdCount == 0) {
    snprintf(result.errorMessage, sizeof(result.errorMessage), "no matching stops for this station/route selection");
    return result;
  }
  const char* stopIdPtrs[kMaxStopIds];
  for (int i = 0; i < stopIdCount; i++) stopIdPtrs[i] = stopIds[i];

  const char* feedUrls[kMaxFeedsPerRequest];
  int feedUrlCount = 0;
  for (int i = 0; i < routeCount; i++) {
    appendUniqueFeedUrl(net::feedUrlForRoute(routes[i]), feedUrls, &feedUrlCount);
  }
  if (feedUrlCount == 0) {
    snprintf(result.errorMessage, sizeof(result.errorMessage), "no routes resolved to a known feed");
    return result;
  }

  // All of this function's genuinely large buffers are heap_caps_malloc'd
  // from PSRAM rather than declared as local (stack) arrays. This isn't just
  // style: `combined` alone is 256 * sizeof(RawEvent) = 24,576 bytes, and
  // `decoded` adds another ~2.5KB on top, inside a loop frame - confirmed on
  // physical hardware to overflow the network task's stack (a "Stack canary
  // watchpoint triggered (network)" panic, then a worse "Double exception"
  // once the stack was already corrupted) regardless of how large that
  // task's stack was made, because these two arrays alone exceeded it. See
  // docs/ARCHITECTURE.md.
  uint8_t* feedBuffer = static_cast<uint8_t*>(heap_caps_malloc(kFeedBufferSize, MALLOC_CAP_SPIRAM));
  size_t decodeScratchSize = gtfs::decodedFeedMessageSize();
  void* decodeScratch = heap_caps_malloc(decodeScratchSize, MALLOC_CAP_SPIRAM);
  auto* combined = static_cast<gtfs::RawEvent*>(
      heap_caps_malloc(sizeof(gtfs::RawEvent) * kMaxCombinedEvents, MALLOC_CAP_SPIRAM));
  auto* decoded = static_cast<gtfs::DecodedStopEvent*>(
      heap_caps_malloc(sizeof(gtfs::DecodedStopEvent) * kMaxDecodedPerFeed, MALLOC_CAP_SPIRAM));
  if (!feedBuffer || !decodeScratch || !combined || !decoded) {
    snprintf(result.errorMessage, sizeof(result.errorMessage), "out of PSRAM for feed decode buffers");
    if (feedBuffer) heap_caps_free(feedBuffer);
    if (decodeScratch) heap_caps_free(decodeScratch);
    if (combined) heap_caps_free(combined);
    if (decoded) heap_caps_free(decoded);
    return result;
  }

  int combinedCount = 0;
  int feedsFailed = 0;
  char failedFeedNames[128] = "";

  for (int f = 0; f < feedUrlCount; f++) {
    int bytesRead = net::fetchFeed(feedUrls[f], feedBuffer, kFeedBufferSize);
    if (bytesRead <= 0) {
      feedsFailed++;
      strlcat(failedFeedNames, feedNameForUrl(feedUrls[f]), sizeof(failedFeedNames));
      strlcat(failedFeedNames, " ", sizeof(failedFeedNames));
      continue;
    }

    long feedTimestamp = 0;
    int n = gtfs::decodeFeedAndExtractEvents(feedBuffer, bytesRead, decodeScratch, decodeScratchSize,
                                              stopIdPtrs, stopIdCount, decoded, kMaxDecodedPerFeed, &feedTimestamp);
    if (n < 0) {
      feedsFailed++;
      strlcat(failedFeedNames, feedNameForUrl(feedUrls[f]), sizeof(failedFeedNames));
      strlcat(failedFeedNames, " ", sizeof(failedFeedNames));
      continue;
    }

    for (int i = 0; i < n && combinedCount < kMaxCombinedEvents; i++) {
      gtfs::RawEvent& out = combined[combinedCount];
      strncpy(out.route, decoded[i].route, sizeof(out.route) - 1);
      out.direction = decoded[i].direction;
      out.arrival_epoch = decoded[i].arrival_epoch;
      out.departure_epoch = decoded[i].departure_epoch;

      // destination_stop_id is a raw GTFS stop ID (e.g. "142S"); strip the
      // N/S suffix to get the parent ID the station DB indexes by.
      char parentId[gtfs::STOP_ID_LEN];
      strncpy(parentId, decoded[i].destination_stop_id, sizeof(parentId) - 1);
      parentId[sizeof(parentId) - 1] = '\0';
      size_t plen = strlen(parentId);
      if (plen > 0 && (parentId[plen - 1] == 'N' || parentId[plen - 1] == 'S')) {
        parentId[plen - 1] = '\0';
      }
      strncpy(out.destination, stations::lookupStopName(parentId), sizeof(out.destination) - 1);
      combinedCount++;
    }
  }

  heap_caps_free(feedBuffer);
  heap_caps_free(decodeScratch);
  heap_caps_free(decoded);

  if (combinedCount == 0 && feedsFailed == feedUrlCount) {
    heap_caps_free(combined);
    snprintf(result.errorMessage, sizeof(result.errorMessage), "all %d feed(s) failed to fetch/decode", feedUrlCount);
    return result;
  }

  char directionFilter = (direction == 'B') ? '\0' : direction;
  int boundedLimit = limit > 3 ? 3 : limit;
  result.arrivalCount = gtfs::buildArrivals(combined, combinedCount, routes, routeCount, directionFilter,
                                             time(nullptr), result.arrivals, boundedLimit);
  heap_caps_free(combined);
  result.ok = true;
  // Non-fatal: some feeds failed but at least one succeeded, so this is
  // still "live" data - just potentially missing routes served by the
  // failed feed(s). Previously invisible (the response just silently had
  // fewer routes than configured, with no indication anything went wrong).
  if (feedsFailed > 0) {
    snprintf(result.errorMessage, sizeof(result.errorMessage),
             "%d/%d feeds failed (%s)- some routes may be missing this cycle",
             feedsFailed, feedUrlCount, failedFeedNames);
  }
  return result;
}

}  // namespace gtfs_service
