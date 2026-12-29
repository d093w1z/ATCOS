#include <gtest/gtest.h>

#include <atomic>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "core/feed.hpp"

using namespace std::chrono_literals;

namespace
{
// Trimmed adsb.lol response: one airborne aircraft, one on the ground, one without
// position, one not heard from for over a minute
const char* kAdsbLolBody = R"({
  "now": 1798128514500, "total": 3, "msg": "No error",
  "ac": [
    {"hex": "407131", "flight": "VIR117F ", "t": "B789", "alt_baro": 12225, "gs": 392.8,
     "track": 212.84, "baro_rate": 1440, "lat": 51.170872, "lon": -1.124496, "seen_pos": 0.5},
    {"hex": "42592e", "flight": "SQB09   ", "alt_baro": "ground", "gs": 0.0,
     "lat": 51.28, "lon": -0.77, "seen_pos": 1.0},
    {"hex": "4ca7b2", "alt_baro": 3000, "gs": 200.0, "track": 90.0},
    {"hex": "4ca7b3", "alt_baro": 3000, "gs": 200.0, "track": 90.0, "lat": 51.0, "lon": 0.0,
     "seen_pos": 95.0}
  ]})";

// adsb.fi: seconds, list under "aircraft", no vertical rate, no callsign
const char* kAdsbFiBody = R"({
  "now": 1798129760.0, "resultCount": 1,
  "aircraft": [
    {"hex": "~2a1b3c", "alt_baro": 4000, "gs": 180.0, "track": 270.0,
     "lat": 51.4, "lon": -0.3, "seen_pos": 2.0}
  ]})";
}  // namespace

TEST(Readsb, ParsesAirborneAircraftOnly)
{
    const FeedSnapshot snap = ParseReadsb(kAdsbLolBody);
    EXPECT_DOUBLE_EQ(snap.now, 1798128514.5);
    ASSERT_EQ(snap.reports.size(), 1u);
    const TrafficReport& r = snap.reports[0];
    EXPECT_EQ(r.icao24, "407131");
    EXPECT_EQ(r.callsign, "VIR117F");
    EXPECT_EQ(r.type, "B789");
    EXPECT_DOUBLE_EQ(r.time, 1798128514.0);  // now - seen_pos
    EXPECT_NEAR(r.position.lat, 51.170872, 1e-9);
    EXPECT_FLOAT_EQ(r.altitudeFt, 12225.f);
    EXPECT_NEAR(r.groundSpeedKt, 392.8f, 1e-3f);
    EXPECT_NEAR(r.trackDeg, 212.84f, 1e-3f);
    EXPECT_FLOAT_EQ(r.verticalRateFpm, 1440.f);
}

TEST(Readsb, AcceptsAdsbFiShape)
{
    const FeedSnapshot snap = ParseReadsb(kAdsbFiBody);
    EXPECT_DOUBLE_EQ(snap.now, 1798129760.0);
    ASSERT_EQ(snap.reports.size(), 1u);
    EXPECT_EQ(snap.reports[0].icao24, "~2a1b3c");
    EXPECT_TRUE(snap.reports[0].callsign.empty());
    EXPECT_FLOAT_EQ(snap.reports[0].verticalRateFpm, 0.f);
    EXPECT_DOUBLE_EQ(snap.reports[0].time, 1798129758.0);
}

TEST(Readsb, RepeatSightingKeepsItsTime)
{
    // The same report polled 3.2 s later: server time and age both moved on
    const auto first = ParseReadsb(kAdsbFiBody).reports.at(0);
    std::string later = kAdsbFiBody;
    later.replace(later.find("1798129760.0"), 12, "1798129763.2");
    later.replace(later.find("\"seen_pos\": 2.0"), 15, "\"seen_pos\": 5.2");
    EXPECT_DOUBLE_EQ(ParseReadsb(later).reports.at(0).time, first.time);
}

TEST(Readsb, ThrowsOnMalformedBody)
{
    EXPECT_ANY_THROW((void)ParseReadsb("<html>rate limited</html>"));
    EXPECT_ANY_THROW((void)ParseReadsb(R"({"ac": []})"));  // no "now"
}

