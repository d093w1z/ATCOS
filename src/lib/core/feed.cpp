#include "feed.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <stdexcept>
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

FeedSnapshot ParseReadsb(const std::string& body)
{
    const json doc = json::parse(body);
    FeedSnapshot snap;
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
        if (*age > LiveTraffic::kStaleSec) continue;  // lost contact: no longer tracked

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

FeedSnapshot ParseOpenSky(const std::string& body)
{
    // State vector fields by index (https://openskynetwork.github.io/opensky-api/rest.html)
    enum : std::size_t { kIcao, kCallsign, kTimePosition = 3, kLon = 5, kLat, kBaroAltM, kOnGround,
                         kVelocityMs, kTrack, kVertRateMs };
    static constexpr float kFtPerM = 3.28084f;
    static constexpr float kKtPerMs = 1.943844f;
    static constexpr float kFpmPerMs = 196.8504f;

    const json doc = json::parse(body);
    FeedSnapshot snap;
    snap.now = doc.at("time").get<double>();
    const json& states = doc.at("states");
    if (!states.is_array()) return snap;  // null when nothing is in the box

    for (const json& s : states)
    {
        if (!s.is_array() || s.size() <= kVertRateMs) continue;
        const bool airborne = s[kOnGround].is_boolean() && !s[kOnGround].get<bool>();
        if (!airborne || !s[kTimePosition].is_number() || !s[kLat].is_number() ||
            !s[kLon].is_number() || !s[kBaroAltM].is_number() || !s[kVelocityMs].is_number() ||
            !s[kTrack].is_number())
            continue;
        TrafficReport r;
        r.time = s[kTimePosition].get<double>();
        // OpenSky keeps reporting an aircraft's last position for minutes after contact
        if (snap.now - r.time > LiveTraffic::kStaleSec) continue;
        r.icao24 = s[kIcao].get<std::string>();
        if (s[kCallsign].is_string())
        {
            r.callsign = s[kCallsign].get<std::string>();
            r.callsign.erase(r.callsign.find_last_not_of(' ') + 1);
        }
        r.position = {s[kLat].get<double>(), s[kLon].get<double>()};
        r.altitudeFt = s[kBaroAltM].get<float>() * kFtPerM;
        r.groundSpeedKt = s[kVelocityMs].get<float>() * kKtPerMs;
        r.trackDeg = s[kTrack].get<float>();
        if (s[kVertRateMs].is_number()) r.verticalRateFpm = s[kVertRateMs].get<float>() * kFpmPerMs;
        snap.reports.push_back(std::move(r));
    }
    return snap;
}

std::optional<FeedProvider> MakeFeedProvider(const std::string& name, GeoPoint at, float radiusNM)
{
    static constexpr float kMaxRadiusNM = 250.f;
    std::ostringstream q;
    q << std::fixed << std::setprecision(4);
    const float radius = std::clamp(radiusNM, 1.f, kMaxRadiusNM);
    const int r = static_cast<int>(radius);
    if (name == "adsb.lol")
    {
        q << "https://api.adsb.lol/v2/point/" << at.lat << "/" << at.lon << "/" << r;
        return FeedProvider{name, "adsb.lol (ODbL 1.0)", q.str(), ParseReadsb, 1.f};
    }
    if (name == "adsb.fi")
    {
        q << "https://opendata.adsb.fi/api/v2/lat/" << at.lat << "/lon/" << at.lon << "/dist/" << r;
        return FeedProvider{name, "adsb.fi (personal, non-commercial use)", q.str(), ParseReadsb,
                            1.f};
    }
    if (name == "opensky")
    {
        // A bounding box around the circle. OpenSky's positions update every 5 s for
        // registered users (10 s anonymous), and each request spends daily credits.
        static constexpr double kNMPerDeg = 60.0;
        static constexpr double kDegToRadD = 3.14159265358979323846 / 180.0;
        const double dLat = radius / kNMPerDeg;
        const double dLon = radius / (kNMPerDeg * std::max(0.1, std::cos(at.lat * kDegToRadD)));
        q << "https://opensky-network.org/api/states/all?lamin=" << at.lat - dLat
          << "&lomin=" << at.lon - dLon << "&lamax=" << at.lat + dLat << "&lomax=" << at.lon + dLon;
        return FeedProvider{name, "The OpenSky Network, opensky-network.org", q.str(),
                            ParseOpenSky, 10.f};
    }
    return std::nullopt;
}

std::string UrlEncode(const std::string& s)
{
    std::ostringstream out;
    out << std::hex << std::uppercase;
    for (const unsigned char c : s)
    {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out << c;
        else
            out << '%' << std::setw(2) << std::setfill('0') << static_cast<int>(c);
    }
    return out.str();
}

std::function<std::string()> OpenSkyFetch(std::string url, std::string clientId,
                                          std::string clientSecret, HttpFn http)
{
    static constexpr const char* kTokenUrl =
        "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token";
    static constexpr double kRefreshMarginSec = 60.0;
    struct Token
    {
        std::string value;
        double expiresAt = 0.0;
    };
    // Called only from the feed's worker thread, so the token needs no lock
    auto token = std::make_shared<Token>();

    return [=]() -> std::string {
        if (clientId.empty()) return http({url, {}, std::nullopt});
        if (token->value.empty() || WallClockSeconds() > token->expiresAt - kRefreshMarginSec)
        {
            const json reply = json::parse(http({kTokenUrl, {},
                                                 "grant_type=client_credentials&client_id=" +
                                                     UrlEncode(clientId) + "&client_secret=" +
                                                     UrlEncode(clientSecret)}));
            token->value = reply.at("access_token").get<std::string>();
            token->expiresAt = WallClockSeconds() + reply.value("expires_in", 0.0);
        }
        try
        {
            return http({url, {"Authorization: Bearer " + token->value}, std::nullopt});
        }
        catch (const std::runtime_error& e)
        {
            if (std::string(e.what()) == "HTTP 401") token->value.clear();  // fetch a new one
            throw;
        }
    };
}

double WallClockSeconds()
{
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

LiveFeed::LiveFeed(Fetch fetch, std::chrono::milliseconds interval, FeedParser parse)
    : mFetch(std::move(fetch)),
      mParse(std::move(parse)),
      mInterval(interval),
      mWorker([this] { Run(); })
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
        std::optional<FeedSnapshot> snap;
        std::string error;
        try
        {
            snap = mParse(mFetch());  // network wait happens without the lock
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
    restarted = std::exchange(mSeeked, false);
    mClock += static_cast<double>(dt) * mSpeed;
    if (mClock > mReplay->Duration() + LiveTraffic::kMaxExtrapolationSec)
    {
        mClock = 0;
        mReplay->Rewind();
        restarted = true;
    }
    return mReplay->Advance(mClock);
}

void TrafficSource::Seek(double t)
{
    if (!mReplay) return;
    mClock = std::clamp(t, 0.0, mReplay->Duration());
    mReplay->SeekTo(mClock - LiveTraffic::kMaxExtrapolationSec);
    mSeeked = true;
}

void TrafficSource::SetSpeed(float speed)
{
    mSpeed = speed;
}

double TrafficSource::Duration() const
{
    return mReplay ? mReplay->Duration() : 0.0;
}

LiveFeed::Status TrafficSource::FeedStatus() const
{
    return mFeed ? mFeed->GetStatus() : LiveFeed::Status{};
}
