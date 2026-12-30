#include "RadarControl.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "Theme.hpp"
#include "UiFont.hpp"
#include "core/scores.hpp"
#include "core/seed.hpp"
#include "log.hpp"

namespace
{
// A data block's value as the clearance panel's row
ClearancePanel::Field PanelField(AircraftShape::Field field)
{
    switch (field)
    {
        case AircraftShape::Field::Level:
            return ClearancePanel::Field::Level;
        case AircraftShape::Field::Speed:
            return ClearancePanel::Field::Speed;
        case AircraftShape::Field::Heading:
            return ClearancePanel::Field::Heading;
    }
    return ClearancePanel::Field::Heading;
}
}  // namespace

RadarControl::RadarControl()
    : mCommandInput(std::make_shared<CommandInput>()),
      mGameOverlay(std::make_shared<GameOverlay>()),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mAirspaceShape(std::make_shared<AirspaceShape>()),
      mHeadingDragLine(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines, 2)),
      mDragLabel(std::make_shared<sf::Text>(UiFont())),
      mPredictivePath(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines)),
      mGhosts(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines)),
      mAttributionText(std::make_shared<sf::Text>(UiFont())),
      mEventCues(std::make_shared<EventCues>()),
      mAlertList(std::make_shared<AlertList>()),
      mPanel(std::make_shared<ClearancePanel>()),
      mSidebar(std::make_shared<GameSidebar>()),
      mSettings(std::make_shared<SettingsPanel>()),
      mWindArrow(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines)),
      mWindText(std::make_shared<sf::Text>(UiFont())),
      mRangeVerts(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines)),
      mRouteVerts(std::make_shared<sf::VertexArray>(sf::PrimitiveType::LineStrip)),
      mHoldVerts(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines)),
      mPromptBg(std::make_shared<sf::RectangleShape>()),
      mPromptText(std::make_shared<sf::Text>(UiFont()))
{
    mDragLabel->setFillColor(theme::kSelected);
    mDragLabel->setOutlineColor(theme::kPanel);
    ATCOS_INFO("Radar Initialized!");
}

RadarControl::~RadarControl()
{
    Save();
}

void RadarControl::SaveTo(std::string path)
{
    if (!mSeed) mSavePath = std::move(path);
}

void RadarControl::Save()
{
    mSinceSave = 0.f;
    if (mSavePath.empty()) return;
    std::error_code ec;
    if (IsGameOver())
    {
        std::filesystem::remove(mSavePath, ec);  // nothing to carry on with
        return;
    }
    std::ofstream out(mSavePath);
    out << "airport " << (mAirport.empty() ? "-" : mAirport) << "\n";
    mSim.Save(out);
    if (!out) ATCOS_WARN("Cannot save the game to {}", mSavePath);
}

std::optional<std::string> RadarControl::SavedAirport(std::istream& saved)
{
    std::string key;
    std::string airport;
    if (!(saved >> key >> airport) || key != "airport") return std::nullopt;
    return airport == "-" ? "" : airport;
}

bool RadarControl::Resume(std::istream& saved)
{
    std::string airportLine;
    std::getline(saved, airportLine);
    if (!mSim.Load(saved))
    {
        mSavePath.clear();  // keep the file: don't save this new game over it
        return false;
    }
    // Saved in a window of another size, maybe: show its whole sector.
    // ponytail: a real airport's gates are made for this window's sector, so they can
    // differ a little from the saved game's; save the gates too if that matters.
    mTransform.Fit(mSim.GetSector(), mScope);
    RebuildScope();
    mShapes.clear();
    Deselect();
    ATCOS_INFO("Resumed a saved game: {} aircraft, score {}", mSim.GetAircraft().size(),
               mSim.GetSession().score);
    return true;
}

void RadarControl::SetOptions(Settings::_Menu* options)
{
    mOptions = options;
    ApplyOptions();
}

void RadarControl::ApplyOptions()
{
    if (!mOptions) return;
    const Settings::_Menu& o = *mOptions;
    mSim.SetTrafficRate(o.Traffic == "Light" ? 0.6f : o.Traffic == "Busy" ? 1.6f : 1.f);
    mSim.SetRealistic(o.Realism == "Realistic");
    mTrailDots = o.Trails == "Off" ? 0 : o.Trails == "Long" ? 20 : 5;
    // "1 min" .. "3 min"; Off = none
    mVectorSecs =
        o.Vectors == "Off" ? 0.f : 60.f * static_cast<float>(std::atoi(o.Vectors.c_str()));
    mLabelPx = o.Labels == "Small" ? 10 : o.Labels == "Large" ? 13 : 11;
    mRings = o.Rings != "Off";
    theme::gMapBrightness = o.Map == "Dim" ? 0.6f : o.Map == "Bright" ? 1.4f : 1.f;
    mSound.SetVolume(o.Sound == "Off"    ? 0.f
                     : o.Sound == "Low"  ? 30.f
                     : o.Sound == "High" ? 100.f
                                         : 60.f);
    RebuildScope();
}

void RadarControl::HandleSettings(SettingsPanel::Action action)
{
    switch (action)
    {
        case SettingsPanel::Action::Changed:
            ApplyOptions();
            break;
        case SettingsPanel::Action::Slower:
            StepSpeed(-1);
            break;
        case SettingsPanel::Action::Faster:
            StepSpeed(1);
            break;
        case SettingsPanel::Action::Close:
            mSettingsOpen = false;
            break;
        case SettingsPanel::Action::Leave:
            mWantsMenu = true;
            break;
    }
}

void RadarControl::AddRenderEngine(std::shared_ptr<RenderEngine> re)
{
    mRenderEngine = std::move(re);
}

void RadarControl::Start(sf::Vector2u windowSize, float timeScale,
                         const std::optional<AirportRecord>& airport,
                         std::unique_ptr<TrafficSource> seed)
{
    mWindowSize = {static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};

    // Aerodrome in the middle of the scope at the default scale; the sector is the world
    // area the scope shows at that scale
    LayOutHud();
    mTransform = ScreenTransform{mScope.getCenter()};
    const Vec2 topLeft = mTransform.ToWorld(mScope.position);
    const Vec2 bottomRight = mTransform.ToWorld(mScope.position + mScope.size);
    // A window too small for the minimum sector shows it zoomed out
    const Rect sector =
        Simulation::AtLeastMinimum({topLeft.x, bottomRight.x, bottomRight.y, topLeft.y});
    mTransform.Fit(sector, mScope);
    Airspace airspace = Airspace::Builtin();
    if (airport)
    {
        const LocalProjection projection(airport->reference);
        airspace = AirportAirspace(*airport, projection);
        AddGates(airspace, *airport, projection, sector);
        ATCOS_INFO("Airport {} ({}): {} runway directions, {} gates", airport->icao,
                   airport->name, airspace.runways.size(), airspace.fixes.size());
    }
    mSim = Simulation(sector, std::random_device{}(), std::move(airspace));
    mAirport = airport ? airport->icao : "";
    mSim.SetTimeScale(timeScale);

    mSeed = std::move(seed);
    if (mSeed)
    {
        // One clock for everything: real and game aircraft move at the source's speed
        mSim.SetTimeScale(mSeed->Speed());
        mSim.SetAutoSpawn(false);
        mSeedTraffic.emplace(LocalProjection(airport ? airport->reference : mSeed->Centre()));
        mAttributionText->setString("Traffic data: " + mSeed->Attribution());
        mAttributionText->setFillColor(theme::kCredit);
        ATCOS_INFO("Traffic from {} ({})", mSeed->Name(), mSeed->IsLive() ? "live" : "replay");
    }
    LayOutHud();
    mGameOverlay->SetHelp(mSim.GetAirspace());
    RebuildScope();
    Reset();
}

