#pragma once
#include <SFML/Graphics.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "config.hpp"
#include "graphics/RadarControl.hpp"
#include "graphics/RenderEngine.hpp"
#include "graphics/StartMenu.hpp"
#include "graphics/WatchControl.hpp"

// What to start, from the command line or the start menu
struct Launch
{
    enum class Traffic
    {
        None,       // generated
        Recording,  // a replay file
        Live        // a live feed
    } traffic = Traffic::None;
    bool game = true;     // play; false = watch the real traffic
    std::string airport;  // game with generated traffic: ICAO, empty = built-in
    float timeScale = 15.f;
    std::string mode = "Endless";           // or "Challenge"
    bool resume = false;                    // carry on with the saved game (at `airport`)
    bool tutorial = false;                  // the tutorial, at the built-in airport
    std::string recording;                  // Traffic::Recording
    float speed = 1.f;                      // replay speed
    std::string provider;                   // Traffic::Live
    std::optional<std::string> recordFile;  // Traffic::Live, watching: save the reports
};

class ATCOSApp
{
   private:
    sf::RenderWindow mWindow;
    AppConfig mConfig;

    // Exactly one of these runs: the start menu, the game, or watch mode (real traffic)
    std::unique_ptr<StartMenu> mMenu;
    std::shared_ptr<RadarControl> mRadar;
    std::shared_ptr<WatchControl> mWatch;
    std::optional<AirportRecord> mWatchAirport;  // the airport watch mode is centred on
    bool mSwallowChar = false;                   // the G that started a game isn't typed into it
    std::shared_ptr<RenderEngine> mRenderEngine;

   public:
    // args: [--watch [replay-file] [--speed N] | --live [--record file]] [--game]
    // `exe` is argv[0]; `args` the rest of the command line
    ATCOSApp(const std::string& exe, const std::vector<std::string>& args);
    ~ATCOSApp();

    void RunLoop();

   private:
    // Throws std::runtime_error, with the reason, if it can't be started
    void Start(const Launch& launch);
    void StartGame(const std::optional<AirportRecord>& airport, float timeScale,
                   std::unique_ptr<TrafficSource> source);
    void PlayWatchedTraffic();  // G in watch mode
    void ShowMenu();
    void StartFromMenu(StartMenu::Item item);
    void SetTitle(const std::string& where, const std::string& mode);

   public:
    // UI scale from [Window] UiScale, or from the window height when that is 0
    void SetUiScale(float windowHeight);
};
