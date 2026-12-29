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
#include "ScopeNavigation.hpp"
#include "ScreenTransform.hpp"
#include "core/feed.hpp"
#include "core/traffic.hpp"

// Watch mode: real traffic on the scope, no game. A recording plays in a loop; a live
// feed can be recorded (from the start with --record, or toggled with R).
class WatchControl
{
   public:
    explicit WatchControl(std::unique_ptr<TrafficSource> source);

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    // Draw this airport's runways (call before Start)
    void SetAirport(const AirportRecord& airport);
    void Start(sf::Vector2u windowSize);
    // The window was resized: lay out the HUD again and refit the scope
    void Resize(sf::Vector2u windowSize);
    void Update(float dt);
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);

    // Live only: write every new report to `path` in the replay format
    bool StartRecording(const std::string& path);
    void StopRecording();

    // Esc: back to the start menu
    [[nodiscard]] bool WantsMenu() const
    {
        return mWantsMenu;
    }
    // G: play a game with this traffic. TakeSource hands the feed or recording over
    [[nodiscard]] bool WantsGame() const
    {
        return mWantsGame;
    }
    [[nodiscard]] std::unique_ptr<TrafficSource> TakeSource();

    [[nodiscard]] static std::string Label(const TrafficTrack& track);
    // The inspect panel for a clicked aircraft: everything its last report says
    [[nodiscard]] static std::string Details(const TrafficTrack& track, double clock);

   private:
    std::unique_ptr<TrafficSource> mSource;
    LiveTraffic mTraffic;
    std::ofstream mRecord;
    std::string mRecordPath;  // empty when not recording
    bool mWantsMenu = false;
    bool mWantsGame = false;
    bool mPaused = false;     // replay only
    std::string mNotice;      // last recording message, shown in the status line

    ScreenTransform mTransform;
    ScopeNavigation mNavigation;
    sf::Vector2f mWindowSize;
    std::map<std::string, std::shared_ptr<AircraftShape>> mShapes;  // by icao24

    std::shared_ptr<RenderEngine> mRenderEngine;
    std::shared_ptr<RadarBackground> mRadarBackground;
    std::optional<Airspace> mAirspace;  // runways only
    std::shared_ptr<AirspaceShape> mAirspaceShape;
    std::shared_ptr<sf::Text> mStatus;           // top-left: place, clock, count, feed state
    std::shared_ptr<sf::Text> mAttributionText;  // bottom-left: data source (licence terms)
    std::optional<std::string> mSelected;        // icao24 of the inspected aircraft
    std::shared_ptr<sf::RectangleShape> mInspectBg;
    std::shared_ptr<sf::Text> mInspectText;  // top-right: the selected aircraft's details
    bool mHelpVisible = false;               // F1
    std::shared_ptr<sf::RectangleShape> mHelpBg;
    std::shared_ptr<sf::Text> mHelpText;

    void RebuildScope();  // static layers, after a zoom
    void LayOutHud();     // status line, data credit and help, after a resize
    [[nodiscard]] std::string StatusLine(std::size_t aircraft, bool& healthy) const;
};