TEST(FeedProvider, BuildsAreaQueries)
{
    const auto lol = MakeFeedProvider("adsb.lol", {51.4706, -0.4619}, 40.f);
    ASSERT_TRUE(lol);
    EXPECT_EQ(lol->url, "https://api.adsb.lol/v2/point/51.4706/-0.4619/40");
    EXPECT_NE(lol->attribution.find("ODbL"), std::string::npos);

    const auto fi = MakeFeedProvider("adsb.fi", {51.4706, -0.4619}, 900.f);
    ASSERT_TRUE(fi);
    EXPECT_EQ(fi->url, "https://opendata.adsb.fi/api/v2/lat/51.4706/lon/-0.4619/dist/250");

    EXPECT_FALSE(MakeFeedProvider("example.com", {}, 40.f));
}

TEST(LiveFeed, DeliversReportsAndRecoversFromErrors)
{
    std::atomic<int> calls{0};
    LiveFeed feed(
        [&calls]() -> std::string {
            if (calls++ == 0) throw std::runtime_error("HTTP 429");
            return kAdsbLolBody;
        },
        5ms);

    std::vector<TrafficReport> got;
    for (int i = 0; i < 400 && got.empty(); ++i)
    {
        std::this_thread::sleep_for(5ms);
        got = feed.Drain();
    }
    ASSERT_FALSE(got.empty());
    EXPECT_EQ(got[0].icao24, "407131");

    const LiveFeed::Status status = feed.GetStatus();
    EXPECT_GE(status.successes, 1);
    EXPECT_TRUE(status.lastError.empty());
    EXPECT_GT(status.lastSuccess, 0.0);
}

TEST(LiveFeed, ReportsFetchError)
{
    LiveFeed feed([]() -> std::string { throw std::runtime_error("no route to host"); }, 5ms);
    for (int i = 0; i < 400 && feed.GetStatus().lastError.empty(); ++i)
        std::this_thread::sleep_for(5ms);
    EXPECT_EQ(feed.GetStatus().lastError, "no route to host");
    EXPECT_EQ(feed.GetStatus().successes, 0);
}

TEST(LiveFeed, StopsPromptlyWithLongInterval)
{
    const auto start = std::chrono::steady_clock::now();
    {
        LiveFeed feed([] { return std::string(kAdsbFiBody); }, 1h);
        std::this_thread::sleep_for(10ms);
    }
    EXPECT_LT(std::chrono::steady_clock::now() - start, 2s);
}

TEST(TrafficSource, ReplayAdvancesAtSpeedAndLoops)
{
    std::istringstream file(
        "# ref EGLL 51.47 -0.46\n"
        "100.0 aaa000 - - 51.4 -0.5 4000 210.0 270.0 0\n"
        "110.0 aaa000 - - 51.4 -0.6 4000 210.0 270.0 0\n");
    TrafficSource source(*ReplaySource::Load(file), 5.f);
    EXPECT_FALSE(source.IsLive());
    EXPECT_EQ(source.Name(), "EGLL");

    bool restarted = false;
    EXPECT_EQ(source.Poll(1.f, restarted).size(), 1u);  // t = 5 s
    EXPECT_EQ(source.Poll(1.f, restarted).size(), 1u);  // t = 10 s
    EXPECT_DOUBLE_EQ(source.Clock(), 10.0);
    EXPECT_FALSE(restarted);

    // Past the end (plus the extrapolation time) it starts again
    (void)source.Poll(5.f, restarted);
    EXPECT_TRUE(restarted);
    EXPECT_DOUBLE_EQ(source.Clock(), 0.0);
}

TEST(TrafficSource, ReplaySeeksAndChangesSpeed)
{
    std::istringstream file(
        "# ref EGLL 51.47 -0.46\n"
        "100.0 aaa000 - - 51.4 -0.5 4000 210.0 270.0 0\n"
        "130.0 aaa000 - - 51.4 -0.6 4000 210.0 270.0 0\n"
        "160.0 aaa000 - - 51.4 -0.7 4000 210.0 270.0 0\n");
    TrafficSource source(*ReplaySource::Load(file), 1.f);
    bool restarted = false;
    EXPECT_EQ(source.Poll(1.f, restarted).size(), 1u);  // the t = 0 report

    // Forward to 45 s: the next poll restarts the tracks with the report from 30 s (within
    // the extrapolation time), not the one from 0 s
    source.Seek(45.0);
    auto reports = source.Poll(0.f, restarted);
    EXPECT_TRUE(restarted);
    ASSERT_EQ(reports.size(), 1u);
    EXPECT_DOUBLE_EQ(reports[0].time, 30.0);

    // Back past the start is clamped to 0, and the speed applies from the next poll
    source.Seek(-30.0);
    source.SetSpeed(4.f);
    reports = source.Poll(1.f, restarted);
    EXPECT_TRUE(restarted);
    EXPECT_DOUBLE_EQ(source.Clock(), 4.0);
    EXPECT_EQ(reports.size(), 1u);
    (void) source.Poll(0.f, restarted);
    EXPECT_FALSE(restarted);
}

