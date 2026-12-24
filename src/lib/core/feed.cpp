#include "feed.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <sstream>
#include <utility>

using nlohmann::json;

namespace
{
// Field as float if present and numeric ("alt_baro" is the string "ground" on the ground)
std::optional<float> Number(const json& j, const char* key)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return std::nullopt;
    return it->get<float>();
}

std::string Trimmed(const json& j, const char* key)
{
    std::string s = j.value(key, "");
    s.erase(s.find_last_not_of(' ') + 1);
    return s;
}
}  // namespace

ReadsbSnapshot ParseReadsb(const std::string& body)
{
    const json doc = json::parse(body);
    ReadsbSnapshot snap;
    // adsb.lol sends milliseconds, adsb.fi seconds
    static constexpr double kMillisecondsThreshold = 1e11;
    snap.now = doc.at("now").get<double>();
    if (snap.now > kMillisecondsThreshold) snap.now /= 1000.0;

    const json* list = doc.contains("ac") ? &doc["ac"] : doc.contains("aircraft") ? &doc["aircraft"] : nullptr;
    if (!list || !list->is_array()) return snap;

    for (const json& a : *list)
    {
        const auto lat = Number(a, "lat"), lon = Number(a, "lon"), alt = Number(a, "alt_baro"),
                   gs = Number(a, "gs"), track = Number(a, "track"), age = Number(a, "seen_pos");
        if (!lat || !lon || !alt || !gs || !track || !age || !a.contains("hex")) continue;

        TrafficReport r;
        // Tenth-of-a-second resolution keeps repeat sightings of one report identical
        r.time = std::round((snap.now - *age) * 10.0) / 10.0;
        r.icao24 = a["hex"].get<std::string>();
        r.callsign = Trimmed(a, "flight");
        r.type = Trimmed(a, "t");
        r.position = {a["lat"].get<double>(), a["lon"].get<double>()};
        r.altitudeFt = *alt;
        r.groundSpeedKt = *gs;
        r.trackDeg = *track;
        r.verticalRateFpm = Number(a, "baro_rate").value_or(Number(a, "geom_rate").value_or(0.f));
        snap.reports.push_back(std::move(r));
    }
    return snap;
}

std::optional<FeedProvider> MakeFeedProvider(const std::string& name, GeoPoint at, float radiusNM)
{
    static constexpr float kMaxRadiusNM = 250.f;
    std::ostringstream q;
    q << std::fixed << std::setprecision(4);
    const int r = static_cast<int>(std::clamp(radiusNM, 1.f, kMaxRadiusNM));
    if (name == "adsb.lol")
    {
        q << "https://api.adsb.lol/v2/point/" << at.lat << "/" << at.lon << "/" << r;
        return FeedProvider{name, "adsb.lol (ODbL 1.0)", q.str()};
    }
    if (name == "adsb.fi")
    {
        q << "https://opendata.adsb.fi/api/v2/lat/" << at.lat << "/lon/" << at.lon << "/dist/" << r;
        return FeedProvider{name, "adsb.fi (personal, non-commercial use)", q.str()};
    }
    return std::nullopt;
}

double WallClockSeconds()
{
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

LiveFeed::LiveFeed(Fetch fetch, std::chrono::milliseconds interval)
    : mFetch(std::move(fetch)), mInterval(interval), mWorker([this] { Run(); })
{
}

LiveFeed::~LiveFeed()
{
    {
        const std::lock_guard lock(mMutex);
        mStop = true;
    }
    mWake.notify_all();
    mWorker.join();
}

std::vector<TrafficReport> LiveFeed::Drain()
{
    const std::lock_guard lock(mMutex);
    return std::exchange(mPending, {});
}

LiveFeed::Status LiveFeed::GetStatus() const
{
    const std::lock_guard lock(mMutex);
    return mStatus;
}

void LiveFeed::Run()
{
    std::unique_lock lock(mMutex);
    while (!mStop)
    {
        lock.unlock();
        std::optional<ReadsbSnapshot> snap;
        std::string error;
        try
        {
            snap = ParseReadsb(mFetch());  // network wait happens without the lock
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
        const double receivedAt = WallClockSeconds();
        lock.lock();

        if (snap)
        {
            mPending.insert(mPending.end(), snap->reports.begin(), snap->reports.end());
            ++mStatus.successes;
            mStatus.lastSuccess = receivedAt;
            mStatus.clockOffset = snap->now - receivedAt;
            mStatus.lastError.clear();
        }
        else
        {
            mStatus.lastError = error;
        }
        mWake.wait_for(lock, mInterval, [this] { return mStop; });
    }
}

TrafficSource::TrafficSource(ReplaySource replay, float speed)
    : mName(replay.Name()),
      mCentre(replay.Reference()),
      mAttribution(replay.Source().empty() ? "unknown" : replay.Source()),
      mSpeed(speed)
{
    mReplay = std::move(replay);
}

TrafficSource::TrafficSource(std::unique_ptr<LiveFeed> feed, std::string name, GeoPoint centre,
                             std::string attribution)
    : mFeed(std::move(feed)),
      mName(std::move(name)),
      mCentre(centre),
      mAttribution(std::move(attribution))
{
}

std::vector<TrafficReport> TrafficSource::Poll(float dt, bool& restarted)
{
    restarted = false;
    if (mFeed)
    {
        // Server time, so reports are judged by the clock that stamped them
        mClock = WallClockSeconds() + mFeed->GetStatus().clockOffset;
        return mFeed->Drain();
    }
    mClock += static_cast<double>(dt) * mSpeed;
    if (mClock > mReplay->Duration() + LiveTraffic::kMaxExtrapolationSec)
    {
        mClock = 0;
        mReplay->Rewind();
        restarted = true;
    }
    return mReplay->Advance(mClock);
}

LiveFeed::Status TrafficSource::FeedStatus() const
{
    return mFeed ? mFeed->GetStatus() : LiveFeed::Status{};
}