namespace
{
constexpr const char* kTutorialCallsign = "NRV101";
constexpr float kTutorialSlowKt = 180.f;
}  // namespace

void RadarControl::StartTutorial()
{
    mTutorial = true;
    mSim.SetAutoSpawn(false);
    mSim.SetMode(GameMode::Endless);
    mSim.Reset();
    AddTutorialAircraft();
    if (mGameOverlay->IsHelpVisible()) mGameOverlay->ToggleHelp();
}

void RadarControl::AddTutorialAircraft()
{
    // East of the airport, below the glideslope and inside the approach cone, flying
    // the runway's way: an ILS clearance joins at once
    Aircraft ac;
    ac.SetType(AircraftType::A320);
    ac.SetCallsign(kTutorialCallsign);
    ac.SetPosition(13.f, 2.5f);
    ac.SetHeading(270.f);
    ac.SetTargetHeading(270.f);
    ac.SetSpeed(220.f);
    ac.SetTargetSpeed(220.f);
    ac.SetFlightLevel(30U);
    ac.SetTargetFlightLevel(30U);
    FlightPlan plan;
    plan.kind = FlightPlan::Kind::Arrival;
    ac.SetFlightPlan(plan);
    const SquawkCode squawk("0101");
    ac.SetSquawkCode(squawk.GetString());
    mSim.AddAircraft(squawk, ac);
}

int RadarControl::TutorialStep() const
{
    if (mSim.GetSession().stats.landed > 0) return 4;
    const auto& traffic = mSim.GetAircraft();
    const auto it = traffic.find(SquawkCode("0101"));
    if (it == traffic.end()) return 0;
    if (it->second.IsOnILS()) return 3;
    if (!(mSelected == it->first)) return 0;
    return it->second.GetTargetSpeed() > kTutorialSlowKt + 5.f ? 1 : 2;
}

void RadarControl::DrawTutorial(float dt)
{
    // It got away (a go-around keeps it): start it again
    if (!mSim.GetAircraft().count(SquawkCode("0101")) && mSim.GetSession().stats.landed == 0)
    {
        AddTutorialAircraft();
        mCommandInput->Post("NRV101 left the sector: here it is again",
                            CommandInput::Tone::Warning);
    }
    static const char* const kPrompts[] = {
        "1/4  This is NRV101, an arrival (ARR). Click it on the scope\n"
        "     to select it. The game waits for you.",
        "2/4  Its clearances are in the sidebar. Slow it to 180 kt:\n"
        "     press - next to SPD until it shows 180, then SEND.",
        "3/4  Clear it to land: click 27 next to ILS, then SEND.\n"
        "     Arrivals join the localiser and fly the glideslope down.",
        "4/4  The game runs again. Watch NRV101 turn onto the runway's\n"
        "     centreline and land.",
        "Landed, +3. That's the job: land the arrivals, send departures and\n"
        "overflights out over their gate at their level, and keep everyone\n"
        "3 NM or 1000 ft apart. MENU, then LEAVE GAME, when you're ready."};
    const int step = TutorialStep();
    mPromptText->setString(kPrompts[step]);
    mPromptText->setCharacterSize(theme::TextPx(13));
    mPromptText->setFillColor(step == 4 ? theme::kGood : theme::kText);
    const sf::FloatRect tb = mPromptText->getLocalBounds();
    const sf::Vector2f pad{theme::Px(14.f), theme::Px(10.f)};
    const sf::Vector2f size = tb.size + pad * 2.f + tb.position;
    const sf::Vector2f at{mScope.position.x + (mScope.size.x - size.x) / 2.f, theme::Px(44.f)};
    mPromptBg->setPosition(at);
    mPromptBg->setSize(size);
    mPromptBg->setFillColor(theme::Alpha(theme::kPanel, 235));
    mPromptBg->setOutlineColor(theme::kSelected);
    mPromptBg->setOutlineThickness(1.f);
    mPromptText->setPosition(at + pad);
    mRenderEngine->AddDrawables(mPromptBg);
    mRenderEngine->AddDrawables(mPromptText);

    // A pulsing box round what to use next
    mTutorialClock += dt;
    std::vector<sf::FloatRect> targets;
    const auto aircraft = mShapes.find(SquawkCode("0101"));
    if ((step == 0 || step == 3) && aircraft != mShapes.end())
    {
        const sf::Vector2f c =
            mTransform.ToScreen(mSim.GetAircraft().at(SquawkCode("0101")).GetPosition());
        const float r = theme::Px(16.f);
        targets.emplace_back(c - sf::Vector2f{r, r}, sf::Vector2f{2.f * r, 2.f * r});
    }
    const auto add = [&](std::optional<sf::FloatRect> r)
    {
        if (r) targets.push_back(*r);
    };
    if (step == 1) add(mPanel->RowBounds(ClearancePanel::Field::Speed));
    if (step == 2) add(mPanel->ButtonBounds("ILS 27"));
    if ((step == 1 || step == 2) && mPanel->HasPending()) add(mPanel->ButtonBounds("SEND"));
    const auto alpha = static_cast<std::uint8_t>(140.f + 110.f * std::sin(mTutorialClock * 6.f));
    mHighlights.clear();
    for (const sf::FloatRect& r : targets)
    {
        // Grown a little, but kept inside the sidebar for its controls
        sf::Vector2f size = r.size + sf::Vector2f{6.f, 6.f};
        const sf::Vector2f pos = r.position - sf::Vector2f{3.f, 3.f};
        if (pos.x < mScope.position.x) size.x = std::min(size.x, mScope.position.x - 2.f - pos.x);
        auto box = std::make_shared<sf::RectangleShape>(size);
        box->setPosition(pos);
        box->setFillColor(sf::Color::Transparent);
        box->setOutlineColor(theme::Alpha(theme::kWarning, alpha));
        box->setOutlineThickness(2.f);
        mRenderEngine->AddDrawables(box);
        mHighlights.push_back(std::move(box));
    }
}

void RadarControl::ShowError(const std::string& message)
{
    static constexpr float kShowSec = 12.f;
    mCommandInput->Post(message, CommandInput::Tone::Error, kShowSec);
}

