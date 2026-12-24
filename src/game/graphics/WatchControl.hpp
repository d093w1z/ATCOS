#pragma once
#include <SFML/Graphics.hpp>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "AircraftShape.hpp"
#include "RadarBackground.hpp"
#include "RenderEngine.hpp"
#include "ScreenTransform.hpp"
#include "core/traffic.hpp"

// Watch mode: real traffic on the scope, no game. Plays a recorded session in a loop.
class WatchControl
{
   public:
    WatchControl(ReplaySource replay, float speed);

    void AddRenderEngine(std::shared_ptr<RenderEngine> re);
    void Start(sf::Vector2u windowSize);
    void Update(float dt);
    void HandleInputs(const std::optional<sf::Event>& event, const sf::RenderWindow& window);

    [[nodiscard]] static std::string Label(const TrafficTrack& track);

   private:
    ReplaySource mReplay;
    LiveTraffic mTraffic;
    float mSpeed;        // replay seconds per real second
    double mClock = 0;   // replay seconds since the start of the recording

    ScreenTransform mTransform;
    sf::Vector2f mWindowSize;
    std::map<std::string, std::shared_ptr<AircraftShape>> mShapes;  // by icao24

    std::shared_ptr<RenderEngine> mRenderEngine;
    std::shared_ptr<RadarBackground> mRadarBackground;
    std::shared_ptr<sf::Text> mStatus;       // top-left: place, clock, count
    std::shared_ptr<sf::Text> mAttribution;  // bottom-left: data source (licence terms)
};
