#include "WatchControl.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <utility>

#include "Theme.hpp"
#include "UiFont.hpp"
#include "log.hpp"

namespace
{
// Starting view: 30 NM around the centre point in the smaller window dimension
constexpr Rect kHomeView{-30.f, 30.f, -30.f, 30.f};
// Replay controls: Left/Right seek this far, +/- double or halve the speed within limits
constexpr double kSeekSec = 30.0;
constexpr float kMinSpeed = 0.25f;
constexpr float kMaxSpeed = 64.f;

std::string MinSec(double seconds)
{
    const auto secs = static_cast<int>(seconds);
    std::ostringstream ss;
    ss << secs / 60 << ":" << std::setw(2) << std::setfill('0') << secs % 60;
    return ss.str();
}
}  // namespace

WatchControl::WatchControl(std::unique_ptr<TrafficSource> source)
    : mSource(std::move(source)),
      mTraffic(LocalProjection(mSource->Centre())),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mStatus(std::make_shared<sf::Text>(UiFont())),
      mAttributionText(std::make_shared<sf::Text>(UiFont()))
{
}

bool WatchControl::StartRecording(const std::string& path)
{
    if (!mSource->IsLive()) return false;
    StopRecording();
    if (const auto dir = std::filesystem::path(path).parent_path(); !dir.empty())
        std::filesystem::create_directories(dir);
    mRecord.open(path);
    if (!mRecord)
    {
        mNotice = "cannot write " + path;
        ATCOS_ERROR("Cannot write recording '{}'", path);
        return false;
    }
    mRecordPath = path;
    std::string refName = mSource->Name();  // the header is whitespace-separated
    std::replace(refName.begin(), refName.end(), ' ', '_');
    mRecord << std::fixed << std::setprecision(4) << "# ATCOS traffic v1\n# ref " << refName
            << ' ' << mSource->Centre().lat << ' ' << mSource->Centre().lon << "\n# source "
            << mSource->Attribution()
            << "\n# time icao24 callsign type lat lon altFt gsKt trackDeg vrateFpm\n";
    mNotice.clear();
    ATCOS_INFO("Recording to {}", path);
    return true;
}

void WatchControl::StopRecording()
{
    if (mRecordPath.empty()) return;
    mRecord.close();
    mNotice = "saved " + std::filesystem::path(mRecordPath).filename().string();
    ATCOS_INFO("Recording saved: {}", mRecordPath);
    mRecordPath.clear();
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
    // No ILS cones: they are the game's clearance zones, and which way the real traffic
    // is landing isn't known
    if (mAirspace) mAirspaceShape->Build(mTransform, *mAirspace, false);
}

void WatchControl::Start(sf::Vector2u windowSize)
{
    mWindowSize = {static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};

    mTransform.Fit(kHomeView, mWindowSize);
    RebuildScope();

    mAttributionText->setString("Traffic data: " + mSource->Attribution());
    mAttributionText->setFillColor(theme::kCredit);
    LayOutHud();
}

void WatchControl::LayOutHud()
{
    mStatus->setCharacterSize(theme::TextPx(12));
    mStatus->setPosition({theme::Px(8.f), theme::Px(6.f)});
    mAttributionText->setCharacterSize(theme::TextPx(10));
    mAttributionText->setPosition({theme::Px(8.f), mWindowSize.y - theme::Px(18.f)});
}

void WatchControl::Resize(sf::Vector2u windowSize)
{
    const sf::Vector2f newSize{static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};
    mTransform.Resize(mWindowSize, newSize);
    mWindowSize = newSize;
    LayOutHud();
    RebuildScope();
}