void RadarControl::LayOutHud()
{
    // The sidebar on the left, the scope in the rest of the window
    mSidebar->Layout(mWindowSize);
    const float sidebar = GameSidebar::WidthFor(mWindowSize);
    mScope = {{sidebar, 0.f}, {mWindowSize.x - sidebar, mWindowSize.y}};
    const float barTop = mWindowSize.y - theme::Px(theme::kCommandBarPx + theme::kBarMarginPx);
    mCommandInput->Initialize({0.f, barTop}, sidebar - 1.f);
    mGameOverlay->Initialize(mScope);
    mDragLabel->setCharacterSize(theme::TextPx(13));
    mDragLabel->setOutlineThickness(theme::Px(2.f));
    // Data credit: bottom right of the scope
    mAttributionText->setCharacterSize(theme::TextPx(10));
    const float creditWidth = mAttributionText->getLocalBounds().size.x;
    mAttributionText->setPosition(
        {mWindowSize.x - creditWidth - theme::Px(8.f), mWindowSize.y - theme::Px(18.f)});
}

void RadarControl::Resize(sf::Vector2u windowSize)
{
    const sf::FloatRect oldScope = mScope;
    mWindowSize = {static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)};
    LayOutHud();
    mTransform.Resize(oldScope, mScope);
    RebuildScope();
}

void RadarControl::RebuildScope()
{
    mRadarBackground->Build(mWindowSize, mTransform, mSim.GetSector(), mRings);
    mAirspaceShape->Build(mTransform, mSim.GetAirspace());

    // The wind: an arrow blowing the way it goes, its direction and speed under it
    const Wind& wind = mSim.GetWind();
    const float len = theme::Px(14.f);
    const sf::Vector2f centre{mScope.position.x + theme::Px(30.f), theme::Px(28.f)};
    const auto dir = [](float deg)
    {
        const Vec2 v = HeadingVector(deg);
        return sf::Vector2f{v.x, -v.y};  // screen y is down
    };
    const sf::Vector2f to = dir(wind.fromDeg + 180.f);
    const sf::Vector2f tip = centre + to * len;
    const sf::Color col = theme::Alpha(theme::kText, 200);
    mWindArrow->clear();
    for (const sf::Vector2f& p :
         {centre - to * len, tip, tip, tip + dir(wind.fromDeg + 30.f) * len * 0.5f, tip,
          tip + dir(wind.fromDeg - 30.f) * len * 0.5f})
        mWindArrow->append({p, col});
    char text[24];
    std::snprintf(text, sizeof text, "%03d/%d", static_cast<int>(std::lround(wind.fromDeg)) % 360,
                  static_cast<int>(std::lround(wind.kt)));
    mWindText->setString(text);
    mWindText->setCharacterSize(theme::TextPx(11));
    mWindText->setFillColor(col);
    const float textW = mWindText->getLocalBounds().size.x;
    mWindText->setPosition({centre.x - textW / 2.f, centre.y + len + theme::Px(4.f)});
}

Aircraft* RadarControl::Selected()
{
    return mSelected ? mSim.Find(*mSelected) : nullptr;
}

void RadarControl::Select(const SquawkCode& squawk)
{
    mSelected = squawk;
    if (const Aircraft* ac = mSim.Find(squawk))
        mCommandInput->SetTarget(Simulation::DisplayName(squawk, *ac));
}

void RadarControl::CycleSelection(int step)
{
    const auto& aircraft = mSim.GetAircraft();
    if (aircraft.empty()) return;
    auto it = mSelected ? aircraft.find(*mSelected) : aircraft.end();
    if (step > 0)
        it = (it == aircraft.end() || std::next(it) == aircraft.end()) ? aircraft.begin()
                                                                       : std::next(it);
    else
        it = (it == aircraft.end() || it == aircraft.begin()) ? std::prev(aircraft.end())
                                                              : std::prev(it);
    Select(it->first);
}

std::pair<std::vector<std::string>, std::vector<std::string>> RadarControl::Names() const
{
    const Airspace& airspace = mSim.GetAirspace();
    std::vector<std::string> fixes;
    std::vector<std::string> runways;
    for (const auto* list : {&airspace.fixes, &airspace.points})
        for (const auto& fix : *list) fixes.push_back(fix.name);
    for (const auto& rwy : airspace.runways)
        if (rwy.active) runways.push_back(rwy.id);
    return {fixes, runways};
}

void RadarControl::Complete()
{
    const auto [fixes, runways] = Names();
    const auto completion = CompleteCommand(mCommandInput->Text(), fixes, runways);
    mCommandInput->SetText(completion.line);
    if (!completion.options.empty())
    {
        std::string list;
        for (const auto& option : completion.options) list += (list.empty() ? "" : "  ") + option;
        mCommandInput->Post(list);
    }
}

void RadarControl::Deselect()
{
    mSelected.reset();
    mDragging = false;
    mCommandInput->SetTarget("");
}

void RadarControl::UpdateSeed(float dt)
{
    bool restarted = false;
    const auto reports = mSeed->Poll(dt, restarted);
    if (restarted) mSeedTraffic->Clear();  // a recording looped: the same flights return
    for (const auto& report : reports) mSeedTraffic->Ingest(report);
    mSeedTraffic->Prune(mSeed->Clock());

    std::map<std::string, Vec2> realPos;
    for (const auto& track : mSeedTraffic->Snapshot(mSeed->Clock()))
    {
        realPos[track.last.icao24] = track.position;
        if (IsGameOver() || mSeeded.count(track.last.icao24)) continue;
        const auto ac = AircraftFromTraffic(track, mSim.GetAirspace(), mSim.GetSector());
        if (!ac) continue;
        if (const auto squawk = mSim.AddSeeded(*ac))
        {
            mSeeded.insert(track.last.icao24);
            mGhostOf[*squawk] = track.last.icao24;
            mCommandInput->Post(Simulation::DisplayName(*squawk, *ac) + " joined (" +
                                (ac->GetFlightPlan().IsArrival() ? "ARR" : "overflight") + ")");
        }
    }

    // Ghosts: a small hollow square where each game aircraft's real counterpart is, joined
    // to the game aircraft when selected
    static constexpr float kGhostHalfPx = 3.f;
    static const sf::Color kGhostColor = theme::Alpha(theme::kGhost, 110);
    mGhosts->clear();
    for (auto it = mGhostOf.begin(); it != mGhostOf.end();)
    {
        const Aircraft* ac = mSim.Find(it->first);
        if (!ac)
        {
            it = mGhostOf.erase(it);
            continue;
        }
        if (const auto real = realPos.find(it->second); real != realPos.end())
        {
            const sf::Vector2f p = mTransform.ToScreen(real->second);
            const float h = theme::Px(kGhostHalfPx);
            const sf::Vector2f c[] = {{p.x - h, p.y - h}, {p.x + h, p.y - h}, {p.x + h, p.y + h},
                                      {p.x - h, p.y + h}};
            for (int i = 0; i < 4; ++i)
            {
                mGhosts->append({c[i], kGhostColor});
                mGhosts->append({c[(i + 1) % 4], kGhostColor});
            }
            if (mSelected == it->first)
            {
                mGhosts->append({p, kGhostColor});
                mGhosts->append({mTransform.ToScreen(ac->GetPosition()), kGhostColor});
            }
        }
        ++it;
    }
}

