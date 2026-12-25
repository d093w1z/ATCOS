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
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <memory>
#include <tracy/Tracy.hpp>
#include "graphics/RadarControl.hpp"
#include "graphics/RenderEngine.hpp"
#include "Http.hpp"
#include "core/feed.hpp"
#include "log.hpp"

namespace
{
constexpr const char* kDefaultReplay = "assets/replays/egll-sample.txt";
constexpr const char* kLocalConfig = "GameConfiguration.local.toml";
constexpr const char* kAirportDb = "assets/airports.txt";

// The folder the executable is in: config and assets live next to it
std::filesystem::path ExecutableDir(const std::string& exe)
{
    std::error_code ec;
#ifdef __linux__
    // argv[0] is just "ATCOS" when started through PATH
    if (auto self = std::filesystem::canonical("/proc/self/exe", ec); !ec)
        return self.parent_path();
#endif
    return std::filesystem::absolute(exe, ec).parent_path();
}

std::optional<AirportRecord> LookupAirport(const std::string& icao)
{
    if (icao.empty()) return std::nullopt;
    std::ifstream db(kAirportDb);
    auto airport = FindAirport(db, icao);
    if (!airport) ATCOS_WARN("Airport '{}' not in {}", icao, kAirportDb);
    return airport;
}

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

ATCOSApp::ATCOSApp(const std::string& exe, const std::vector<std::string>& args)
{
    Log::Init();
    ATCOS_INFO("Game Starting Up");

    std::optional<std::string> watchFile;
    std::optional<std::string> recordFile;
    bool live = false;
    bool game = false;
    float speed = 1.f;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const bool hasValue = i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0;
        if (args[i] == "--watch")
            watchFile = hasValue ? std::filesystem::absolute(args[++i]).string() : kDefaultReplay;
        else if (args[i] == "--live")
            live = true;
        else if (args[i] == "--game")
            game = true;
        else if (args[i] == "--record" && hasValue)
            recordFile = std::filesystem::absolute(args[++i]).string();
        else if (args[i] == "--speed" && hasValue)
            speed = std::max(0.f, std::strtof(args[++i].c_str(), nullptr));
        else
            ATCOS_WARN("Ignoring argument '{}'", args[i]);
    }

    // Config, assets and recordings are found next to the executable, wherever it is
    // started from (file arguments above were made absolute first)
    std::error_code cdError;
    std::filesystem::current_path(ExecutableDir(exe), cdError);
    if (cdError) ATCOS_WARN("Cannot change to the executable's folder: {}", cdError.message());

    mConfig.parseFile("GameConfiguration.toml");
    // Untracked per-user overrides (e.g. a private location for --live)
    if (std::filesystem::exists(kLocalConfig)) mConfig.parseFile(kLocalConfig);
    Settings& settings = mConfig.GetSettings();

    mWindow = sf::RenderWindow(sf::VideoMode({settings.Window.Width, settings.Window.Height}),
                               settings.Window.Title, sf::Style::Default);
    mWindow.setFramerateLimit(settings.Window.FPS);
    // Small enough for a laptop split screen, big enough for the HUD and data blocks
    static constexpr sf::Vector2u kMinWindowSize{480, 360};
    mWindow.setMinimumSize(kMinWindowSize);
    mWindow.setPosition(sf::Vector2i({settings.Window.PositionX, settings.Window.PositionY}));

    // Real traffic, if asked for: a live feed or a recording
    std::unique_ptr<TrafficSource> source;
    std::optional<AirportRecord> sourceAirport;  // the airport the traffic is centred on
    if (live)
    {
        const auto& cfg = settings.Live;
        sourceAirport = LookupAirport(cfg.Airport);
        const GeoPoint centre =
            sourceAirport ? sourceAirport->reference : GeoPoint{cfg.Latitude, cfg.Longitude};
        const std::string name = sourceAirport ? sourceAirport->icao : cfg.Name;
        if (auto provider = MakeFeedProvider(cfg.Provider, centre, cfg.RadiusNM))
        {
            ATCOS_INFO("Live: {} within {} NM of {}", provider->name, cfg.RadiusNM, name);
            const auto interval = std::chrono::milliseconds(static_cast<int>(
                std::max(provider->minPollSeconds, cfg.PollSeconds) * 1000.f));
            LiveFeed::Fetch fetch = [url = provider->url] { return HttpSend({url, {}, {}}); };
            if (provider->name == "opensky")
            {
                fetch = OpenSkyFetch(provider->url, cfg.OpenSkyClientId, cfg.OpenSkyClientSecret,
                                     HttpSend);
                ATCOS_INFO("OpenSky: {}", cfg.OpenSkyClientId.empty() ? "anonymous"
                                                                       : "API client credentials");
            }
            auto feed = std::make_unique<LiveFeed>(std::move(fetch), interval, provider->parse);
            source = std::make_unique<TrafficSource>(std::move(feed), name, centre,
                                                     provider->attribution);
        }
        else
            ATCOS_ERROR("Unknown [Live] Provider '{}' (use adsb.lol, adsb.fi or opensky)",
                        cfg.Provider);
    }
    else if (watchFile)
    {
        if (auto replay = LoadReplay(*watchFile))
        {
            ATCOS_INFO("Replay: {} ({:.0f} s)", replay->Name(), replay->Duration());
            sourceAirport = LookupAirport(replay->Name());  // draws runways if known
            source = std::make_unique<TrafficSource>(std::move(*replay), speed);
        }
    }

    mRenderEngine = std::make_shared<RenderEngine>();
    const sf::Vector2u windowSize{settings.Window.Width, settings.Window.Height};
    if (source && !game)
    {
        mWatch = std::make_shared<WatchControl>(std::move(source));
        if (sourceAirport) mWatch->SetAirport(*sourceAirport);
        if (recordFile) (void)mWatch->StartRecording(*recordFile);
        mWatch->AddRenderEngine(mRenderEngine);
        mWatch->Start(windowSize);
        return;
    }
    // The game: at [Game] Airport, or where the real traffic is
    auto airport = LookupAirport(settings.Game.Airport);
    if (!airport && source) airport = sourceAirport;
    mRadar = std::make_shared<RadarControl>();
    mRadar->AddRenderEngine(mRenderEngine);
    mRadar->Start(windowSize, settings.Game.TimeScale, airport, std::move(source));
}

ATCOSApp::~ATCOSApp()
{
    ATCOS_INFO("Game Shutdown");
}

void ATCOSApp::RunLoop()
{
    ZoneScoped;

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
            // A minimised window can report a zero size: nothing to lay out then
            if (const auto* resized = event->getIf<sf::Event::Resized>();
                resized && resized->size.x > 0 && resized->size.y > 0)
            {
                // One px per px: the controls lay themselves out for the new size
                mWindow.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(resized->size))));
                if (mWatch)
                    mWatch->Resize(resized->size);
                else
                    mRadar->Resize(resized->size);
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
