#include "net/gtfs_feeds.h"

#include <string.h>

namespace net {

const FeedInfo FEEDS[FEED_COUNT] = {
    {"ace", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-ace"},
    {"bdfm", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-bdfm"},
    {"g", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-g"},
    {"jz", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-jz"},
    {"l", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-l"},
    {"nqrw", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-nqrw"},
    {"numbered", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs"},
    {"7", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-7"},
    {"si", "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/nyct%2Fgtfs-si"},
};

namespace {
struct RouteFeed {
  const char* route;
  const char* feedName;
};

const RouteFeed kRouteToFeed[] = {
    {"A", "ace"}, {"C", "ace"}, {"E", "ace"}, {"H", "ace"},
    {"B", "bdfm"}, {"D", "bdfm"}, {"F", "bdfm"}, {"M", "bdfm"},
    {"G", "g"},
    {"J", "jz"}, {"Z", "jz"},
    {"L", "l"},
    {"N", "nqrw"}, {"Q", "nqrw"}, {"R", "nqrw"}, {"W", "nqrw"},
    {"1", "numbered"}, {"2", "numbered"}, {"3", "numbered"}, {"4", "numbered"},
    {"5", "numbered"}, {"6", "numbered"}, {"6X", "numbered"}, {"GS", "numbered"}, {"FS", "numbered"},
    {"7", "7"}, {"7X", "7"},
    {"SI", "si"},
};
constexpr int kRouteToFeedCount = sizeof(kRouteToFeed) / sizeof(kRouteToFeed[0]);
}  // namespace

const char* feedUrlForRoute(const char* route) {
  const char* feedName = nullptr;
  for (int i = 0; i < kRouteToFeedCount; i++) {
    if (strcmp(kRouteToFeed[i].route, route) == 0) {
      feedName = kRouteToFeed[i].feedName;
      break;
    }
  }
  if (!feedName) return nullptr;
  for (int i = 0; i < FEED_COUNT; i++) {
    if (strcmp(FEEDS[i].name, feedName) == 0) return FEEDS[i].url;
  }
  return nullptr;
}

}  // namespace net
