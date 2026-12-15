// Native-host tests for src/gtfs/gtfs_parser.cpp. Includes a real decode
// against the same recorded fixtures tests/python/test_gtfs_decode.py uses
// (tests/fixtures/gtfs/*.pb) - cross-validating the Python and C++ decoders
// against identical real-world bytes, per docs/ARCHITECTURE.md.
#include "doctest.h"
#include "gtfs/gtfs_parser.h"

#include <pb_encode.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "gtfs-realtime.pb.h"

using namespace gtfs;

namespace {

std::vector<uint8_t> readFile(const char* path) {
  FILE* f = fopen(path, "rb");
  REQUIRE(f != nullptr);
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  std::vector<uint8_t> buf(size);
  fread(buf.data(), 1, size, f);
  fclose(f);
  return buf;
}

std::vector<uint8_t> encode(const transit_realtime_FeedMessage& msg) {
  std::vector<uint8_t> buf(4096);
  pb_ostream_t stream = pb_ostream_from_buffer(buf.data(), buf.size());
  bool ok = pb_encode(&stream, transit_realtime_FeedMessage_fields, &msg);
  REQUIRE(ok);
  buf.resize(stream.bytes_written);
  return buf;
}

transit_realtime_FeedMessage makeBaseMessage(long timestamp) {
  transit_realtime_FeedMessage msg = transit_realtime_FeedMessage_init_zero;
  strcpy(msg.header.gtfs_realtime_version, "1.0");  // required field, no has_ flag
  msg.header.has_timestamp = true;
  msg.header.timestamp = timestamp;
  return msg;
}

transit_realtime_FeedEntity& addEntity(transit_realtime_FeedMessage& msg, const char* id) {
  auto& e = msg.entity[msg.entity_count++];
  e = transit_realtime_FeedEntity_init_zero;
  strncpy(e.id, id, sizeof(e.id) - 1);
  e.has_trip_update = true;
  return e;
}

void addStop(transit_realtime_TripUpdate& tu, const char* stopId, long arrival, long departure,
             bool skipped = false) {
  auto& stu = tu.stop_time_update[tu.stop_time_update_count++];
  stu = transit_realtime_TripUpdate_StopTimeUpdate_init_zero;
  strncpy(stu.stop_id, stopId, sizeof(stu.stop_id) - 1);
  stu.has_stop_id = true;
  if (arrival >= 0) {
    stu.has_arrival = true;
    stu.arrival.has_time = true;
    stu.arrival.time = arrival;
  }
  if (departure >= 0) {
    stu.has_departure = true;
    stu.departure.has_time = true;
    stu.departure.time = departure;
  }
  if (skipped) {
    stu.has_schedule_relationship = true;
    stu.schedule_relationship = transit_realtime_TripUpdate_StopTimeUpdate_ScheduleRelationship_SKIPPED;
  }
}

}  // namespace

TEST_CASE("decodes a real recorded feed and finds events at a known stop") {
  auto bytes = readFile("tests/fixtures/gtfs/numbered.pb");

  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[MAX_DECODED_EVENTS];
  const char* targets[] = {"127N", "127S"};  // Times Sq, IRT Broadway-7Ave platform
  long feedTimestamp = 0;

  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 2, events, MAX_DECODED_EVENTS, &feedTimestamp);

  REQUIRE(n > 0);
  CHECK(feedTimestamp > 1700000000L);  // sane recent-ish unix timestamp
  for (int i = 0; i < n; i++) {
    CHECK(strlen(events[i].route) > 0);
    CHECK((events[i].direction == 'N' || events[i].direction == 'S'));
    CHECK(events[i].arrival_epoch >= 0);
  }
}

TEST_CASE("decode failure on garbage bytes returns -1, not a crash") {
  uint8_t garbage[] = {0xFF, 0xFF, 0xFF, 0x00, 0x01};
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(garbage, sizeof(garbage), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  CHECK(n == -1);
}

TEST_CASE("canceled trip is excluded") {
  auto msg = makeBaseMessage(1000);
  auto& e = addEntity(msg, "e1");
  e.trip_update.trip.has_trip_id = true;
  strcpy(e.trip_update.trip.trip_id, "t1");
  e.trip_update.trip.has_route_id = true;
  strcpy(e.trip_update.trip.route_id, "1");
  e.trip_update.trip.has_schedule_relationship = true;
  e.trip_update.trip.schedule_relationship = transit_realtime_TripDescriptor_ScheduleRelationship_CANCELED;
  addStop(e.trip_update, "127N", 1060, 1060);

  auto bytes = encode(msg);
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  CHECK(n == 0);
}

TEST_CASE("missing prediction (no arrival or departure) is excluded") {
  auto msg = makeBaseMessage(1000);
  auto& e = addEntity(msg, "e1");
  e.trip_update.trip.has_route_id = true;
  strcpy(e.trip_update.trip.route_id, "1");
  addStop(e.trip_update, "127N", -1, -1);

  auto bytes = encode(msg);
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  CHECK(n == 0);
}

TEST_CASE("skipped stop is excluded") {
  auto msg = makeBaseMessage(1000);
  auto& e = addEntity(msg, "e1");
  e.trip_update.trip.has_route_id = true;
  strcpy(e.trip_update.trip.route_id, "1");
  addStop(e.trip_update, "127N", 1060, 1060, /*skipped=*/true);

  auto bytes = encode(msg);
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  CHECK(n == 0);
}

TEST_CASE("destination is the last stop in the trip's remaining stops") {
  auto msg = makeBaseMessage(1000);
  auto& e = addEntity(msg, "e1");
  e.trip_update.trip.has_route_id = true;
  strcpy(e.trip_update.trip.route_id, "1");
  addStop(e.trip_update, "127N", 1060, 1060);
  addStop(e.trip_update, "142N", 1200, 1200);
  addStop(e.trip_update, "201N", 1500, 1500);

  auto bytes = encode(msg);
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  REQUIRE(n == 1);
  CHECK(strcmp(events[0].destination_stop_id, "201N") == 0);
  CHECK(events[0].direction == 'N');
}

TEST_CASE("only requested stop IDs are extracted") {
  auto msg = makeBaseMessage(1000);
  auto& e = addEntity(msg, "e1");
  e.trip_update.trip.has_route_id = true;
  strcpy(e.trip_update.trip.route_id, "1");
  addStop(e.trip_update, "999N", 1060, 1060);

  auto bytes = encode(msg);
  std::vector<uint8_t> scratch(decodedFeedMessageSize());
  DecodedStopEvent events[8];
  const char* targets[] = {"127N"};
  int n = decodeFeedAndExtractEvents(bytes.data(), bytes.size(), scratch.data(), scratch.size(),
                                      targets, 1, events, 8, nullptr);
  CHECK(n == 0);
}