void RadarControl::Update(float dt)
{
    // Paused, or reading the help: everything stands still, but commands still work, so
    // the next moves can be planned
    const bool paused = IsPaused();
    if (!paused)
    {
        mSim.Update(dt);
        if (mSeed) UpdateSeed(dt);
    }
    if (mSelected && !Selected()) Deselect();  // landed, exited or handed off

    // The conflict warble: at once, then every couple of seconds while it lasts
    static constexpr float kConflictCueEverySec = 2.f;
    mSinceConflictCue += dt;
    if (!mSim.HasConflict() || paused)
        mSinceConflictCue = kConflictCueEverySec;
    else if (mSinceConflictCue >= kConflictCueEverySec)
    {
        mSound.Play(SoundCues::Cue::Conflict);
        mSinceConflictCue = 0.f;
    }

    static constexpr float kSaveEverySec = 60.f;
    mSinceSave += dt;
    if (mSinceSave >= kSaveEverySec || (IsGameOver() && !mScoreRecorded)) Save();

    mCommandInput->Update(dt);
    mPanel->Update(dt);
    for (const auto& event : mSim.ConsumeEvents())
    {
        ATCOS_INFO("{}", event.text);
        if (event.kind == GameEvent::Kind::WindWarning || event.kind == GameEvent::Kind::WindChange)
        {
            // Long enough to read; a new runway redraws its approach and the help
            static constexpr float kWindMessageSec = 20.f;
            mCommandInput->Post(event.text, CommandInput::Tone::Warning, kWindMessageSec);
            if (event.kind == GameEvent::Kind::WindWarning) mSound.Play(SoundCues::Cue::Warning);
            if (event.kind == GameEvent::Kind::WindChange)
            {
                RebuildScope();
                mGameOverlay->SetHelp(mSim.GetAirspace());
            }
            continue;
        }
        mEventCues->Add(event, mSim.GetSession());
        if (event.IsStrike())
            mSound.Play(SoundCues::Cue::Incident);
        else if (event.kind == GameEvent::Kind::GoAround ||
                 event.kind == GameEvent::Kind::SafetyWarning)
            mSound.Play(SoundCues::Cue::Warning);
        else if (event.points > 0)
            mSound.Play(SoundCues::Cue::Score);
        mCommandInput->Post(event.text, event.IsStrike() ? CommandInput::Tone::Error
                                        : event.kind == GameEvent::Kind::SafetyWarning
                                            ? CommandInput::Tone::Warning
                                            : CommandInput::Tone::Info);
    }
    if (auto cmd = mCommandInput->ConsumePendingCommand())
    {
        const auto result = mSim.Execute(*cmd);
        mCommandInput->Post(result.text,
                            result.ok ? CommandInput::Tone::Ok : CommandInput::Tone::Error);
    }

    // Rebuild the drawable list each frame, back to front
    SyncShapes(dt);
    mRenderEngine->ClearDrawables();
    mRenderEngine->AddDrawables(mRadarBackground);
    mRenderEngine->AddDrawables(mAirspaceShape);
    mRenderEngine->AddDrawables(mWindArrow);
    mRenderEngine->AddDrawables(mWindText);
    if (mSeed) mRenderEngine->AddDrawables(mGhosts);
    DrawHolds();
    for (const auto& [squawk, shape] : mShapes) mRenderEngine->AddDrawables(shape);
    mEventCues->Update(dt, mTransform, mScope);
    mRenderEngine->AddDrawables(mEventCues);
    mAlertList->Sync(
        mSim.Alerts(),
        [this](const SquawkCode& sq)
        {
            const auto it = mSim.GetAircraft().find(sq);
            return it == mSim.GetAircraft().end() ? sq.GetString()
                                                  : Simulation::DisplayName(sq, it->second);
        },
        mScope);
    mRenderEngine->AddDrawables(mAlertList);
    const auto [fixes, runways] = Names();
    mCommandInput->SetHint(CommandHint(mCommandInput->Text(), fixes, runways));
    if (const Aircraft* selected = Selected())
    {
        // Where it will go with what is set up in the panel
        Aircraft preview = *selected;
        mPanel->Preview(preview, mSim.GetAirspace());
        DrawRoute(*selected);
        DrawPredictivePath(preview);
        if (mDragging)
        {
            // To the fix it snaps to, or the cursor; what it will be cleared for by it
            const auto pointing = PointingAt(*selected, mDragScreenPos);
            const sf::Vector2f end = pointing ? pointing->at : mDragScreenPos;
            (*mHeadingDragLine)[0] = {mTransform.ToScreen(selected->GetPosition()),
                                      theme::kSelected};
            (*mHeadingDragLine)[1] = {
                end, theme::Alpha(theme::kSelected, pointing && pointing->fix ? 200 : 80)};
            mRenderEngine->AddDrawables(mHeadingDragLine);
            if (pointing)
            {
                char text[8];
                std::snprintf(text, sizeof text, "%03d",
                              pointing->heading == 0 ? 360 : pointing->heading);
                mDragLabel->setString(pointing->fix ? "DCT " + *pointing->fix
                                                    : std::string("HDG ") + text);
                mDragLabel->setPosition(end + sf::Vector2f{theme::Px(12.f), -theme::Px(18.f)});
                mRenderEngine->AddDrawables(mDragLabel);
            }
        }
    }
    DrawRangeLines();
    if (mSeed) mRenderEngine->AddDrawables(mAttributionText);

    // The sidebar: status, then the selected aircraft (or how to pick one), then the log
    const auto& aircraft = mSim.GetAircraft();
    mSidebar->Update(
        {mSim.GetAirspace().name, &mSim.GetSession(), mSim.GetTimeScale(),
         mSeed && mSeed->Duration() <= 0.0, static_cast<int>(aircraft.size()),
         static_cast<int>(std::count_if(aircraft.begin(), aircraft.end(), [](const auto& e)
                                        { return e.second.GetFlightPlan().IsArrival(); })),
         mPaused, mSettingsOpen, mSim.GetWind(), mSim.GetAirspace().ActiveRunways()});
    mRenderEngine->AddDrawables(mSidebar);
    const sf::Vector2f panelAt{0.f, mSidebar->ContentTop()};
    const float panelWidth = mSidebar->Bounds().size.x - 1.f;
    if (mSettingsOpen && mOptions)
    {
        const bool fixed = mSeed && mSeed->Duration() <= 0.0;
        std::ostringstream speed;
        speed << 'x' << mSim.GetTimeScale();
        const bool endless = mSim.GetSession().mode == GameMode::Endless;
        mSettings->Sync(*mOptions, {fixed ? "" : speed.str(), endless ? "Endless" : "Challenge"},
                        panelAt, panelWidth);
        mRenderEngine->AddDrawables(mSettings);
        mCommandInput->SetLogTop(mSettings->Bottom() + theme::Px(12.f));
    }
    else if (const Aircraft* ac = Selected(); ac && !IsGameOver())
        mPanel->Sync(Simulation::DisplayName(*mSelected, *ac), *ac, mSim.GetAirspace(), panelAt,
                     panelWidth);
    else
        mPanel->SyncEmpty(panelAt, panelWidth, mSim.GetAircraft(), mFlags);
    if (!mSettingsOpen || !mOptions)
    {
        mRenderEngine->AddDrawables(mPanel);
        mCommandInput->SetLogTop(mPanel->Bottom() + theme::Px(8.f));
    }
    mRenderEngine->AddDrawables(mCommandInput);
    mRenderEngine->AddDrawables(mGameOverlay);
    if (mTutorial) DrawTutorial(dt);

    if (IsGameOver() && !mScoreRecorded) RecordScore();
    mGameOverlay->SetPaused(mPaused && !mGameOverlay->IsHelpVisible());
    mGameOverlay->Update(mSim.GetSession(), mSim.HasConflict() && !paused, dt);
}

