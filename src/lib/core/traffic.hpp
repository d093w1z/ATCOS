#pragma once
#include <istream>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "geo.hpp"
#include "geometry.hpp"

// One position report for one real aircraft, from any source (replay file, network feed)
struct TrafficReport
{
    double time = 0.0;      // seconds, on the source's clock
    std::string icao24;     // 24-bit transponder address, lowercase hex: the identity
    std::string callsign;   // may be empty
    std::string type;       // ICAO type designator, may be empty
    GeoPoint position;
    float altitudeFt = 0;   // barometric
    float groundSpeedKt = 0;
    float trackDeg = 0;     // true track over the ground
    float verticalRateFpm = 0;
};

// A tracked aircraft as shown on the scope: its latest report, dead-reckoned to now
struct TrafficTrack
{
    TrafficReport last;
    Vec2 position;     // local NM
    float altitudeFt;
};

// Merges reports from one or more sources into one track per aircraft (newest report
// wins), extrapolates them between reports and drops those no longer heard.
class LiveTraffic
{
   public:
    static constexpr double kMaxExtrapolationSec = 20.0;  // then hold the last position
    static constexpr double kStaleSec = 60.0;             // then drop the track

    explicit LiveTraffic(LocalProjection projection) : mProjection(projection) {}

    // True if the report was new: a first sighting, or newer than the track's last report
    bool Ingest(const TrafficReport& report);
    void Prune(double now);
    void Clear() { mLatest.clear(); }

    [[nodiscard]] std::vector<TrafficTrack> Snapshot(double now) const;
    [[nodiscard]] const LocalProjection& Projection() const { return mProjection; }

   private:
    LocalProjection mProjection;
    std::map<std::string, TrafficReport> mLatest;  // by icao24
};

// Replay files ("ATCOS traffic v1"): '#' header lines, then one report per line:
//   time icao24 callsign type lat lon altFt gsKt trackDeg vrateFpm
// Empty callsign / type are written as '-'. The header carries the reference point:
//   # ref <name> <lat> <lon>
[[nodiscard]] std::string FormatReport(const TrafficReport& r);
[[nodiscard]] std::optional<TrafficReport> ParseReport(const std::string& line);

// A recorded session, played back against a clock that starts at 0
class ReplaySource
{
   public:
    // Returns nullopt if the stream has no '# ref' header
    [[nodiscard]] static std::optional<ReplaySource> Load(std::istream& in);

    // Reports with time in (previous call's t, t]; times are relative to the first report
    [[nodiscard]] std::vector<TrafficReport> Advance(double t);
    void Rewind() { mNext = 0; }
    // The next Advance returns the reports after `t`
    void SeekTo(double t);

    [[nodiscard]] double Duration() const;
    [[nodiscard]] const std::string& Name() const { return mName; }
    [[nodiscard]] GeoPoint Reference() const { return mReference; }
    [[nodiscard]] const std::string& Source() const { return mSource; }

   private:
    std::string mName;
    std::string mSource;  // attribution line from the header, if any
    GeoPoint mReference;
    std::vector<TrafficReport> mReports;  // sorted by time, rebased to start at 0
    std::size_t mNext = 0;
};
