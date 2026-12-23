#include "RadarControl.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "core/aircraft_type.hpp"
#include "core/command_parser.hpp"
#include "core/waypoint.hpp"
#include "log.hpp"

static constexpr float kPi = 3.14159265f;
static constexpr unsigned int kMaxAircraft = 8;
// HND is only accepted this close to the sector (window) edge
static constexpr float kHandoffZonePx = 60.f;

// Speed scale: internal px/s * kToKnots = displayed knots.
// At 15x time compression over a 40nm/600px display (15px/nm),
// 1 kt = 0.067 px/s → kToKnots = 15.
static constexpr float kToKnots = 15.f;
static constexpr float kFromKnots = 1.f / kToKnots;

// Available aircraft types with spawn weights (heavier types spawn less often)
static const AircraftType kSpawnTypes[] = {
    AircraftType::B737, AircraftType::B737,
    AircraftType::A320, AircraftType::A320,
    AircraftType::B777,
    AircraftType::ATR72,
    AircraftType::C172,
};
static constexpr int kSpawnTypeCount = static_cast<int>(sizeof(kSpawnTypes) / sizeof(kSpawnTypes[0]));

RadarControl::RadarControl()
    : mCommandInput(std::make_shared<CommandInput>()),
      mGameOverlay(std::make_shared<GameOverlay>()),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mAirspaceShape(std::make_shared<AirspaceShape>()),
      mHeadingDragLine(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines, 2)),
      mPredictivePath(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines))
{
    mSession.spawnTimer = GameSession::SpawnInterval;
    ATCOS_LIB_INFO("Radar Initialized!");
}

void RadarControl::AddRenderEngine(std::shared_ptr<RenderEngine> re)
{
    mRenderEngine = std::move(re);
}

void RadarControl::SetWindowSize(unsigned int width, unsigned int height)
{
    mWindowSize = {static_cast<float>(width), static_cast<float>(height)};
    mCommandInput->Initialize({0.f, mWindowSize.y - 28.f}, mWindowSize.x);
    mGameOverlay->Initialize(mWindowSize);
    mRadarBackground->Initialize(mWindowSize);
    mAirspaceShape->Initialize(mWindowSize);

    // Pre-populate with initial aircraft so the game isn't empty at start
    SpawnAircraft();
    SpawnAircraft();
    mSession.spawnTimer = 0.f;  // begin normal spawn interval from now
}

