#include "WatchControl.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

#include "UiFont.hpp"

WatchControl::WatchControl(ReplaySource replay, float speed)
    : mReplay(std::move(replay)),
      mTraffic(LocalProjection(mReplay.Reference())),
      mSpeed(speed),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mStatus(std::make_shared<sf::Text>(UiFont(), "", 12)),
      mAttribution(std::make_shared<sf::Text>(UiFont(), "", 10))
{
    mStatus->setFillColor({0, 210, 120});
    mAttribution->setFillColor({90, 120, 110});
}

void WatchControl::AddRenderEngine(std::shared_ptr<RenderEngine> re)
{
    mRenderEngine = std::move(re);
}

void WatchControl::Start(sf::Vector2u windowSize)
{
    mWindowSize = {static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};

    // Fit about 30 NM around the reference point in the smaller window dimension
    static constexpr float kInitialRangeNM = 30.f;
    mTransform = ScreenTransform{mWindowSize / 2.f,
                                 std::min(mWindowSize.x, mWindowSize.y) / 2.f / kInitialRangeNM};
    mRadarBackground->Build(mWindowSize, mTransform, std::nullopt);

    mStatus->setPosition({8.f, 6.f});
    mAttribution->setString("Traffic data: " +
                            (mReplay.Source().empty() ? std::string("unknown") : mReplay.Source()));
    mAttribution->setPosition({8.f, mWindowSize.y - 18.f});
}

void WatchControl::Update(float dt)
{
    mClock += static_cast<double>(dt) * mSpeed;
    if (mClock > mReplay.Duration() + LiveTraffic::kMaxExtrapolationSec)  // loop the recording
    {
        mClock = 0;
        mReplay.Rewind();
        mTraffic.Clear();
    }
    for (const auto& report : mReplay.Advance(mClock)) mTraffic.Ingest(report);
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

    const auto secs = static_cast<int>(mClock);
    std::ostringstream status;
    status << "WATCH  " << mReplay.Name() << "  replay " << secs / 60 << ":" << std::setw(2)
           << std::setfill('0') << secs % 60 << "  x" << mSpeed << "  " << tracks.size()
           << " aircraft";
    mStatus->setString(status.str());

    mRenderEngine->ClearDrawables();
    mRenderEngine->AddDrawables(mRadarBackground);
    for (const auto& [icao, shape] : mShapes) mRenderEngine->AddDrawables(shape);
    mRenderEngine->AddDrawables(mStatus);
    mRenderEngine->AddDrawables(mAttribution);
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
        mRadarBackground->Build(mWindowSize, mTransform, std::nullopt);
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
