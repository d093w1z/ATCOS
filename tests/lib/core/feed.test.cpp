#include <gtest/gtest.h>

#include <atomic>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "core/feed.hpp"

using namespace std::chrono_literals;

namespace
{
// Trimmed adsb.lol response: one airborne aircraft, one on the ground, one without position
const char* kAdsbLolBody = R"({
  "now": 1798128514500, "total": 3, "msg": "No error",
  "ac": [
    {"hex": "407131", "flight": "VIR117F ", "t": "B789", "alt_baro": 12225, "gs": 392.8,
     "track": 212.84, "baro_rate": 1440, "lat": 51.170872, "lon": -1.124496, "seen_pos": 0.5},
    {"hex": "42592e", "flight": "SQB09   ", "alt_baro": "ground", "gs": 0.0,
     "lat": 51.28, "lon": -0.77, "seen_pos": 1.0},
    {"hex": "4ca7b2", "alt_baro": 3000, "gs": 200.0, "track": 90.0}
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
    const ReadsbSnapshot snap = ParseReadsb(kAdsbLolBody);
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
    const ReadsbSnapshot snap = ParseReadsb(kAdsbFiBody);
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