void RadarControl::SyncShapes(float dt)
{
    const auto& aircraft = mSim.GetAircraft();

    // Drop shapes whose aircraft left; create shapes for new arrivals
    for (auto it = mShapes.begin(); it != mShapes.end();)
        it = aircraft.count(it->first) ? std::next(it) : mShapes.erase(it);

    std::vector<AircraftShape*> shapes;
    mFlags.clear();
    for (const auto& [squawk, ac] : aircraft)
    {
        auto& shape = mShapes[squawk];
        if (!shape) shape = std::make_shared<AircraftShape>();
        shape->SetStyle(mTrailDots, mLabelPx, mVectorSecs);
        // The block under the mouse shows the full block, like the selected one
        const bool hovered = shape->ContainsPoint(mMouse) || shape->BlockContains(mMouse);
        const auto control = ac.GetFlightPlan().control;
        // Safety nets: a tag over the block, the worst first
        const auto wake = mSim.WakeInfringement(squawk);
        std::string alert = mSim.IsInConflict(squawk) ? "CNF" : mSim.IsStca(squawk) ? "STCA" : "";
        if (alert.empty() && wake)
        {
            char text[24];
            std::snprintf(text, sizeof text, "WAKE %.1f/%.0f", wake->nm, wake->neededNM);
            alert = text;
        }
        // Then a hand-off that is due, so it isn't missed (-1)
        if (const auto due = mSim.TransferDue(squawk); alert.empty() && due)
            alert = *due == "TWR" ? "TO TOWER" : "HAND OFF";
        if (!alert.empty()) mFlags[squawk] = alert.rfind("WAKE", 0) == 0 ? "WAKE" : alert;
        shape->Sync(ac,
                    {mSelected == squawk, mSim.IsInConflict(squawk),
                     mSim.IsInProximity(squawk) || mSim.IsStca(squawk) || wake.has_value(), hovered,
                     control == FlightPlan::Control::Pending,
                     control == FlightPlan::Control::Transferred, alert},
                    mTransform, &mSim.GetAirspace());
        shapes.push_back(shape.get());
    }
    // Data blocks stay on the scope
    AircraftShape::Declutter(shapes, mScope, dt, mAirspaceShape->LabelBounds());
}

RadarControl::RangeEnd RadarControl::RangeEndAt(sf::Vector2f screen) const
{
    for (const auto& [squawk, shape] : mShapes)
        if (shape->ContainsPoint(screen))
            if (const auto it = mSim.GetAircraft().find(squawk); it != mSim.GetAircraft().end())
                return {squawk, it->second.GetPosition()};
    return {std::nullopt, mTransform.ToWorld(screen)};
}

void RadarControl::DrawRangeLines()
{
    // Bearing and distance halfway along each line, the line from end to end
    mRangeVerts->clear();
    mRangeLabels.clear();
    const auto follow = [&](RangeEnd& end)
    {
        if (!end.aircraft) return;
        if (const auto it = mSim.GetAircraft().find(*end.aircraft); it != mSim.GetAircraft().end())
            end.point = it->second.GetPosition();
    };
    const sf::Color col = theme::Alpha(theme::kWarning, 200);
    const auto draw = [&](RangeLine& line)
    {
        follow(line.from);
        follow(line.to);
        const sf::Vector2f a = mTransform.ToScreen(line.from.point);
        const sf::Vector2f b = mTransform.ToScreen(line.to.point);
        mRangeVerts->append({a, col});
        mRangeVerts->append({b, col});
        char text[32];
        std::snprintf(
            text, sizeof text, "%03d %.1fNM",
            static_cast<int>(std::lround(BearingDeg(line.from.point, line.to.point))) % 360,
            Distance(line.from.point, line.to.point));
        auto label = std::make_shared<sf::Text>(UiFont(), text, theme::TextPx(11));
        label->setFillColor(col);
        label->setOutlineColor(theme::kBackground);
        label->setOutlineThickness(theme::Px(2.f));
        label->setPosition((a + b) / 2.f + sf::Vector2f{theme::Px(6.f), -theme::Px(14.f)});
        mRangeLabels.push_back(std::move(label));
    };
    for (RangeLine& line : mRangeLines) draw(line);
    if (mRangeDraft) draw(*mRangeDraft);
    mRenderEngine->AddDrawables(mRangeVerts);
    for (const auto& label : mRangeLabels) mRenderEngine->AddDrawables(label);
}

void RadarControl::DrawHolds()
{
    // The racetrack each holding aircraft flies: inbound to the fix, a rate-one turn to
    // the holding side, the outbound leg, and the turn back
    static constexpr int kArcSteps = 12;
    static constexpr float kPi = 3.14159265f;
    mHoldVerts->clear();
    mStackLabels.clear();
    std::map<std::string, std::pair<Vec2, std::vector<std::pair<float, std::string>>>> stacks;
    for (const auto& [squawk, ac] : mSim.GetAircraft())
    {
        if (!ac.IsHolding()) continue;
        const Hold& h = *ac.GetHold();
        auto& stack = stacks[h.fix];
        stack.first = h.pos;
        stack.second.emplace_back(ac.GetFlightLevel(), Simulation::DisplayName(squawk, ac));
        const sf::Color col = theme::Alpha(squawk == mSelected ? theme::kSelected : theme::kText,
                                           squawk == mSelected ? 120 : 50);
        const float kt = TrueAirspeed(ac.GetSpeed(), static_cast<float>(ac.GetFlightLevel()));
        const float r = kt / (60.f * kPi);  // NM, at 3 deg/s
        const Vec2 u = HeadingVector(h.inboundDeg);
        const Vec2 n = Vec2{u.y, -u.x} * (h.rightTurns ? 1.f : -1.f);
        const Vec2 leg = u * DistanceFlown(kt, h.legSec);
        const Vec2 c1 = h.pos + n * r, c2 = c1 - leg;
        std::vector<Vec2> pts;
        for (int i = 0; i <= kArcSteps; ++i)
        {
            const float t = kPi * static_cast<float>(i) / kArcSteps;
            pts.push_back(c1 + (n * -std::cos(t) + u * std::sin(t)) * r);
        }
        for (int i = 0; i <= kArcSteps; ++i)
        {
            const float t = kPi * static_cast<float>(i) / kArcSteps;
            pts.push_back(c2 + (n * std::cos(t) - u * std::sin(t)) * r);
        }
        pts.push_back(h.pos);
        for (std::size_t i = 1; i < pts.size(); ++i)
        {
            mHoldVerts->append({mTransform.ToScreen(pts[i - 1]), col});
            mHoldVerts->append({mTransform.ToScreen(pts[i]), col});
        }
    }
    if (mHoldVerts->getVertexCount() > 0) mRenderEngine->AddDrawables(mHoldVerts);

    // The stack at each fix, highest first, beside the fix
    for (auto& [fix, stack] : stacks)
    {
        auto& [pos, levels] = stack;
        std::sort(levels.rbegin(), levels.rend());
        std::string text = "HOLD " + fix;
        for (const auto& [fl, name] : levels) text += "\n" + LevelName(fl) + " " + name;
        auto label = std::make_shared<sf::Text>(UiFont(), text, theme::TextPx(10));
        label->setFillColor(theme::Alpha(theme::kText, 170));
        label->setOutlineColor(theme::kBackground);
        label->setOutlineThickness(theme::Px(2.f));
        const sf::Vector2f p = mTransform.ToScreen(pos);
        label->setPosition(
            {p.x - label->getLocalBounds().size.x - theme::Px(10.f), p.y + theme::Px(6.f)});
        mStackLabels.push_back(label);
        mRenderEngine->AddDrawables(label);
    }
}

