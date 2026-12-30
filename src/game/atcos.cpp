#include "atcos.hpp"
#include <spdlog/spdlog.h>
#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Shape.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/System/String.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window.hpp>
#include <SFML/Window/WindowEnums.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tracy/Tracy.hpp>
#include "Http.hpp"
#include "core/feed.hpp"
#include "graphics/RadarControl.hpp"
#include "graphics/RenderEngine.hpp"
#include "graphics/Theme.hpp"
#include "log.hpp"

namespace
{
constexpr const char* kDefaultReplay = "assets/replays/egll-sample.txt";
constexpr const char* kLocalConfig = "GameConfiguration.local.toml";
constexpr const char* kAirportDb = "assets/airports.txt";
constexpr const char* kMenuFile = "StartMenu.toml";  // the menu's last choice
constexpr const char* kSaveFile = "saved-game.txt";  // the game in progress

constexpr const char* kUsage =
    "Usage: ATCOS [options]\n"
    "\n"
    "With no options, opens the start menu.\n"
    "\n"
    "  --watch [file]   watch recorded real traffic (default: the bundled Heathrow sample)\n"
    "  --speed N        replay speed for --watch (default 1)\n"
    "  --live           watch live traffic ([Live] in GameConfiguration.toml)\n"
    "  --record file    with --live: save the traffic to a file --watch can replay\n"
    "  --game           play the game ([Game] in GameConfiguration.toml);\n"
    "                   with --watch or --live: with that traffic\n"
    "  --help           show this help\n";

// Prints the problem and the usage, and ends the program
[[noreturn]] void UsageError(const std::string& problem)
{
    std::cerr << "ATCOS: " << problem << "\n\n" << kUsage;
    std::exit(EXIT_FAILURE);
}

// Something asked for on the command line can't be done: say why and end the program,
// rather than quietly starting something else
[[noreturn]] void Fail(const std::string& problem)
{
    ATCOS_ERROR("{}", problem);
    std::cerr << "ATCOS: " << problem << "\n";
    std::exit(EXIT_FAILURE);
}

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

// The window icon, drawn rather than loaded: a range ring and a blip on the scope colour
sf::Image MakeIcon()
{
    static constexpr unsigned kSize = 32;
    static constexpr float kCentre = (kSize - 1) / 2.f;
    sf::Image icon({kSize, kSize}, sf::Color::Transparent);
    for (unsigned y = 0; y < kSize; ++y)
        for (unsigned x = 0; x < kSize; ++x)
        {
            const float dx = static_cast<float>(x) - kCentre;
            const float dy = static_cast<float>(y) - kCentre;
            const float r = std::hypot(dx, dy);
            if (r > 15.5f) continue;
            sf::Color c = theme::kBackground;
            if (r > 14.f || std::abs(r - 9.5f) < 0.8f) c = theme::kMapLabel;        // rim, ring
            if (std::abs(dx - 3.5f) + std::abs(dy + 3.5f) < 3.f) c = theme::kGood;  // blip
            icon.setPixel({x, y}, c);
        }
    return icon;
}

GameMode ModeNamed(const std::string& name)
{
    return name == "Challenge" ? GameMode::Challenge : GameMode::Endless;
}

std::optional<AirportRecord> LookupAirport(const std::string& icao)
{
    if (icao.empty()) return std::nullopt;
    std::ifstream db(kAirportDb);
    auto airport = FindAirport(db, icao);
    if (!airport)
    {
        ATCOS_WARN("Airport '{}' not in {}", icao, kAirportDb);
        return airport;
    }
    // Where its flights come from and go to
    static constexpr std::size_t kNeighbours = 12;
    db.clear();
    db.seekg(0);
    airport->nearby = NearbyAirports(db, airport->reference, kNeighbours);
    return airport;
}

// Replay files for the menu: the bundled ones, then the player's own recordings
std::vector<std::string> Recordings()
{
    std::vector<std::string> files;
    for (const char* dir : {"assets/replays", "recordings"})
    {
        std::error_code ec;
        std::vector<std::string> inDir;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
            if (entry.path().extension() == ".txt") inDir.push_back(entry.path().string());
        std::sort(inDir.begin(), inDir.end());
        files.insert(files.end(), inDir.begin(), inDir.end());
    }
    return files;
}

ReplaySource LoadReplay(const std::string& path)
{
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open recording '" + path + "'");
    auto replay = ReplaySource::Load(file);
    if (!replay)
        throw std::runtime_error("'" + path + "' is not an ATCOS traffic file (no '# ref' header)");
    return std::move(*replay);
}
}  // namespace

void ATCOSApp::SetUiScale(float windowHeight)
{
    const float configured = mConfig.GetSettings().Window.UiScale;
    theme::gUiScale = configured > 0.f ? configured : theme::AutoUiScale(windowHeight);
}

