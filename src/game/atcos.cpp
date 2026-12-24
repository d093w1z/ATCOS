#include "atcos.hpp"
#include <spdlog/spdlog.h>
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Shape.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/System/String.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window.hpp>
#include <SFML/Window/WindowEnums.hpp>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <memory>
#include <tracy/Tracy.hpp>
#include "graphics/RadarControl.hpp"
#include "graphics/RenderEngine.hpp"
#include "log.hpp"

namespace
{
constexpr const char* kDefaultReplay = "assets/replays/egll-sample.txt";

std::optional<ReplaySource> LoadReplay(const std::string& path)
{
    std::ifstream file(path);
    if (!file)
    {
        ATCOS_ERROR("Cannot open replay '{}'", path);
        return std::nullopt;
    }
    auto replay = ReplaySource::Load(file);
    if (!replay) ATCOS_ERROR("'{}' is not an ATCOS traffic file (no '# ref' header)", path);
    return replay;
}
}  // namespace

ATCOSApp::ATCOSApp(const std::vector<std::string>& args)
{
    Log::Init();
    ATCOS_INFO("Game Starting Up");

    mConfig.parseFile("GameConfiguration.toml");
    Settings& settings = mConfig.GetSettings();

    mWindow = sf::RenderWindow(sf::VideoMode({settings.Window.Width, settings.Window.Height}),
                               settings.Window.Title, sf::Style::Default);
    mWindow.setFramerateLimit(settings.Window.FPS);
    mWindow.setPosition(sf::Vector2i({settings.Window.PositionX, settings.Window.PositionY}));

    std::optional<std::string> watchFile;
    float watchSpeed = 1.f;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const bool hasValue = i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0;
        if (args[i] == "--watch")
            watchFile = hasValue ? args[++i] : kDefaultReplay;
        else if (args[i] == "--speed" && hasValue)
            watchSpeed = std::max(0.f, std::strtof(args[++i].c_str(), nullptr));
        else
            ATCOS_WARN("Ignoring argument '{}'", args[i]);
    }

    mRenderEngine = std::make_shared<RenderEngine>();
    const sf::Vector2u windowSize{settings.Window.Width, settings.Window.Height};
    if (watchFile)
    {
        if (auto replay = LoadReplay(*watchFile))
        {
            ATCOS_INFO("Watch mode: {} ({:.0f} s)", replay->Name(), replay->Duration());
            mWatch = std::make_shared<WatchControl>(std::move(*replay), watchSpeed);
            mWatch->AddRenderEngine(mRenderEngine);
            mWatch->Start(windowSize);
            return;
        }
    }
    mRadar = std::make_shared<RadarControl>();
    mRadar->AddRenderEngine(mRenderEngine);
    mRadar->Start(windowSize, settings.Game.TimeScale);
}

ATCOSApp::~ATCOSApp()
{
    ATCOS_INFO("Game Shutdown");
}

void ATCOSApp::RunLoop()
{
    ZoneScoped;
    sf::View view = mWindow.getDefaultView();

    // Clamp so a stall (window drag, breakpoint) doesn't teleport aircraft
    static constexpr float kMaxFrameTime = 0.1f;
    sf::Clock frameClock;
    while (mWindow.isOpen())
    {
        const float dt = std::min(frameClock.restart().asSeconds(), kMaxFrameTime);
        while (const std::optional event = mWindow.pollEvent())
        {
            if (event->is<sf::Event::Closed>())
            {
                mWindow.close();
                ATCOS_INFO("Window closed");
            }
            if (const auto* resized = event->getIf<sf::Event::Resized>())
            {
                view.setSize(
                    {static_cast<float>(resized->size.x), static_cast<float>(resized->size.y)});
                view.setCenter({view.getSize().x / 2.f, view.getSize().y / 2.f});
                mWindow.setView(view);
            }
            if (mWatch)
                mWatch->HandleInputs(event, mWindow);
            else
                mRadar->HandleInputs(event, mWindow);
        }

        mWindow.clear(sf::Color{10, 14, 20});

        if (mWatch)
        {
            mWatch->Update(dt);
        }
        else
        {
            if (mWindow.hasFocus()) mRadar->UpdateHeldKeys(dt);
            mRadar->Update(dt);
        }
        mRenderEngine->draw(mWindow);

        mWindow.display();
        FrameMark;
    }
}