void RadarControl::DrawRoute(const Aircraft& aircraft)
{
    // From the aircraft through the fixes still ahead: bright while it flies them on its
    // own, faint while it is being vectored. Each fix says what to be at by then.
    mRouteVerts->clear();
    mRouteLabels.clear();
    const auto route = aircraft.RemainingRoute();
    if (route.empty()) return;
    const sf::Color col = theme::Alpha(theme::kSelected, aircraft.IsOwnNav() ? 110 : 45);
    mRouteVerts->append({mTransform.ToScreen(aircraft.GetPosition()), col});
    for (const RouteLeg& leg : route)
    {
        const sf::Vector2f p = mTransform.ToScreen(leg.pos);
        mRouteVerts->append({p, col});
        std::string limits;
        if (leg.maxFL > 0.f) limits += "\u2264" + LevelName(leg.maxFL);
        if (leg.maxSpeedKt > 0.f)
            limits += (limits.empty() ? "" : " ") +
                      std::to_string(static_cast<int>(leg.maxSpeedKt)) + "kt";
        if (limits.empty()) continue;
        auto label = std::make_shared<sf::Text>(
            UiFont(), sf::String::fromUtf8(limits.begin(), limits.end()), theme::TextPx(10));
        label->setFillColor(theme::Alpha(theme::kSelected, 170));
        label->setOutlineColor(theme::kBackground);
        label->setOutlineThickness(theme::Px(2.f));
        label->setPosition(p + sf::Vector2f{theme::Px(8.f), theme::Px(5.f)});
        mRouteLabels.push_back(std::move(label));
    }
    mRenderEngine->AddDrawables(mRouteVerts);
    for (const auto& label : mRouteLabels) mRenderEngine->AddDrawables(label);
}

void RadarControl::DrawPredictivePath(const Aircraft& aircraft)
{
    // Fly a copy of the aircraft 20 simulated minutes ahead, as the game will (flight
    // model, autopilot, wind for its level), drawn in 15 s pieces. Ticks mark each minute,
    // long ticks every five.
    static constexpr float kStepSec = 15.f;
    static constexpr int kSteps = 80;
    static constexpr int kStepsPerMinute = 4;

    mPredictivePath->clear();
    Aircraft ghost = aircraft;
    sf::Vector2f prev = mTransform.ToScreen(ghost.GetPosition());

    for (int i = 1; i <= kSteps; ++i)
    {
        mSim.FlyAhead(ghost, kStepSec);
        const sf::Vector2f p = mTransform.ToScreen(ghost.GetPosition());
        const float t = static_cast<float>(i) / kSteps;
        const auto alpha = static_cast<uint8_t>(130.f * (1.f - t));

        if (i % kStepsPerMinute == 0)
        {
            const bool major = i % (5 * kStepsPerMinute) == 0;
            const float tickLen = theme::Px(major ? 6.f : 3.f);
            const sf::Color tickCol =
                theme::Alpha(theme::kSelected, major ? alpha : static_cast<uint8_t>(alpha * 2 / 3));
            // Perpendicular to the track, in screen space (y down)
            const Vec2 dir = HeadingVector(ghost.GetTrack() + 90.f);
            const sf::Vector2f perp{dir.x * tickLen, -dir.y * tickLen};
            mPredictivePath->append({p + perp, tickCol});
            mPredictivePath->append({p - perp, tickCol});
        }
        // Visible against the scope (it was all but hidden), fading out with time
        const sf::Color dashCol =
            theme::Alpha(theme::kSelected, static_cast<uint8_t>(40.f + alpha * 0.6f));
        mPredictivePath->append({prev, dashCol});
        mPredictivePath->append({p, dashCol});
        prev = p;
    }

    mRenderEngine->AddDrawables(mPredictivePath);
}

