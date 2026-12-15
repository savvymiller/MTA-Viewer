#include "gtfs/arrivals.h"

#include <algorithm>
#include <cstring>

namespace gtfs {

const char* directionLabel(char direction) {
  switch (direction) {
    case 'N': return "UPTOWN";
    case 'S': return "DOWNTOWN";
    default: return "";
  }
}

namespace {

bool routeMatches(const char* route, const char* const* routeFilter, int routeFilterCount) {
  if (routeFilterCount == 0) return true;
  for (int i = 0; i < routeFilterCount; i++) {
    if (strcmp(route, routeFilter[i]) == 0) return true;
  }
  return false;
}

}  // namespace

int buildArrivals(const RawEvent* events, int eventCount,
                   const char* const* routeFilter, int routeFilterCount,
                   char directionFilter, long nowEpoch,
                   Arrival* outArrivals, int maxOutArrivals) {
  // Filter into a bounded scratch buffer first, then sort and truncate - NOT
  // the other way around. Truncating during the filter pass would keep
  // whichever N matches appear first in the (arbitrarily-ordered) input,
  // which isn't necessarily the N soonest arrivals.
  constexpr int kMaxCandidates = 64;  // far more than one station ever has in-flight
  Arrival candidates[kMaxCandidates];
  int count = 0;

  for (int i = 0; i < eventCount && count < kMaxCandidates; i++) {
    const RawEvent& ev = events[i];

    if (!routeMatches(ev.route, routeFilter, routeFilterCount)) continue;
    if (directionFilter != '\0' && ev.direction != directionFilter) continue;

    long predicted = ev.arrival_epoch >= 0 ? ev.arrival_epoch : ev.departure_epoch;
    if (predicted < 0) continue;  // no usable prediction at all

    long delta = predicted - nowEpoch;
    if (delta < -MAX_PAST_SECONDS || delta > MAX_FUTURE_SECONDS) continue;

    Arrival& out = candidates[count];
    strncpy(out.route, ev.route, sizeof(out.route) - 1);
    out.route[sizeof(out.route) - 1] = '\0';
    out.direction = ev.direction;
    strncpy(out.destination, ev.destination, sizeof(out.destination) - 1);
    out.destination[sizeof(out.destination) - 1] = '\0';
    out.arrival_epoch = predicted;
    long minutes = (delta + 30) / 60;  // round to nearest minute, matching Python's round()
    out.minutes = minutes < 0 ? 0 : static_cast<int>(minutes);
    count++;
  }

  std::sort(candidates, candidates + count,
            [](const Arrival& a, const Arrival& b) { return a.arrival_epoch < b.arrival_epoch; });

  int outCount = count < maxOutArrivals ? count : maxOutArrivals;
  for (int i = 0; i < outCount; i++) outArrivals[i] = candidates[i];
  return outCount;
}

}  // namespace gtfs