namespace
{
const char* kOpenSkyBody = R"({"time": 1798133924, "states": [
  ["4acb58", "SAS86Y  ", "Sweden", 1798133920, 1798133924, -0.1478, 51.7797, 2316.48, false,
   189.26, 82.82, 23.41, null, 2453.64, "1405", false, 0],
  ["400a1b", "EZY12   ", "United Kingdom", 1798133921, 1798133924, -0.45, 51.47, null, true,
   5.0, 90.0, null, null, null, null, false, 0],
  ["400a1c", null, "United Kingdom", null, 1798133924, null, null, null, false,
   null, null, null, null, null, null, false, 0],
  ["400a1d", "OLD1    ", "United Kingdom", 1798133700, 1798133924, -0.3, 51.5, 3000.0, false,
   150.0, 10.0, 0.0, null, null, null, false, 0]
]})";
}  // namespace

TEST(OpenSky, ParsesStateVectorsIntoFeetAndKnots)
{
    const FeedSnapshot snap = ParseOpenSky(kOpenSkyBody);
    EXPECT_DOUBLE_EQ(snap.now, 1798133924.0);
    ASSERT_EQ(snap.reports.size(), 1u);  // on the ground / no position / stale: skipped
    const TrafficReport& r = snap.reports[0];
    EXPECT_EQ(r.icao24, "4acb58");
    EXPECT_EQ(r.callsign, "SAS86Y");
    EXPECT_TRUE(r.type.empty());
    EXPECT_DOUBLE_EQ(r.time, 1798133920.0);  // time of the position, not of the poll
    EXPECT_NEAR(r.position.lat, 51.7797, 1e-9);
    EXPECT_NEAR(r.altitudeFt, 7600.f, 1.f);
    EXPECT_NEAR(r.groundSpeedKt, 367.9f, 0.1f);
    EXPECT_NEAR(r.trackDeg, 82.82f, 1e-3f);
    EXPECT_NEAR(r.verticalRateFpm, 4608.f, 1.f);

    EXPECT_TRUE(ParseOpenSky(R"({"time": 1, "states": null})").reports.empty());
}

TEST(OpenSky, ProviderQueriesABoundingBox)
{
    const auto p = MakeFeedProvider("opensky", {60.0, 10.0}, 60.f);
    ASSERT_TRUE(p);
    // 60 NM = 1 degree of latitude, 2 degrees of longitude at 60 N
    EXPECT_EQ(p->url,
              "https://opensky-network.org/api/states/all?lamin=59.0000&lomin=8.0000"
              "&lamax=61.0000&lomax=12.0000");
    EXPECT_GE(p->minPollSeconds, 5.f);
    EXPECT_EQ(p->parse(kOpenSkyBody).reports.size(), 1u);
}

TEST(OpenSky, AnonymousFetchSendsNoToken)
{
    std::vector<HttpRequest> calls;
    auto fetch = OpenSkyFetch("https://api/states", "", "", [&](const HttpRequest& req) {
        calls.push_back(req);
        return std::string("{}");
    });
    (void)fetch();
    ASSERT_EQ(calls.size(), 1u);
    EXPECT_TRUE(calls[0].headers.empty());
    EXPECT_FALSE(calls[0].form);
}

TEST(OpenSky, TokenIsFetchedOnceAndDroppedOn401)
{
    std::vector<HttpRequest> calls;
    bool reject = false;
    auto fetch = OpenSkyFetch("https://api/states", "my client", "s3cr&t", [&](const HttpRequest& req) {
        calls.push_back(req);
        if (req.form) return std::string(R"({"access_token": "tok", "expires_in": 1800})");
        if (reject) throw std::runtime_error("HTTP 401");
        return std::string("{}");
    });

    (void)fetch();
    (void)fetch();
    ASSERT_EQ(calls.size(), 3u);  // token, states, states
    ASSERT_TRUE(calls[0].form);
    EXPECT_EQ(*calls[0].form,
              "grant_type=client_credentials&client_id=my%20client&client_secret=s3cr%26t");
    EXPECT_EQ(calls[1].headers, std::vector<std::string>{"Authorization: Bearer tok"});

    reject = true;
    EXPECT_THROW((void)fetch(), std::runtime_error);
    reject = false;
    (void)fetch();
    EXPECT_TRUE(calls[calls.size() - 2].form);  // a new token before the retry
}