void RadarControl::HandleInputs(const std::optional<sf::Event>& event,
                                const sf::RenderWindow& window)
{
    if (!event) return;

    // The key press that restarts the game is followed by a TextEntered('r'); drop it so it
    // doesn't land in the fresh command line.
    const bool swallowRestartChar = std::exchange(mSwallowRestartChar, false);
    if (const auto* te = event->getIf<sf::Event::TextEntered>())
    {
        if (swallowRestartChar && (te->unicode == 'r' || te->unicode == 'R')) return;
    }

    // The settings page, while open, in place of the clearance panel
    if (mSettingsOpen && mOptions)
    {
        bool consumed = false;
        if (const auto action = mSettings->HandleEvent(*event, *mOptions, consumed))
            HandleSettings(*action);
        if (consumed) return;
    }
    // The clearance panel first: clicks and the wheel over it, keys while typing a value
    else if (!IsGameOver())
    {
        bool consumed = false;
        if (const auto command = mPanel->HandleEvent(*event, consumed))
        {
            static constexpr std::string_view kSelect = "SELECT ";
            if (command->rfind(kSelect, 0) == 0)
                Select(SquawkCode(command->substr(kSelect.size())));
            else
                Issue(*command);
        }
        if (consumed) return;
    }

    // The sidebar's buttons; nothing on the sidebar reaches the scope
    {
        bool consumed = false;
        if (const auto action = mSidebar->HandleEvent(*event, consumed))
        {
            switch (*action)
            {
                case GameSidebar::Action::Pause:
                    if (!IsGameOver()) mPaused = !mPaused;
                    break;
                case GameSidebar::Action::Help:
                    mGameOverlay->ToggleHelp();
                    break;
                case GameSidebar::Action::Menu:  // the settings page; leaving is on it
                    if (mOptions)
                        mSettingsOpen = !mSettingsOpen;
                    else
                        mWantsMenu = true;
                    break;
                case GameSidebar::Action::Slower:
                case GameSidebar::Action::Faster:
                    StepSpeed(*action == GameSidebar::Action::Faster ? 1 : -1);
                    break;
            }
        }
        if (consumed) return;
    }

    if (const auto* kp = event->getIf<sf::Event::KeyPressed>())
    {
        if (kp->code == sf::Keyboard::Key::F1)
        {
            mGameOverlay->ToggleHelp();
            return;
        }
        // F2 (or Pause): letters and Space belong to the command line
        if (kp->code == sf::Keyboard::Key::F2 || kp->code == sf::Keyboard::Key::Pause)
        {
            mPaused = !mPaused;
            return;
        }
        if (kp->code == sf::Keyboard::Key::PageUp || kp->code == sf::Keyboard::Key::PageDown)
        {
            StepSpeed(kp->code == sf::Keyboard::Key::PageUp ? 1 : -1);
            return;
        }
        // R restarts only on the game-over screen; during play it is ordinary text
        if (kp->code == sf::Keyboard::Key::R && IsGameOver())
        {
            Reset();
            mSwallowRestartChar = true;
            return;
        }
        // Escape closes help or the settings, then (below) drops what is typed or set up,
        // else pauses and resumes. Leaving the game is MENU, LEAVE GAME (or Escape once it
        // is over).
        if (kp->code == sf::Keyboard::Key::Escape)
        {
            if (mGameOverlay->IsHelpVisible())
            {
                mGameOverlay->ToggleHelp();
                return;
            }
            if (mSettingsOpen)
            {
                mSettingsOpen = false;
                return;
            }
            if (IsGameOver())
            {
                mWantsMenu = true;
                return;
            }
            if (mPaused)
            {
                mPaused = false;
                return;
            }
        }
    }

    // Block all game-play input during game over (R and F1 handled above)
    if (IsGameOver()) return;

    // Tab / Shift+Tab with nothing typed: select the next / previous aircraft; while
    // typing, complete the word
    if (const auto* kp = event->getIf<sf::Event::KeyPressed>();
        kp && kp->code == sf::Keyboard::Key::Tab)
    {
        if (mCommandInput->HasText())
            Complete();
        else
            CycleSelection(kp->shift ? -1 : 1);
        return;
    }

    // Escape with nothing typed drops the pending clearance, else pauses (with text, the
    // command line clears it). Clicking empty space deselects.
    if (const auto* kp = event->getIf<sf::Event::KeyPressed>();
        kp && kp->code == sf::Keyboard::Key::Escape && !mCommandInput->HasText())
    {
        if (mPanel->HasPending())
            mPanel->ClearPending();
        else
            mPaused = true;
        return;
    }

    // Enter with nothing typed sends what the panel has set up
    if (const auto* kp = event->getIf<sf::Event::KeyPressed>();
        kp && kp->code == sf::Keyboard::Key::Enter && !mCommandInput->HasText() &&
        mPanel->HasPending())
    {
        if (const auto command = mPanel->TakePending()) Issue(*command);
        return;
    }

    // Arrows with nothing typed set up a clearance for the selected aircraft: Left/Right
    // heading, Up/Down speed, Shift+Up/Down level (held: the key repeats). With Ctrl they
    // move its data block: Left/Right turn the leader line, Up/Down lengthen or shorten it.
    if (const auto* kp = event->getIf<sf::Event::KeyPressed>();
        kp && !mCommandInput->HasText() && Selected())
    {
        using Key = sf::Keyboard::Key;
        using Field = ClearancePanel::Field;
        const auto shape = mShapes.find(*mSelected);
        if (kp->control && shape != mShapes.end()) switch (kp->code)
            {
                case Key::Left:
                case Key::Right:
                    shape->second->TurnLeader(kp->code == Key::Right ? 1 : -1);
                    return;
                case Key::Up:
                case Key::Down:
                    shape->second->SetLeaderLong(kp->code == Key::Up);
                    return;
                default:
                    break;
            }
        switch (kp->code)
        {
            case Key::Left:
            case Key::Right:
                mPanel->Step(Field::Heading, kp->code == Key::Right ? 1 : -1);
                return;
            case Key::Up:
            case Key::Down:
                mPanel->Step(kp->shift ? Field::Level : Field::Speed, kp->code == Key::Up ? 1 : -1);
                return;
            default:
                break;
        }
    }

    // Arrow keys edit the command line while it has text (or nothing is selected)
    mCommandInput->HandleEvent(event, mCommandInput->HasText() || !Selected());

    // The wheel over a value in the selected aircraft's block steps it, as in the panel
    if (const auto* ws = event->getIf<sf::Event::MouseWheelScrolled>(); ws && mSelected)
        if (const auto shape = mShapes.find(*mSelected); shape != mShapes.end())
            if (const auto field = shape->second->FieldAt(window.mapPixelToCoords(ws->position)))
            {
                if (ws->delta != 0.f) mPanel->Step(PanelField(*field), ws->delta > 0.f ? 1 : -1);
                return;
            }

    // Zoom and pan; Home (with nothing typed) shows the whole sector again
    if (mNavigation.HandleEvent(*event, window, mTransform))
    {
        RebuildScope();
        return;
    }
    if (const auto* kp = event->getIf<sf::Event::KeyPressed>();
        kp && kp->code == sf::Keyboard::Key::Home && !mCommandInput->HasText())
    {
        // Shift+Home: the selected aircraft in the middle, at the zoom it is
        if (const Aircraft* ac = Selected(); ac && kp->shift)
        {
            mTransform.origin += mScope.getCenter() - mTransform.ToScreen(ac->GetPosition());
            RebuildScope();
            return;
        }
        mTransform.Fit(mSim.GetSector(), mScope);
        RebuildScope();
        return;
    }

    if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f clickPos = window.mapPixelToCoords(mb->position);

        const bool ctrl = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
                          sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl);
        if (mb->button == sf::Mouse::Button::Left && ctrl)
        {
            // Ctrl+drag: a range/bearing line
            const RangeEnd start = RangeEndAt(clickPos);
            mRangeDraft = RangeLine{start, start};
            return;
        }
        // A line of the alert list: select the aircraft it is about
        if (const auto alerted = mAlertList->At(clickPos);
            mb->button == sf::Mouse::Button::Left && alerted)
        {
            Select(*alerted);
            return;
        }
        if (mb->button == sf::Mouse::Button::Left)
        {
            // Click an aircraft to select it and start a heading drag, or its data block
            // to just select it; empty space deselects
            const auto findHit = [&](auto contains)
            {
                return std::find_if(mShapes.begin(), mShapes.end(),
                                    [&](const auto& entry) { return contains(*entry.second); });
            };
            const auto blip =
                findHit([&](const AircraftShape& s) { return s.ContainsPoint(clickPos); });
            const auto block =
                findHit([&](const AircraftShape& s) { return s.BlockContains(clickPos); });
            if (blip != mShapes.end())
            {
                Select(blip->first);
                mDragging = true;
                mDragScreenPos = clickPos;
            }
            else if (block != mShapes.end())
            {
                // Selects it, and a drag moves the block
                Select(block->first);
                mBlockDrag = BlockDrag{block->first, clickPos - block->second->BlockTopLeft(),
                                       clickPos, false, block->second->FieldAt(clickPos)};
            }
            else
                Deselect();
        }

        // Right-click: what a drag to there would do, at once (a fix close by: direct to
        // it, else that heading); with none selected, clear the range/bearing lines
        if (mb->button == sf::Mouse::Button::Right)
        {
            if (const Aircraft* ac = Selected())
            {
                if (const auto pointing = PointingAt(*ac, clickPos)) PointTo(*pointing);
            }
            else
                mRangeLines.clear();
        }
    }

    if (const auto* mm = event->getIf<sf::Event::MouseMoved>())
    {
        mMouse = window.mapPixelToCoords(mm->position);
        if (mDragging) mDragScreenPos = mMouse;
        if (mRangeDraft) mRangeDraft->to = RangeEndAt(window.mapPixelToCoords(mm->position));
        if (mBlockDrag)
        {
            const sf::Vector2f p = window.mapPixelToCoords(mm->position);
            const float kMinMovePx = theme::Px(4.f);
            mBlockDrag->moved =
                mBlockDrag->moved ||
                std::hypot(p.x - mBlockDrag->from.x, p.y - mBlockDrag->from.y) > kMinMovePx;
            const auto shape = mShapes.find(mBlockDrag->aircraft);
            if (shape != mShapes.end() && mBlockDrag->moved)
                shape->second->PinBlock(p - mBlockDrag->grab);
        }
    }

    if (const auto* mr = event->getIf<sf::Event::MouseButtonReleased>())
    {
        if (mr->button == sf::Mouse::Button::Left && mBlockDrag)
        {
            // A value clicked (not dragged) in the block: type a new one in the panel
            if (!mBlockDrag->moved && mBlockDrag->field)
                mPanel->Edit(PanelField(*mBlockDrag->field));
            mBlockDrag.reset();
        }
        if (mr->button == sf::Mouse::Button::Left && mRangeDraft)
        {
            // Keep it unless it was only a click; the oldest goes past a handful
            static constexpr std::size_t kMaxRangeLines = 6;
            if (Distance(mRangeDraft->from.point, mRangeDraft->to.point) > 0.2f)
                mRangeLines.push_back(*mRangeDraft);
            if (mRangeLines.size() > kMaxRangeLines) mRangeLines.erase(mRangeLines.begin());
            mRangeDraft.reset();
        }
        if (mr->button == sf::Mouse::Button::Left && mDragging)
        {
            mDragging = false;
            if (const Aircraft* ac = Selected())
                if (const auto pointing = PointingAt(*ac, mDragScreenPos)) PointTo(*pointing);
        }
    }
}

