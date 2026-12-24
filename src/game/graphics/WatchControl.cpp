#include "WatchControl.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

#include "UiFont.hpp"
#include "log.hpp"

static const sf::Color kStatusColor{0, 210, 120};
static const sf::Color kStatusErrorColor{255, 200, 50};

WatchControl::WatchControl(ReplaySource replay, float speed)
    : mReplay(std::move(replay)),
      mName(mReplay->Name()),
      mAttribution(mReplay->Source().empty() ? "unknown" : mReplay->Source()),
      mTraffic(LocalProjection(mReplay->Reference())),
      mSpeed(speed),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mStatus(std::make_shared<sf::Text>(UiFont(), "", 12)),
      mAttributionText(std::make_shared<sf::Text>(UiFont(), "", 10))
{
}

WatchControl::WatchControl(std::unique_ptr<LiveFeed> feed, const std::string& name,
                           GeoPoint centre, const std::string& attribution,
                           const std::optional<std::string>& recordPath)
    : mFeed(std::move(feed)),
      mName(name),
      mAttribution(attribution),
      mTraffic(LocalProjection(centre)),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mStatus(std::make_shared<sf::Text>(UiFont(), "", 12)),
      mAttributionText(std::make_shared<sf::Text>(UiFont(), "", 10))
{
    if (!recordPath) return;
    mRecord.open(*recordPath);
    if (!mRecord)
    {
        ATCOS_ERROR("Cannot write recording '{}'", *recordPath);
        return;
    }
    mRecordPath = *recordPath;
    std::string refName = name;  // the header is whitespace-separated
    std::replace(refName.begin(), refName.end(), ' ', '_');
    mRecord << std::fixed << std::setprecision(4) << "# ATCOS traffic v1\n# ref " << refName
            << ' ' << centre.lat << ' ' << centre.lon << "\n# source " << attribution
            << "\n# time icao24 callsign type lat lon altFt gsKt trackDeg vrateFpm\n";
    ATCOS_INFO("Recording to {}", mRecordPath);
}

void WatchControl::AddRenderEngine(std::shared_ptr<RenderEngine> re)
{
    mRenderEngine = std::move(re);
}

void WatchControl::SetAirport(const AirportRecord& airport)
{
    mAirspace = AirportAirspace(airport, mTraffic.Projection());
    mAirspaceShape = std::make_shared<AirspaceShape>();
}

void WatchControl::RebuildScope()
{
    mRadarBackground->Build(mWindowSize, mTransform, std::nullopt);
    if (mAirspace) mAirspaceShape->Build(mTransform, *mAirspace);
}

void WatchControl::Start(sf::Vector2u windowSize)
{
    mWindowSize = {static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};

    // Fit about 30 NM around the centre point in the smaller window dimension
    static constexpr float kInitialRangeNM = 30.f;
    mTransform = ScreenTransform{mWindowSize / 2.f,
                                 std::min(mWindowSize.x, mWindowSize.y) / 2.f / kInitialRangeNM};
    RebuildScope();

    mStatus->setPosition({8.f, 6.f});
    mAttributionText->setString("Traffic data: " + mAttribution);
    mAttributionText->setFillColor({90, 120, 110});
    mAttributionText->setPosition({8.f, mWindowSize.y - 18.f});
}

std::vector<TrafficReport> WatchControl::NextReports(float dt)
{
    if (mFeed)
    {
        // Server time, so reports are judged by the clock that stamped them
        mClock = WallClockSeconds() + mFeed->GetStatus().clockOffset;
        return mFeed->Drain();
    }
    mClock += static_cast<double>(dt) * mSpeed;
    if (mClock > mReplay->Duration() + LiveTraffic::kMaxExtrapolationSec)  // loop
    {
        mClock = 0;
        mReplay->Rewind();
        mTraffic.Clear();
    }
    return mReplay->Advance(mClock);
}