void RadarControl::Update(float dt)
{
    // 1. Autopilot: steer waypoint-tracked aircraft toward their assigned fix
    for (auto& [key, aircraft] : GetEntities())
    {
        auto shape = std::dynamic_pointer_cast<AircraftShape>(aircraft);
        if (shape && shape->HasWaypoint())
        {
            const auto& pos = shape->GetPosition();
            const sf::Vector2f wpt = shape->GetWaypoint();
            const float dx = wpt.x - pos.Lat;
            const float dy = wpt.y - pos.Long;
            const float dist = std::sqrt(dx * dx + dy * dy);

            // Within 20px of waypoint → snap arrival, release autopilot
            if (dist < 20.f)
            {
                shape->ClearWaypoint();
            }
            else
            {
                float heading = std::atan2(dx, -dy) * 180.f / kPi;
                if (heading < 0.f) heading += 360.f;
                shape->SetTargetHeading(heading);
            }
        }
    }

    // 2. Physics update
    Radar::Update(dt);

    // 3. Conflict detection + proximity warning
    auto conflicts = mConflictDetector.Detect(GetEntities());
    auto proximities = mProximityDetector.Detect(GetEntities());

    std::set<std::string> conflictingSquawks;
    for (const auto& cp : conflicts)
    {
        conflictingSquawks.insert(cp.a.GetString());
        conflictingSquawks.insert(cp.b.GetString());
    }
    std::set<std::string> proximateSquawks;
    for (const auto& pp : proximities)
    {
        proximateSquawks.insert(pp.a.GetString());
        proximateSquawks.insert(pp.b.GetString());
    }

    for (auto& [key, aircraft] : GetEntities())
    {
        if (auto shape = std::dynamic_pointer_cast<AircraftShape>(aircraft))
        {
            const bool inConflict = conflictingSquawks.count(key.GetString()) > 0;
            shape->SetConflictAlert(inConflict);
            // Proximity = in warning zone but not already a full violation
            shape->SetProximityAlert(!inConflict &&
                                     proximateSquawks.count(key.GetString()) > 0);
        }
    }

    // 4. Exit / landing check — collect then erase to avoid iterator invalidation
    std::vector<std::pair<SquawkCode, bool>> toErase;  // {squawk, isLanding}
    for (const auto& [key, aircraft] : GetEntities())
    {
        if (aircraft->IsLanded())
        {
            toErase.emplace_back(key, true);
        }
        else
        {
            const auto& pos = aircraft->GetPosition();
            if (pos.Lat < -20.f || pos.Lat > mWindowSize.x + 20.f || pos.Long < -20.f ||
                pos.Long > mWindowSize.y + 20.f)
            {
                toErase.emplace_back(key, false);
            }
        }
    }
    for (const auto& [k, isLanding] : toErase)
    {
        if (mSelected && mSelected->GetSquawkCode() == k.GetString())
        {
            mSelected = nullptr;
            mDragging = false;
        }
        if (isLanding)
            mSession.RegisterLanding();
        else
            mSession.RegisterHandoff();
        GetEntities().erase(k);
    }

    // 5. Spawn when timer fires and we're under the aircraft cap
    if (mSession.spawnTimer >= GameSession::SpawnInterval &&
        mSession.state == GameState::Playing)
    {
        SpawnAircraft();
        mSession.spawnTimer = 0.f;
    }

    // 6. Session state machine
    mSession.Update(dt, !conflicts.empty());

    // 7. Command input processing
    mCommandInput->Update(dt);
    if (auto rawCmd = mCommandInput->ConsumePendingCommand())
    {
        auto result = CommandParser::Parse(*rawCmd);
        if (result.command)
        {
            const auto& pc = *result.command;
            auto it = GetEntities().find(pc.target);
            if (it != GetEntities().end())
            {
                auto shape = std::dynamic_pointer_cast<AircraftShape>(it->second);
                const std::string sqwk = pc.target.GetString();

                switch (pc.type)
                {
                    case CommandType::Heading:
                        if (shape) shape->ClearWaypoint();
                        it->second->CancelILS();
                        it->second->SetTargetHeading(pc.value);
                        mCommandInput->SetFeedback("HDG " + sqwk + " -> " +
                                                   std::to_string(static_cast<int>(pc.value)));
                        break;

                    case CommandType::Speed: {
                        if (shape) shape->ClearWaypoint();
                        it->second->SetTargetSpeed(pc.value * kFromKnots);
                        mCommandInput->SetFeedback("SPD " + sqwk + " -> " +
                                                   std::to_string(static_cast<int>(pc.value)) +
                                                   "kt");
                        break;
                    }

                    case CommandType::FlightLevel:
                        if (shape) shape->ClearWaypoint();
                        it->second->SetTargetFlightLevel(static_cast<unsigned int>(pc.value));
                        mCommandInput->SetFeedback("FL " + sqwk + " -> FL" +
                                                   std::to_string(static_cast<int>(pc.value)));
                        break;

                    case CommandType::Dct: {
                        const Waypoint* wp = FindWaypoint(pc.strValue);
                        if (wp)
                        {
                            it->second->CancelILS();
                            if (shape) shape->SetWaypoint(wp->x, wp->y);
                            mCommandInput->SetFeedback("DCT " + sqwk + " -> " + pc.strValue);
                        }
                        break;
                    }

                    case CommandType::Ils: {
                        const Runway* rwy = FindRunway(pc.strValue);
                        if (!rwy)
                        {
                            mCommandInput->SetFeedback("Unknown runway: " + pc.strValue);
                        }
                        else if (it->second->ArmILS({rwy->headingDeg, rwy->thresholdX,
                                                     rwy->thresholdY, kGlideslopeFLPerPx}))
                        {
                            if (shape) shape->ClearWaypoint();
                            mCommandInput->SetFeedback("ILS RWY" + pc.strValue + " " + sqwk);
                        }
                        else
                        {
                            mCommandInput->SetFeedback("Unable ILS " + pc.strValue + ": " + sqwk +
                                                       " not inside the approach cone");
                        }
                        break;
                    }

                    case CommandType::Handoff: {
                        const auto& pos = it->second->GetPosition();
                        const float edgeDist =
                            std::min({pos.Lat, mWindowSize.x - pos.Lat, pos.Long,
                                      mWindowSize.y - pos.Long});
                        if (edgeDist > kHandoffZonePx)
                        {
                            mCommandInput->SetFeedback("Unable HND: " + sqwk +
                                                       " not near the sector boundary");
                            break;
                        }
                        if (mSelected && mSelected->GetSquawkCode() == sqwk)
                        {
                            mSelected->SetSelected(false);
                            mSelected = nullptr;
                            mDragging = false;
                        }
                        mSession.RegisterHandoff();
                        GetEntities().erase(it);
                        mCommandInput->SetFeedback("HND " + sqwk + " -> CTR");
                        break;
                    }
                }
            }
            else
            {
                mCommandInput->SetFeedback("No aircraft: " + pc.target.GetString());
            }
        }
        else
        {
            mCommandInput->SetFeedback(result.error);
        }
    }

    // 8. Rebuild drawable list each frame
    mRenderEngine->ClearDrawables();
    mRenderEngine->AddDrawables(mRadarBackground);
    mRenderEngine->AddDrawables(mAirspaceShape);
    DrawEntities();
    DrawPredictivePath();
    if (mDragging && mSelected)
    {
        const auto& pos = mSelected->GetPosition();
        (*mHeadingDragLine)[0] = {sf::Vector2f{pos.Lat, pos.Long}, sf::Color::Cyan};
        (*mHeadingDragLine)[1] = {mDragWorldPos, sf::Color{0, 255, 255, 80}};
        mRenderEngine->AddDrawables(mHeadingDragLine);
    }
    mRenderEngine->AddDrawables(mCommandInput);
    mRenderEngine->AddDrawables(mGameOverlay);

    // 9. Update HUD
    mGameOverlay->Update(mSession, !conflicts.empty(), dt);
}

