#include <gtest/gtest.h>

#include <sstream>

#include "core/traffic.hpp"

namespace
{
const GeoPoint kRef{51.47, -0.46};

TrafficReport Report(const std::string& icao, double t, GeoPoint pos, float trackDeg = 90.f,
                     float gsKt = 360.f)
{
    TrafficReport r;
    r.icao24 = icao;
    r.time = t;
    r.position = pos;
    r.altitudeFt = 5000.f;
    r.groundSpeedKt = gsKt;
    r.trackDeg = trackDeg;
    return r;
}
}  // namespace

TEST(LiveTraffic, NewestReportWinsPerAircraft)
{
    LiveTraffic traffic{LocalProjection(kRef)};
    EXPECT_TRUE(traffic.Ingest(Report("abc123", 10.0, kRef)));
    EXPECT_FALSE(traffic.Ingest(Report("abc123", 5.0, {52.0, 0.0})));  // older, slower source
    EXPECT_FALSE(traffic.Ingest(Report("abc123", 10.0, kRef)));         // repeat sighting
    EXPECT_TRUE(traffic.Ingest(Report("def456", 10.0, kRef)));

    const auto tracks = traffic.Snapshot(10.0);
    ASSERT_EQ(tracks.size(), 2u);
    EXPECT_NEAR(tracks[0].position.x, 0.f, 1e-4f);
    EXPECT_NEAR(tracks[0].position.y, 0.f, 1e-4f);
}

TEST(LiveTraffic, DeadReckonsAlongTrackThenHolds)
{
    LiveTraffic traffic{LocalProjection(kRef)};
    TrafficReport r = Report("abc123", 0.0, kRef, 90.f, 360.f);  // east, 0.1 NM/s
    r.verticalRateFpm = -1200.f;
    traffic.Ingest(r);

    const auto at10 = traffic.Snapshot(10.0).front();
    EXPECT_NEAR(at10.position.x, 1.f, 1e-3f);
    EXPECT_NEAR(at10.position.y, 0.f, 1e-3f);
    EXPECT_NEAR(at10.altitudeFt, 4800.f, 1e-2f);

    // Past the extrapolation limit the track holds where the limit put it
    const auto at50 = traffic.Snapshot(50.0).front();
    EXPECT_NEAR(at50.position.x, 0.1f * LiveTraffic::kMaxExtrapolationSec, 1e-3f);
}

TEST(LiveTraffic, PruneDropsStaleTracks)
{
    LiveTraffic traffic{LocalProjection(kRef)};
    traffic.Ingest(Report("old000", 0.0, kRef));
    traffic.Ingest(Report("new000", 50.0, kRef));
    traffic.Prune(LiveTraffic::kStaleSec + 1.0);
    const auto tracks = traffic.Snapshot(61.0);
    ASSERT_EQ(tracks.size(), 1u);
    EXPECT_EQ(tracks[0].last.icao24, "new000");
}

TEST(ReplayFormat, RoundTripsAReport)
{
    TrafficReport r = Report("4ca7b2", 12.5, {51.12345, -0.98765}, 271.3f, 248.6f);
    r.callsign = "EIN154";
    r.type = "A320";
    r.verticalRateFpm = -768.f;

    const auto parsed = ParseReport(FormatReport(r));
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->icao24, "4ca7b2");
    EXPECT_EQ(parsed->callsign, "EIN154");
    EXPECT_EQ(parsed->type, "A320");
    EXPECT_DOUBLE_EQ(parsed->time, 12.5);
    EXPECT_NEAR(parsed->position.lat, 51.12345, 1e-6);
    EXPECT_NEAR(parsed->position.lon, -0.98765, 1e-6);
    EXPECT_FLOAT_EQ(parsed->altitudeFt, 5000.f);
    EXPECT_NEAR(parsed->groundSpeedKt, 248.6f, 0.01f);
    EXPECT_NEAR(parsed->trackDeg, 271.3f, 0.01f);
    EXPECT_FLOAT_EQ(parsed->verticalRateFpm, -768.f);
}

TEST(ReplayFormat, EmptyCallsignAndTypeSurviveAsDash)
{
    const auto parsed = ParseReport(FormatReport(Report("abc123", 0.0, kRef)));
    ASSERT_TRUE(parsed);
    EXPECT_TRUE(parsed->callsign.empty());
    EXPECT_TRUE(parsed->type.empty());
}

TEST(ReplayFormat, RejectsTruncatedLine)
{
    EXPECT_FALSE(ParseReport("1.0 abc123 BAW1 A320 51.4"));
}

TEST(ReplaySource, LoadsHeaderAndPlaysInTimeOrder)
{
    std::istringstream file(
        "# ATCOS traffic v1\n"
        "# ref EGLL 51.4706 -0.4619\n"
        "# source adsb.lol (ODbL 1.0)\n"
        "1005.00 bbb000 - - 51.5 -0.4 3000 200.0 90.0 0\n"
        "1000.00 aaa000 BAW1 A320 51.4 -0.5 4000 210.0 270.0 -700\n"
        "garbage line\n"
        "1010.00 aaa000 BAW1 A320 51.4 -0.6 3900 210.0 270.0 -700\n");
    auto replay = ReplaySource::Load(file);
    ASSERT_TRUE(replay);
    EXPECT_EQ(replay->Name(), "EGLL");
    EXPECT_EQ(replay->Source(), "adsb.lol (ODbL 1.0)");
    EXPECT_NEAR(replay->Reference().lat, 51.4706, 1e-9);
    EXPECT_DOUBLE_EQ(replay->Duration(), 10.0);

    auto first = replay->Advance(5.0);
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0].icao24, "aaa000");
    EXPECT_DOUBLE_EQ(first[0].time, 0.0);
    EXPECT_EQ(first[1].icao24, "bbb000");
    EXPECT_TRUE(replay->Advance(9.0).empty());
    EXPECT_EQ(replay->Advance(10.0).size(), 1u);

    replay->Rewind();
    EXPECT_EQ(replay->Advance(0.0).size(), 1u);
}

TEST(ReplaySource, RequiresReferenceHeader)
{
    std::istringstream file("1000.00 aaa000 BAW1 A320 51.4 -0.5 4000 210.0 270.0 -700\n");
    EXPECT_FALSE(ReplaySource::Load(file));
}