void WatchControl::Update(float dt)
{
    bool restarted = false;
    const auto reports = mSource->Poll(mPaused ? 0.f : dt, restarted);
    if (restarted)  // looped or seeked: no trails across the jump
    {
        mTraffic.Clear();
        mShapes.clear();
    }
    for (const auto& report : reports)
    {
        if (mTraffic.Ingest(report) && !mRecordPath.empty())
            mRecord << FormatReport(report) << '\n';
    }
    if (!mRecordPath.empty()) mRecord.flush();  // a crash or kill still leaves a usable file
    mTraffic.Prune(mSource->Clock());
    const auto tracks = mTraffic.Snapshot(mSource->Clock());

    // One shape per tracked aircraft; drop shapes for aircraft no longer tracked
    std::map<std::string, std::shared_ptr<AircraftShape>> shapes;
    std::vector<AircraftShape*> declutter;
    for (const auto& track : tracks)
    {
        const auto existing = mShapes.find(track.last.icao24);
        auto& shape = shapes[track.last.icao24];
        shape = existing != mShapes.end() ? existing->second : std::make_shared<AircraftShape>();
        shape->Sync(AircraftShape::Blip{track.position, track.last.trackDeg,
                                        track.last.groundSpeedKt, Label(track)},
                    {}, mTransform);
        declutter.push_back(shape.get());
    }
    mShapes = std::move(shapes);
    // Free area for data blocks: below the status line, above the attribution
    const float kTopBar = theme::Px(30.f);
    const float kBottomBar = theme::Px(22.f);
    AircraftShape::Declutter(
        declutter, {{0.f, kTopBar}, {mWindowSize.x, mWindowSize.y - kTopBar - kBottomBar}});

    bool healthy = true;
    mStatus->setString(StatusLine(tracks.size(), healthy));
    mStatus->setFillColor(healthy ? theme::kGood : theme::kWarning);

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
    if (!mSource->IsLive())
    {
        ss << "WATCH  " << mSource->Name() << "  replay " << MinSec(mSource->Clock()) << " / "
           << MinSec(mSource->Duration()) << "  x" << mSource->Speed()
           << (mPaused ? "  PAUSED" : "") << "  " << aircraft << " aircraft  [Esc] menu";
        healthy = !mPaused;  // paused shows in amber
        return ss.str();
    }

    // A feed that hasn't answered for a few polls is shown as stale
    static constexpr double kStaleFeedSec = 20.0;
    const LiveFeed::Status status = mSource->FeedStatus();
    const double age = WallClockSeconds() - status.lastSuccess;
    ss << "LIVE  " << mSource->Name() << "  " << aircraft << " aircraft";
    if (status.successes == 0)
        ss << "  connecting...";
    else
        ss << "  updated " << static_cast<int>(age) << "s ago";
    if (!status.lastError.empty()) ss << "  feed error: " << status.lastError;
    ss << (mRecordPath.empty() ? "  [R] record" : "  REC [R] stop") << "  [Esc] menu";
    if (!mNotice.empty()) ss << "  " << mNotice;
    healthy = status.lastError.empty() && (status.successes == 0 || age < kStaleFeedSec);
    return ss.str();
}

void WatchControl::HandleInputs(const std::optional<sf::Event>& event,
                                const sf::RenderWindow& window)
{
    if (!event) return;
    // Zoom and pan; Home goes back to the starting view
    if (mNavigation.HandleEvent(*event, window, mTransform))
    {
        RebuildScope();
        return;
    }
    if (const auto* key = event->getIf<sf::Event::KeyPressed>();
        key && key->code == sf::Keyboard::Key::Home)
    {
        mTransform.Fit(kHomeView, mWindowSize);
        RebuildScope();
        return;
    }
    if (const auto* key = event->getIf<sf::Event::KeyPressed>();
        key && key->code == sf::Keyboard::Key::Escape)
    {
        mWantsMenu = true;
        return;
    }
    // Replay: Space pauses, +/- change the speed, Left/Right seek
    if (const auto* key = event->getIf<sf::Event::KeyPressed>(); key && !mSource->IsLive())
    {
        using Key = sf::Keyboard::Key;
        const float speed = mSource->Speed();
        switch (key->code)
        {
            case Key::Space:
                mPaused = !mPaused;
                return;
            case Key::Equal:
            case Key::Add:
                mSource->SetSpeed(std::min(speed * 2.f, kMaxSpeed));
                return;
            case Key::Hyphen:
            case Key::Subtract:
                mSource->SetSpeed(std::max(speed / 2.f, kMinSpeed));
                return;
            case Key::Left:
                mSource->Seek(mSource->Clock() - kSeekSec);
                return;
            case Key::Right:
                mSource->Seek(mSource->Clock() + kSeekSec);
                return;
            default:
                break;
        }
    }
    if (const auto* key = event->getIf<sf::Event::KeyPressed>();
        key && key->code == sf::Keyboard::Key::R && mSource->IsLive())
    {
        if (!mRecordPath.empty())
        {
            StopRecording();
            return;
        }
        // recordings/<NAME>-<UTC date>-<time>.txt next to the executable's working dir
        const std::time_t now = std::time(nullptr);
        std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &now);
#else
        gmtime_r(&now, &utc);
#endif
        std::ostringstream path;
        path << "recordings/" << mSource->Name() << "-" << std::put_time(&utc, "%Y%m%d-%H%M%S")
             << ".txt";
        (void)StartRecording(path.str());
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