ATCOSApp::ATCOSApp(const std::string& exe, const std::vector<std::string>& args)
{
    Log::Init();

    std::optional<std::string> watchFile;
    std::optional<std::string> recordFile;
    bool live = false;
    bool game = false;
    float speed = 1.f;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string& arg = args[i];
        const bool hasValue = i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0;
        if (arg == "--help" || arg == "-h")
        {
            std::cout << kUsage;
            std::exit(EXIT_SUCCESS);
        }
        if (arg == "--watch")
            watchFile = hasValue ? std::filesystem::absolute(args[++i]).string() : kDefaultReplay;
        else if (arg == "--live")
            live = true;
        else if (arg == "--game")
            game = true;
        else if (arg == "--record" || arg == "--speed")
        {
            if (!hasValue) UsageError(arg + " needs a value");
            const std::string& value = args[++i];
            if (arg == "--record")
                recordFile = std::filesystem::absolute(value).string();
            else
            {
                char* end = nullptr;
                speed = std::strtof(value.c_str(), &end);
                if (*end != '\0' || !(speed > 0.f)) UsageError("--speed needs a number above 0");
            }
        }
        else
            UsageError("unknown option '" + arg + "'");
    }
    if (live && watchFile) UsageError("use --watch or --live, not both");
    if (recordFile && !live) UsageError("--record only works with --live");
    ATCOS_INFO("Game Starting Up");  // after the arguments: --help prints only the usage

    // Config, assets and recordings are found next to the executable, wherever it is
    // started from (file arguments above were made absolute first)
    std::error_code cdError;
    std::filesystem::current_path(ExecutableDir(exe), cdError);
    if (cdError) ATCOS_WARN("Cannot change to the executable's folder: {}", cdError.message());

    mConfig.parseFile("GameConfiguration.toml");
    // Untracked per-user overrides (e.g. a private location for --live)
    if (std::filesystem::exists(kLocalConfig)) mConfig.parseFile(kLocalConfig);
    Settings& settings = mConfig.GetSettings();
    // The menu starts from the settings, then from what was chosen last time
    settings.Menu = {0,
                     settings.Game.Airport,
                     kDefaultReplay,
                     settings.Live.Provider,
                     settings.Game.TimeScale,
                     settings.Game.Mode};
    if (std::filesystem::exists(kMenuFile)) mConfig.parseFile(kMenuFile);

    mWindow = sf::RenderWindow(sf::VideoMode({settings.Window.Width, settings.Window.Height}),
                               settings.Window.Title, sf::Style::Default);
    mWindow.setFramerateLimit(settings.Window.FPS);
    const sf::Image icon = MakeIcon();
    mWindow.setIcon(icon);
    // Small enough for a laptop split screen, big enough for the HUD and data blocks
    static constexpr sf::Vector2u kMinWindowSize{720, 560};
    mWindow.setMinimumSize(kMinWindowSize);
    if (settings.Window.PositionX && settings.Window.PositionY)
        mWindow.setPosition({*settings.Window.PositionX, *settings.Window.PositionY});
    else  // centred: not every window manager places a new window there by itself
    {
        const sf::Vector2i screen(sf::VideoMode::getDesktopMode().size);
        const sf::Vector2i window(mWindow.getSize());
        mWindow.setPosition((screen - window) / 2);
    }
    SetUiScale(static_cast<float>(settings.Window.Height));
    mRenderEngine = std::make_shared<RenderEngine>();

    // No options: the start menu. Any option starts what it asks for directly
    if (args.empty())
    {
        ShowMenu();
        return;
    }
    Launch launch;
    launch.traffic = live        ? Launch::Traffic::Live
                     : watchFile ? Launch::Traffic::Recording
                                 : Launch::Traffic::None;
    launch.game = game || launch.traffic == Launch::Traffic::None;
    launch.airport = settings.Game.Airport;
    launch.timeScale = settings.Game.TimeScale;
    launch.mode = settings.Game.Mode;
    launch.recording = watchFile.value_or("");
    launch.speed = speed;
    launch.provider = settings.Live.Provider;
    launch.recordFile = recordFile;
    try
    {
        Start(launch);
    }
    catch (const std::runtime_error& e)
    {
        Fail(e.what());
    }
}

void ATCOSApp::SetTitle(const std::string& where, const std::string& mode)
{
    // What is running and where, e.g. "ATCOS — EGLL — live"
    std::string title = mConfig.GetSettings().Window.Title;
    for (const std::string* part : {&where, &mode})
        if (!part->empty()) title += " \u2014 " + *part;
    mWindow.setTitle(sf::String::fromUtf8(title.begin(), title.end()));
}

