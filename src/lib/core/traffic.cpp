#include "traffic.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

bool LiveTraffic::Ingest(const TrafficReport& report)
{
    auto [it, inserted] = mLatest.try_emplace(report.icao24, report);
    if (inserted) return true;
    if (report.time <= it->second.time) return false;
    it->second = report;
    return true;
}

void LiveTraffic::Prune(double now)
{
    for (auto it = mLatest.begin(); it != mLatest.end();)
        it = now - it->second.time > kStaleSec ? mLatest.erase(it) : std::next(it);
}

std::vector<TrafficTrack> LiveTraffic::Snapshot(double now) const
{
    std::vector<TrafficTrack> tracks;
    tracks.reserve(mLatest.size());
    for (const auto& [icao, r] : mLatest)
    {
        const auto dt = static_cast<float>(std::clamp(now - r.time, 0.0, kMaxExtrapolationSec));
        const Vec2 pos = mProjection.ToLocal(r.position) +
                         HeadingVector(r.trackDeg) * DistanceFlown(r.groundSpeedKt, dt);
        tracks.push_back({r, pos, r.altitudeFt + r.verticalRateFpm * dt / 60.f});
    }
    return tracks;
}

namespace
{
std::string OrDash(const std::string& s) { return s.empty() ? "-" : s; }
std::string DashToEmpty(const std::string& s) { return s == "-" ? "" : s; }
}  // namespace

std::string FormatReport(const TrafficReport& r)
{
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << r.time << ' ' << r.icao24 << ' '
       << OrDash(r.callsign) << ' ' << OrDash(r.type) << ' ' << std::setprecision(5)
       << r.position.lat << ' ' << r.position.lon << ' ' << std::setprecision(0) << r.altitudeFt
       << ' ' << std::setprecision(1) << r.groundSpeedKt << ' ' << r.trackDeg << ' '
       << std::setprecision(0) << r.verticalRateFpm;
    return ss.str();
}

std::optional<TrafficReport> ParseReport(const std::string& line)
{
    std::istringstream ss(line);
    TrafficReport r;
    if (!(ss >> r.time >> r.icao24 >> r.callsign >> r.type >> r.position.lat >> r.position.lon >>
          r.altitudeFt >> r.groundSpeedKt >> r.trackDeg >> r.verticalRateFpm))
        return std::nullopt;
    r.callsign = DashToEmpty(r.callsign);
    r.type = DashToEmpty(r.type);
    return r;
}

std::optional<ReplaySource> ReplaySource::Load(std::istream& in)
{
    ReplaySource replay;
    bool haveRef = false;
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty()) continue;
        if (line[0] == '#')
        {
            std::istringstream ss(line.substr(1));
            std::string key;
            ss >> key;
            if (key == "ref")
                haveRef = static_cast<bool>(ss >> replay.mName >> replay.mReference.lat >>
                                            replay.mReference.lon);
            else if (key == "source")
                std::getline(ss >> std::ws, replay.mSource);
            continue;
        }
        if (auto r = ParseReport(line)) replay.mReports.push_back(std::move(*r));
    }
    if (!haveRef) return std::nullopt;

    std::stable_sort(replay.mReports.begin(), replay.mReports.end(),
                     [](const auto& a, const auto& b) { return a.time < b.time; });
    if (!replay.mReports.empty())
    {
        const double t0 = replay.mReports.front().time;
        for (auto& r : replay.mReports) r.time -= t0;
    }
    return replay;
}

std::vector<TrafficReport> ReplaySource::Advance(double t)
{
    std::vector<TrafficReport> out;
    while (mNext < mReports.size() && mReports[mNext].time <= t) out.push_back(mReports[mNext++]);
    return out;
}

void ReplaySource::SeekTo(double t)
{
    const auto it =
        std::upper_bound(mReports.begin(), mReports.end(), t,
                         [](double time, const TrafficReport& r) { return time < r.time; });
    mNext = static_cast<std::size_t>(it - mReports.begin());
}

double ReplaySource::Duration() const
{
    return mReports.empty() ? 0.0 : mReports.back().time;
}
