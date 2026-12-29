#pragma once
#include <SFML/Graphics.hpp>
#include <memory>
#include <string>
#include <vector>
#include "config.hpp"
#include "graphics/RadarControl.hpp"
#include "graphics/RenderEngine.hpp"
#include "graphics/WatchControl.hpp"

class ATCOSApp
{
   private:
    sf::RenderWindow mWindow;
    AppConfig mConfig;

    // Exactly one of these runs: the game, or watch mode (real traffic)
    std::shared_ptr<RadarControl> mRadar;
    std::shared_ptr<WatchControl> mWatch;
    std::shared_ptr<RenderEngine> mRenderEngine;

   public:
    // args: [--watch [replay-file] [--speed N] | --live [--record file]] [--game]
    // `exe` is argv[0]; `args` the rest of the command line
    ATCOSApp(const std::string& exe, const std::vector<std::string>& args);
    ~ATCOSApp();

    void RunLoop();
    // UI scale from [Window] UiScale, or from the window height when that is 0
    void SetUiScale(float windowHeight);
};
