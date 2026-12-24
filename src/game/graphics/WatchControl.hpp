#pragma once
#include <SFML/Graphics.hpp>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "AircraftShape.hpp"
#include "AirspaceShape.hpp"
#include "RadarBackground.hpp"
#include "RenderEngine.hpp"
#include "ScreenTransform.hpp"
#include "core/feed.hpp"
#include "core/traffic.hpp"

// Watch mode: real traffic on the scope, no game. The traffic comes either from a
// recording (played in a loop) or from a live feed (optionally recorded to a file).
class WatchControl
{
   public:
    WatchControl(ReplaySource replay, float speed);
    // `name` labels the centre point; `recordPath`, if given, receives every new report
    WatchControl(std::unique_ptr<LiveFeed> feed, const std::string& name, GeoPoint centre,
                 const std::string& attribution, const std::optional<std::string>& recordPath);

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    // Draw this airport's runways (call before Start)
    void SetAirport(const AirportRecord& airport);
    void Start(sf::Vector2u windowSize);
    void Update(float dt);
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);

    [[nodiscard]] static std::string Label(const TrafficTrack& track);

   private:
    // Exactly one source
    std::optional<ReplaySource> mReplay;
    std::unique_ptr<LiveFeed> mFeed;

    std::string mName;
    std::string mAttribution;
    std::ofstream mRecord;  // live mode only; closed when not recording
    std::string mRecordPath;

    LiveTraffic mTraffic;
    float mSpeed = 1.f;  // replay seconds per real second
    double mClock = 0;   // replay: seconds since the recording's start; live: Unix time

    ScreenTransform mTransform;
    sf::Vector2f mWindowSize;
    std::map<std::string, std::shared_ptr<AircraftShape>> mShapes;  // by icao24

    std::shared_ptr<RenderEngine> mRenderEngine;
    std::shared_ptr<RadarBackground> mRadarBackground;
    std::optional<Airspace> mAirspace;  // runways only
    std::shared_ptr<AirspaceShape> mAirspaceShape;
    std::shared_ptr<sf::Text> mStatus;           // top-left: place, clock, count, feed state
    std::shared_ptr<sf::Text> mAttributionText;  // bottom-left: data source (licence terms)

    [[nodiscard]] std::vector<TrafficReport> NextReports(float dt);
    void RebuildScope();  // static layers, after a zoom
    [[nodiscard]] std::string StatusLine(std::size_t aircraft, bool& healthy) const;
};