void ATCOSApp::Start(const Launch& launch)
{
    const Settings& settings = mConfig.GetSettings();

    // Real traffic, if asked for: a live feed or a recording
    std::unique_ptr<TrafficSource> source;
    std::optional<AirportRecord> sourceAirport;  // the airport the traffic is centred on
    if (launch.traffic == Launch::Traffic::Live)
    {
#ifndef ATCOS_HAS_CURL
        throw std::runtime_error(
            "live traffic needs HTTP support, and this build has none: install the libcurl "
            "development package (libcurl4-openssl-dev) and rebuild");
#endif
        const auto& cfg = settings.Live;
        sourceAirport = LookupAirport(cfg.Airport);
        if (!cfg.Airport.empty() && !sourceAirport)
            throw std::runtime_error("[Live] Airport '" + cfg.Airport + "' is not in " +
                                     kAirportDb +
                                     " (or set Airport = \"\" and give Latitude/Longitude)");
        const GeoPoint centre =
            sourceAirport ? sourceAirport->reference : GeoPoint{cfg.Latitude, cfg.Longitude};
        const std::string name = sourceAirport ? sourceAirport->icao : cfg.Name;
        auto provider = MakeFeedProvider(launch.provider, centre, cfg.RadiusNM);
        if (!provider)
            throw std::runtime_error("unknown [Live] Provider '" + launch.provider +
                                     "' (use adsb.lol, adsb.fi or opensky)");
        ATCOS_INFO("Live: {} within {} NM of {}", provider->name, cfg.RadiusNM, name);
        const auto interval = std::chrono::milliseconds(
            static_cast<int>(std::max(provider->minPollSeconds, cfg.PollSeconds) * 1000.f));
        LiveFeed::Fetch fetch = [url = provider->url] { return HttpSend({url, {}, {}}); };
        if (provider->name == "opensky")
        {
            fetch =
                OpenSkyFetch(provider->url, cfg.OpenSkyClientId, cfg.OpenSkyClientSecret, HttpSend);
            ATCOS_INFO("OpenSky: {}",
                       cfg.OpenSkyClientId.empty() ? "anonymous" : "API client credentials");
        }
        auto feed = std::make_unique<LiveFeed>(std::move(fetch), interval, provider->parse);
        source =
            std::make_unique<TrafficSource>(std::move(feed), name, centre, provider->attribution);
    }
    else if (launch.traffic == Launch::Traffic::Recording)
    {
        ReplaySource replay = LoadReplay(launch.recording);
        ATCOS_INFO("Replay: {} ({:.0f} s)", replay.Name(), replay.Duration());
        sourceAirport = LookupAirport(replay.Name());  // draws runways if known
        source = std::make_unique<TrafficSource>(std::move(replay), launch.speed);
    }

    const sf::Vector2u windowSize = mWindow.getSize();
    if (source && !launch.game)
    {
        SetTitle(sourceAirport ? sourceAirport->icao : source->Name(),
                 source->IsLive() ? "live" : "replay");
        mWatch = std::make_shared<WatchControl>(std::move(source));
        if (sourceAirport) mWatch->SetAirport(*sourceAirport);
        mWatchAirport = sourceAirport;
        if (launch.recordFile) (void) mWatch->StartRecording(*launch.recordFile);
        mWatch->AddRenderEngine(mRenderEngine);
        mWatch->Start(windowSize);
        return;
    }
    // The game: at the airport asked for, or where the real traffic is
    auto airport = LookupAirport(launch.airport);
    const bool airportMissing = !launch.airport.empty() && !airport;
    if (!airport && source) airport = sourceAirport;
    const bool seeded = source != nullptr;
    StartGame(airport, launch.timeScale, std::move(source));
    mRadar->SetMode(ModeNamed(launch.mode));
    if (launch.tutorial)
    {
        mRadar->StartTutorial();
        return;
    }
    if (!seeded) mRadar->SaveTo(kSaveFile);  // real traffic can't be resumed
    if (launch.resume)
    {
        std::ifstream saved(kSaveFile);
        if (!mRadar->Resume(saved))
        {
            mRadar.reset();
            throw std::runtime_error(std::string("cannot read the saved game in ") + kSaveFile);
        }
    }
    // A typo in the config shouldn't go unnoticed: the game may be started without a
    // terminal to read the log in
    if (airportMissing)
        mRadar->ShowError("[Game] Airport '" + launch.airport + "' not found, playing " +
                          (airport ? airport->icao : std::string("the built-in airport")));
}

void ATCOSApp::StartGame(const std::optional<AirportRecord>& airport, float timeScale,
                         std::unique_ptr<TrafficSource> source)
{
    SetTitle(airport ? airport->icao : "", !source            ? ""
                                           : source->IsLive() ? "live traffic"
                                                              : "recorded traffic");
    mRadar = std::make_shared<RadarControl>();
    mRadar->AddRenderEngine(mRenderEngine);
    mRadar->Start(mWindow.getSize(), timeScale, airport, std::move(source));
    mRadar->SetOptions(&mConfig.GetSettings().Menu);
}