void RadarControl::DrawEntities()
{
    for (auto& [key, value] : GetEntities())
    {
        if (auto shape = std::dynamic_pointer_cast<AircraftShape>(value))
            mRenderEngine->AddDrawables(shape);
    }
}

void RadarControl::DrawPredictivePath()
{
    if (!mSelected) return;

    mPredictivePath->clear();

    // Simulate 90 visual seconds in 1-second steps, using the same physics as Aircraft::Update.
    // Turn rate is speed-dependent (bank-angle limited) to match actual aircraft behaviour.
    static constexpr float kSimStep = 1.f;
    static constexpr int kSimSteps = 90;

    const auto& pos = mSelected->GetPosition();
    float x = pos.Lat;
    float y = pos.Long;
    float heading = mSelected->GetHeading();
    const float targetHeading = mSelected->GetTargetHeading();
    const float speed = mSelected->GetSpeed();
    const float maxBankDeg = mSelected->GetPerf().maxBankDeg;

    float prevX = x, prevY = y;

    for (int i = 1; i <= kSimSteps; ++i)
    {
        // Speed-dependent turn rate (matches Aircraft::Update)
        const float turnRate = ComputeTurnRate(speed, maxBankDeg);
        float delta = fmodf((targetHeading - heading + 540.f), 360.f) - 180.f;
        float maxChange = turnRate * kSimStep;
        heading = fabsf(delta) <= maxChange
                      ? targetHeading
                      : fmodf((heading + (delta > 0.f ? maxChange : -maxChange) + 360.f),
                              360.f);

        float rad = heading * kPi / 180.f;
        x += kSimStep * speed * std::sin(rad);
        y -= kSimStep * speed * std::cos(rad);

        float t = static_cast<float>(i) / kSimSteps;
        uint8_t alpha = static_cast<uint8_t>(130.f * (1.f - t));

        if (i % 10 == 0)
        {
            float perpRad = rad + kPi / 2.f;
            constexpr float tickLen = 6.f;
            sf::Color tickCol{80, 200, 255, alpha};
            mPredictivePath->append(
                {{x + std::sin(perpRad) * tickLen, y - std::cos(perpRad) * tickLen}, tickCol});
            mPredictivePath->append(
                {{x - std::sin(perpRad) * tickLen, y + std::cos(perpRad) * tickLen}, tickCol});
        }
        else if (i % 5 == 0)
        {
            float perpRad = rad + kPi / 2.f;
            constexpr float tickLen = 3.f;
            sf::Color tickCol{40, 150, 200, alpha};
            mPredictivePath->append(
                {{x + std::sin(perpRad) * tickLen, y - std::cos(perpRad) * tickLen}, tickCol});
            mPredictivePath->append(
                {{x - std::sin(perpRad) * tickLen, y + std::cos(perpRad) * tickLen}, tickCol});
        }
        else
        {
            sf::Color dashCol{0, 100, 160, static_cast<uint8_t>(alpha / 2)};
            mPredictivePath->append({{prevX, prevY}, dashCol});
            mPredictivePath->append({{x, y}, dashCol});
        }

        prevX = x;
        prevY = y;
    }

    if (mPredictivePath->getVertexCount() > 0)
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

    if (const auto* kp = event->getIf<sf::Event::KeyPressed>())
    {
        if (kp->code == sf::Keyboard::Key::F1)
        {
            mGameOverlay->ToggleHelp();
            return;
        }
        // R restarts only on the game-over screen; during play it is ordinary text
        if (kp->code == sf::Keyboard::Key::R && mSession.state == GameState::GameOver)
        {
            Reset();
            mSwallowRestartChar = true;
            return;
        }
    }

    // Block all game-play input during game over (R and F1 handled above)
    if (mSession.state == GameState::GameOver) return;

    // Route text events to command input widget
    mCommandInput->HandleEvent(event);

    // --- Mouse: click-drag heading control (Endless ATC style) ---
    if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f worldPos =
            window.mapPixelToCoords(sf::Mouse::getPosition(window));

        if (mb->button == sf::Mouse::Button::Left)
        {
            bool hitAircraft = false;
            for (auto& [_, aircraft] : GetEntities())
            {
                if (auto shape = std::dynamic_pointer_cast<AircraftShape>(aircraft))
                {
                    if (shape->ContainsPoint(worldPos))
                    {
                        if (mSelected) mSelected->SetSelected(false);
                        mSelected = shape;
                        mSelected->SetSelected(true);
                        mDragging = true;
                        mDragWorldPos = worldPos;
                        hitAircraft = true;
                        break;
                    }
                }
            }
            // Click on empty space deselects
            if (!hitAircraft && mSelected)
            {
                mSelected->SetSelected(false);
                mSelected = nullptr;
                mDragging = false;
            }
        }

        // Right-click: quick heading toward cursor (alternative to drag)
        if (mb->button == sf::Mouse::Button::Right && mSelected)
        {
            const auto& pos = mSelected->GetPosition();
            const float dx = worldPos.x - pos.Lat;
            const float dy = worldPos.y - pos.Long;
            float heading = std::atan2(dx, -dy) * 180.f / kPi;
            if (heading < 0.f) heading += 360.f;
            mSelected->SetTargetHeading(heading);
            mSelected->ClearWaypoint();
        }
    }

    if (const auto* mm = event->getIf<sf::Event::MouseMoved>())
    {
        if (mDragging)
            mDragWorldPos = window.mapPixelToCoords({mm->position.x, mm->position.y});
    }

    if (const auto* mr = event->getIf<sf::Event::MouseButtonReleased>())
    {
        if (mr->button == sf::Mouse::Button::Left && mDragging)
        {
            mDragging = false;
            if (mSelected)
            {
                const auto& pos = mSelected->GetPosition();
                const float dx = mDragWorldPos.x - pos.Lat;
                const float dy = mDragWorldPos.y - pos.Long;
                // Only apply if dragged far enough to be intentional (> 15px)
                if (dx * dx + dy * dy > 225.f)
                {
                    float heading = std::atan2(dx, -dy) * 180.f / kPi;
                    if (heading < 0.f) heading += 360.f;
                    mSelected->SetTargetHeading(heading);
                    mSelected->ClearWaypoint();
                }
            }
        }
    }
}

