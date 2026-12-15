// MTA GTFS-Realtime feed endpoints and the route -> feed mapping - the C++
// sibling of simulator/gtfs_feeds.py. Keep in sync if MTA ever changes these.
#pragma once

namespace net {

constexpr int FEED_COUNT = 9;

struct FeedInfo {
  const char* name;
  const char* url;
};

extern const FeedInfo FEEDS[FEED_COUNT];

// Returns the feed URL serving `route`, or nullptr if unknown.
const char* feedUrlForRoute(const char* route);

}  // namespace net