void ATCOSApp::PlayWatchedTraffic()
{
    // The same feed or recording, from where it is now, at the airport being watched
    auto source = mWatch->TakeSource();
    mRenderEngine->ClearDrawables();
    mWatch.reset();
    StartGame(mWatchAirport, mConfig.GetSettings().Game.TimeScale, std::move(source));
    mRadar->SetMode(ModeNamed(mConfig.GetSettings().Game.Mode));
    mSwallowChar = true;
}

void ATCOSApp::ShowMenu()
{
    if (mRadar) mConfig.SaveMenu(kMenuFile);  // what the settings page changed
    mRenderEngine->ClearDrawables();
    mRadar.reset();
    mWatch.reset();  // stops a live feed (and a recording)
    SetTitle("", "");

    const Settings& settings = mConfig.GetSettings();
    StartMenu::Options options;
    options.recordings = Recordings();
    options.providers = {"adsb.lol", "adsb.fi", "opensky"};
    options.liveCentre = settings.Live.Airport.empty() ? settings.Live.Name : settings.Live.Airport;
    options.airportName = [](const std::string& icao) -> std::optional<std::string>
    {
        std::ifstream db(kAirportDb);
        auto airport = FindAirport(db, icao);
        return airport ? std::optional(airport->name) : std::nullopt;
    };
    std::ifstream saved(kSaveFile);
    if (const auto airport = RadarControl::SavedAirport(saved))
        options.savedGame = airport->empty() ? "ATCOS aerodrome" : *airport;
    mMenu = std::make_unique<StartMenu>(settings.Menu, std::move(options), mWindow.getSize());
}

void ATCOSApp::StartFromMenu(StartMenu::Item item)
{
    using Item = StartMenu::Item;
    if (item == Item::Quit)
    {
        mWindow.close();
        return;
    }
    // The game's settings page changes these, so they are the menu's choice from now
    Settings::_Menu& state = mConfig.GetSettings().Menu;
    state = mMenu->State();
    state.Item = static_cast<int>(item);
    Launch launch;
    launch.tutorial = item == Item::Tutorial;
    launch.game = item == Item::Continue || item == Item::Play || launch.tutorial ||
                  item == Item::PlayAirport || item == Item::PlayRecording ||
                  item == Item::PlayLive;
    launch.traffic = item == Item::WatchRecording || item == Item::PlayRecording
                         ? Launch::Traffic::Recording
                     : item == Item::WatchLive || item == Item::PlayLive ? Launch::Traffic::Live
                                                                         : Launch::Traffic::None;
    if (item == Item::PlayAirport) launch.airport = state.Airport;
    if (item == Item::Continue)
    {
        std::ifstream saved(kSaveFile);
        launch.airport = RadarControl::SavedAirport(saved).value_or("");
        launch.resume = true;
    }
    launch.timeScale = state.TimeScale;
    launch.mode = state.Mode;
    launch.recording = state.Recording;
    launch.provider = state.Provider;
    try
    {
        Start(launch);
    }
    catch (const std::runtime_error& e)
    {
        ATCOS_ERROR("{}", e.what());
        mMenu->ShowError(e.what());
        return;
    }
    mConfig.SaveMenu(kMenuFile);
    mMenu.reset();
}

ATCOSApp::~ATCOSApp()
{
    if (mRadar) mConfig.SaveMenu(kMenuFile);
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
                SetUiScale(static_cast<float>(resized->size.y));
                if (mMenu)
                    mMenu->Resize(resized->size);
                else if (mWatch)
                    mWatch->Resize(resized->size);
                else
                    mRadar->Resize(resized->size);
            }
            if (mMenu)
            {
                if (const auto item = mMenu->HandleEvent(*event, mWindow)) StartFromMenu(*item);
                continue;
            }
            if (mSwallowChar && event->is<sf::Event::TextEntered>())
            {
                mSwallowChar = false;
                continue;
            }
            if (mWatch)
                mWatch->HandleInputs(event, mWindow);
            else
                mRadar->HandleInputs(event, mWindow);
            if ((mWatch && mWatch->WantsMenu()) || (mRadar && mRadar->WantsMenu())) ShowMenu();
            if (mWatch && mWatch->WantsGame()) PlayWatchedTraffic();
        }

        mWindow.clear(theme::kBackground);

        if (mMenu)
        {
            mWindow.draw(*mMenu);
        }
        else if (mWatch)
        {
            mWatch->Update(dt);
        }
        else
        {
            mRadar->Update(dt);
        }
        mRenderEngine->draw(mWindow);

        mWindow.display();
        FrameMark;
    }
}