void RadarControl::UpdateHeldKeys(float dt)
{
    if (!mSelected || mSession.state == GameState::GameOver) return;

    // Held arrows: heading at standard rate, speed at 50 kt per second
    static constexpr float kHeadingRateDegPerSec = 45.f;
    static constexpr float kSpeedRateKtPerSec = 50.f;
    using sf::Keyboard::isKeyPressed;
    using Key = sf::Keyboard::Key;

    const float turn = (isKeyPressed(Key::Right) ? 1.f : 0.f) - (isKeyPressed(Key::Left) ? 1.f : 0.f);
    if (turn != 0.f)
    {
        mSelected->ClearWaypoint();
        mSelected->CancelILS();
        mSelected->SetTargetHeading(mSelected->GetTargetHeading() +
                                    turn * kHeadingRateDegPerSec * dt);
    }
    const float accel = (isKeyPressed(Key::Up) ? 1.f : 0.f) - (isKeyPressed(Key::Down) ? 1.f : 0.f);
    if (accel != 0.f)
        mSelected->SetTargetSpeed(mSelected->GetTargetSpeed() +
                                  accel * kSpeedRateKtPerSec * kFromKnots * dt);
}

bool RadarControl::IsGameOver() const
{
    return mSession.state == GameState::GameOver;
}

void RadarControl::Reset()
{
    GetEntities().clear();
    mSelected = nullptr;
    mDragging = false;
    mSession.Reset();
    mCommandInput->ClearBuffer();
    // Re-populate with initial aircraft
    SpawnAircraft();
    SpawnAircraft();
    mSession.spawnTimer = 0.f;
    ATCOS_LIB_INFO("Game reset");
}