std::optional<RadarControl::Pointing> RadarControl::PointingAt(const Aircraft& aircraft,
                                                               sf::Vector2f screen) const
{
    // Only far enough from the blip to be meant; a fix this close to the spot catches it
    const float kMinDragPx = theme::Px(15.f);
    const float kSnapPx = theme::Px(16.f);
    const sf::Vector2f from = mTransform.ToScreen(aircraft.GetPosition());
    if (std::hypot(screen.x - from.x, screen.y - from.y) <= kMinDragPx) return std::nullopt;

    Pointing pointing{std::nullopt, screen, 0};
    float nearest = kSnapPx;
    const Airspace& airspace = mSim.GetAirspace();
    for (const auto* list : {&airspace.fixes, &airspace.points})
        for (const Waypoint& wp : *list)
        {
            const sf::Vector2f p = mTransform.ToScreen({wp.x, wp.y});
            const float d = std::hypot(screen.x - p.x, screen.y - p.y);
            if (d >= nearest || std::hypot(p.x - from.x, p.y - from.y) <= kMinDragPx) continue;
            nearest = d;
            pointing.fix = wp.name;
            pointing.at = p;
        }
    const float bearing = BearingDeg(aircraft.GetPosition(), mTransform.ToWorld(pointing.at));
    pointing.heading = static_cast<int>(std::lround(bearing)) % 360;
    return pointing;
}

void RadarControl::PointTo(const Pointing& pointing)
{
    // Pointing is direct: it sends at once, with anything else set up
    if (pointing.fix)
        mPanel->SetDirect(*pointing.fix);
    else
        mPanel->SetHeading(static_cast<float>(pointing.heading));
    if (const auto command = mPanel->TakePending()) Issue(*command);
}

void RadarControl::RecordScore()
{
    // Best score per airport, next to the executable
    static constexpr const char* kScoresFile = "best-scores.txt";
    mScoreRecorded = true;
    std::ifstream in(kScoresFile);
    BestScores best = ReadBestScores(in);
    in.close();
    const std::string& airport = mSim.GetAirspace().name;
    const int score = mSim.GetSession().score;
    const int previous = best.count(airport) ? best[airport] : 0;
    const bool beaten = score > previous;
    mGameOverlay->SetBest(previous, beaten);
    if (!beaten) return;
    best[airport] = score;
    std::ofstream out(kScoresFile);
    WriteBestScores(out, best);
    if (!out) ATCOS_WARN("Cannot save the best score to {}", kScoresFile);
}

void RadarControl::Issue(const std::string& command)
{
    const Aircraft* ac = Selected();
    if (!ac) return;
    const auto result = mSim.Execute(Simulation::DisplayName(*mSelected, *ac) + " " + command);
    mCommandInput->Post(result.text,
                        result.ok ? CommandInput::Tone::Ok : CommandInput::Tone::Error);
}

void RadarControl::StepSpeed(int dir)
{
    // Live traffic runs in real time: its game speed is fixed
    if (mSeed && mSeed->Duration() <= 0.0) return;
    constexpr std::array kSpeeds{1.f, 2.f, 5.f, 10.f, 15.f, 20.f, 30.f};
    const float now = mSim.GetTimeScale();
    float next = now;
    if (dir > 0)
    {
        if (auto it = std::upper_bound(kSpeeds.begin(), kSpeeds.end(), now); it != kSpeeds.end())
            next = *it;
    }
    else if (auto it = std::lower_bound(kSpeeds.begin(), kSpeeds.end(), now); it != kSpeeds.begin())
    {
        next = *std::prev(it);
    }
    mSim.SetTimeScale(next);
    if (mSeed) mSeed->SetSpeed(next);  // a replay keeps the same clock as the game
    else if (mOptions)
        mOptions->TimeScale = next;  // the next game starts at it too
}

bool RadarControl::IsPaused() const
{
    // The tutorial waits while the player sets up the approach
    return mPaused || mSettingsOpen || mGameOverlay->IsHelpVisible() ||
           (mTutorial && TutorialStep() < 3);
}

bool RadarControl::IsGameOver() const
{
    return mSim.GetSession().state == GameState::GameOver;
}

void RadarControl::Reset()
{
    if (mOptions)
        mSim.SetMode(mOptions->Mode == "Challenge" ? GameMode::Challenge : GameMode::Endless);
    mSim.Reset();
    mShapes.clear();
    mSeeded.clear();  // real aircraft still in the sector join the new game
    mGhostOf.clear();
    mEventCues->Clear();
    mScoreRecorded = false;
    Deselect();
    mCommandInput->ClearBuffer();
    ATCOS_INFO("New game");
}