void WatchControl::Update(float dt)
{
    for (const auto& report : NextReports(dt))
    {
        if (mTraffic.Ingest(report) && mRecord) mRecord << FormatReport(report) << '\n';
    }
    if (mRecord) mRecord.flush();  // a crash or kill still leaves a usable file
    mTraffic.Prune(mClock);
    const auto tracks = mTraffic.Snapshot(mClock);

    // One shape per tracked aircraft; drop shapes for aircraft no longer tracked
    std::map<std::string, std::shared_ptr<AircraftShape>> shapes;
    for (const auto& track : tracks)
    {
        const auto existing = mShapes.find(track.last.icao24);
        auto& shape = shapes[track.last.icao24];
        shape = existing != mShapes.end() ? existing->second : std::make_shared<AircraftShape>();
        shape->Sync(AircraftShape::Blip{track.position, track.last.trackDeg,
                                        track.last.groundSpeedKt, Label(track)},
                    {}, mTransform, mWindowSize);
    }
    mShapes = std::move(shapes);

    bool healthy = true;
    mStatus->setString(StatusLine(tracks.size(), healthy));
    mStatus->setFillColor(healthy ? kStatusColor : kStatusErrorColor);

    mRenderEngine->ClearDrawables();
    mRenderEngine->AddDrawables(mRadarBackground);
    if (mAirspace) mRenderEngine->AddDrawables(mAirspaceShape);
    for (const auto& [icao, shape] : mShapes) mRenderEngine->AddDrawables(shape);
    mRenderEngine->AddDrawables(mStatus);
    mRenderEngine->AddDrawables(mAttributionText);
}

std::string WatchControl::StatusLine(std::size_t aircraft, bool& healthy) const
{
    std::ostringstream ss;
    if (mReplay)
    {
        const auto secs = static_cast<int>(mClock);
        ss << "WATCH  " << mName << "  replay " << secs / 60 << ":" << std::setw(2)
           << std::setfill('0') << secs % 60 << "  x" << mSpeed << "  " << aircraft
           << " aircraft";
        return ss.str();
    }

    // A feed that hasn't answered for a few polls is shown as stale
    static constexpr double kStaleFeedSec = 20.0;
    const LiveFeed::Status status = mFeed->GetStatus();
    const double age = WallClockSeconds() - status.lastSuccess;
    ss << "LIVE  " << mName << "  " << aircraft << " aircraft";
    if (status.successes == 0)
        ss << "  connecting...";
    else
        ss << "  updated " << static_cast<int>(age) << "s ago";
    if (!status.lastError.empty()) ss << "  feed error: " << status.lastError;
    if (!mRecordPath.empty()) ss << "  REC";
    healthy = status.lastError.empty() && (status.successes == 0 || age < kStaleFeedSec);
    return ss.str();
}

void WatchControl::HandleInputs(const std::optional<sf::Event>& event,
                                const sf::RenderWindow& window)
{
    if (!event) return;
    if (const auto* wheel = event->getIf<sf::Event::MouseWheelScrolled>())
    {
        static constexpr float kZoomStep = 1.15f;
        mTransform.ZoomAt(window.mapPixelToCoords(wheel->position),
                          std::pow(kZoomStep, wheel->delta));
        RebuildScope();
    }
}

std::string WatchControl::Label(const TrafficTrack& track)
{
    // Line 1: callsign (or transponder address) + type; line 2: level with trend + speed
    static constexpr float kLevelFlightFpm = 300.f;
    const TrafficReport& r = track.last;
    std::ostringstream ss;
    ss << (r.callsign.empty() ? r.icao24 : r.callsign);
    if (!r.type.empty()) ss << " " << r.type;
    ss << "\nFL" << std::setw(3) << std::setfill('0')
       << std::max(0L, std::lround(track.altitudeFt / 100.f));  // QNH can put it below 0 ft
    if (r.verticalRateFpm > kLevelFlightFpm) ss << "^";
    if (r.verticalRateFpm < -kLevelFlightFpm) ss << "v";
    ss << "  " << static_cast<int>(r.groundSpeedKt) << "kt";
    return ss.str();
}