void RadarControl::SpawnAircraft()
{
    if (GetEntities().size() >= kMaxAircraft) return;

    // Generate a unique squawk code via monotonic counter
    SquawkCode squawk;
    do
    {
        unsigned int n = mNextSquawk++ % 4096U;
        squawk = SquawkCode(n / 512U, (n / 64U) % 8U, (n / 8U) % 8U, n % 8U);
    } while (GetEntities().count(squawk) > 0);

    const float w = mWindowSize.x;
    const float h = mWindowSize.y;

    std::uniform_real_distribution<float> edgePosX(60.f, w - 60.f);
    std::uniform_real_distribution<float> edgePosY(40.f, h - 60.f);
    std::uniform_real_distribution<float> deviationDist(-20.f, 20.f);
    std::uniform_int_distribution<int> typeDist(0, kSpawnTypeCount - 1);
    std::uniform_int_distribution<unsigned int> flDist(5U, 15U);
    std::uniform_int_distribution<int> edgeDist(0, 3);

    // Pick aircraft type and derive a speed within its TRACON entry envelope
    const AircraftType acType = kSpawnTypes[typeDist(mRng)];
    const auto& perf = GetPerformance(acType);
    // Approach control typically handles at 60-90% of max speed
    const float minKt = perf.minSpeedKt * 1.2f;
    const float maxKt = perf.maxSpeedKt * 0.85f;
    std::uniform_real_distribution<float> ktDist(minKt, maxKt);

    // Pick an entry point and level clear of existing traffic; skip this spawn if the
    // entry gates are too busy (the next spawn interval tries again).
    static constexpr int kSpawnAttempts = 10;
    float x = 0.f, y = 0.f, wx = 0.f, wy = 0.f;
    unsigned int fl = 0U;
    bool clear = false;
    for (int attempt = 0; attempt < kSpawnAttempts && !clear; ++attempt)
    {
        switch (edgeDist(mRng))
        {
            case 0:  // top → bottom
                x = edgePosX(mRng); y = -10.f;
                wx = w - x;         wy = h + 10.f;
                break;
            case 1:  // right → left
                x = w + 10.f; y = edgePosY(mRng);
                wx = -10.f;   wy = h - y;
                break;
            case 2:  // bottom → top
                x = edgePosX(mRng); y = h + 10.f;
                wx = w - x;         wy = -10.f;
                break;
            default:  // left → right
                x = -10.f;     y = edgePosY(mRng);
                wx = w + 10.f; wy = h - y;
                break;
        }
        fl = flDist(mRng) * 10U;

        clear = std::none_of(GetEntities().begin(), GetEntities().end(), [&](const auto& entry) {
            const auto& other = *entry.second;
            const float dx = other.GetPosition().Lat - x;
            const float dy = other.GetPosition().Long - y;
            const unsigned int ofl = other.GetFlightLevel();
            const unsigned int vert = ofl > fl ? ofl - fl : fl - ofl;
            return dx * dx + dy * dy < kProximityMinima.horizontal * kProximityMinima.horizontal &&
                   vert < kProximityMinima.vertical;
        });
    }
    if (!clear)
    {
        ATCOS_LIB_DEBUG("Spawn skipped: no conflict-free entry found");
        return;
    }

    // Heading toward waypoint plus a small random deviation for natural variation
    const float dx = wx - x;
    const float dy = wy - y;
    float heading = std::atan2(dx, -dy) * 180.f / kPi;
    if (heading < 0.f) heading += 360.f;
    heading += deviationDist(mRng);
    if (heading < 0.f) heading += 360.f;
    if (heading >= 360.f) heading -= 360.f;

    const float kt = ktDist(mRng);
    const float speed = kt * kFromKnots;  // convert to internal px/s

    auto shape = std::make_shared<AircraftShape>();
    shape->SetType(acType);
    shape->SetSquawkCode(squawk.GetString());
    shape->SetPosition(x, y);
    shape->SetHeading(heading);
    shape->SetTargetHeading(heading);
    shape->SetSpeed(speed);
    shape->SetTargetSpeed(speed);
    shape->SetFlightLevel(fl);
    shape->SetTargetFlightLevel(fl);
    shape->SetWaypoint(wx, wy);

    GetEntities()[squawk] = shape;
    ATCOS_LIB_INFO("Spawned {} {} FL{} {}kt", perf.icaoCode, squawk.GetString(), fl,
                   static_cast<int>(kt));
}
