#include "doctest.h"
#include "gtfs/arrivals.h"

#include <cstring>

using namespace gtfs;

namespace {

RawEvent makeEvent(const char* route, char direction, long arrivalEpoch, const char* destination = "Dest") {
  RawEvent ev;
  strcpy(ev.route, route);
  ev.direction = direction;
  ev.arrival_epoch = arrivalEpoch;
  ev.departure_epoch = arrivalEpoch;
  strcpy(ev.destination, destination);
  return ev;
}

}  // namespace

TEST_CASE("sorts chronologically regardless of input order") {
  RawEvent events[] = {makeEvent("1", 'N', 1300), makeEvent("1", 'N', 1100)};
  Arrival out[8];
  int n = buildArrivals(events, 2, nullptr, 0, '\0', 1000, out, 8);
  REQUIRE(n == 2);
  CHECK(out[0].arrival_epoch == 1100);
  CHECK(out[1].arrival_epoch == 1300);
}

TEST_CASE("filters by route") {
  RawEvent events[] = {makeEvent("1", 'N', 1100), makeEvent("2", 'N', 1100)};
  const char* routes[] = {"2"};
  Arrival out[8];
  int n = buildArrivals(events, 2, routes, 1, '\0', 1000, out, 8);
  REQUIRE(n == 1);
  CHECK(strcmp(out[0].route, "2") == 0);
}

TEST_CASE("filters by direction") {
  RawEvent events[] = {makeEvent("1", 'N', 1100), makeEvent("1", 'S', 1100)};
  Arrival out[8];
  int n = buildArrivals(events, 2, nullptr, 0, 'S', 1000, out, 8);
  REQUIRE(n == 1);
  CHECK(out[0].direction == 'S');
  CHECK(strcmp(directionLabel(out[0].direction), "DOWNTOWN") == 0);
}

TEST_CASE("countdown rounds to nearest minute") {
  RawEvent events[] = {makeEvent("1", 'N', 1130)};  // 130s = 2.1667 min
  Arrival out[8];
  int n = buildArrivals(events, 1, nullptr, 0, '\0', 1000, out, 8);
  REQUIRE(n == 1);
  CHECK(out[0].minutes == 2);
}

TEST_CASE("countdown never negative even just past the grace window boundary") {
  RawEvent events[] = {makeEvent("1", 'N', 995)};  // 5s in the past
  Arrival out[8];
  int n = buildArrivals(events, 1, nullptr, 0, '\0', 1000, out, 8);
  REQUIRE(n == 1);
  CHECK(out[0].minutes == 0);
}

TEST_CASE("excludes far past artifacts") {
  RawEvent events[] = {makeEvent("1", 'N', 100)};
  Arrival out[8];
  int n = buildArrivals(events, 1, nullptr, 0, '\0', 1000, out, 8);
  CHECK(n == 0);
}

TEST_CASE("excludes far future noise") {
  RawEvent events[] = {makeEvent("1", 'N', 1000 + 3 * 60 * 60)};
  Arrival out[8];
  int n = buildArrivals(events, 1, nullptr, 0, '\0', 1000, out, 8);
  CHECK(n == 0);
}

TEST_CASE("missing prediction (no arrival or departure) is excluded") {
  RawEvent ev = makeEvent("1", 'N', -1);
  ev.departure_epoch = -1;
  Arrival out[8];
  int n = buildArrivals(&ev, 1, nullptr, 0, '\0', 1000, out, 8);
  CHECK(n == 0);
}

TEST_CASE("departure-only prediction is still usable") {
  RawEvent ev;
  strcpy(ev.route, "1");
  ev.direction = 'N';
  ev.arrival_epoch = -1;
  ev.departure_epoch = 1090;
  strcpy(ev.destination, "X");
  Arrival out[8];
  int n = buildArrivals(&ev, 1, nullptr, 0, '\0', 1000, out, 8);
  REQUIRE(n == 1);
  CHECK(out[0].arrival_epoch == 1090);
}

TEST_CASE("truncation to maxOutArrivals keeps the soonest, not input order") {
  // Deliberately out of order and more candidates than the output capacity,
  // to catch the bug class where truncation happens before sorting.
  RawEvent events[] = {
      makeEvent("1", 'N', 5000), makeEvent("1", 'N', 1000),
      makeEvent("1", 'N', 3000), makeEvent("1", 'N', 2000),
  };
  Arrival out[2];
  int n = buildArrivals(events, 4, nullptr, 0, '\0', 500, out, 2);
  REQUIRE(n == 2);
  CHECK(out[0].arrival_epoch == 1000);
  CHECK(out[1].arrival_epoch == 2000);
}
