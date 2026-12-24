#include "RadarControl.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>
#include <utility>

#include "log.hpp"

namespace
{
Vec2 ToVec2(sf::Vector2f v)
{
    return {v.x, v.y};
}
}  // namespace

RadarControl::RadarControl()
    : mCommandInput(std::make_shared<CommandInput>()),
      mGameOverlay(std::make_shared<GameOverlay>()),
      mRadarBackground(std::make_shared<RadarBackground>()),
      mAirspaceShape(std::make_shared<AirspaceShape>()),
      mHeadingDragLine(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines, 2)),
      mPredictivePath(std::make_shared<sf::VertexArray>(sf::PrimitiveType::Lines))
{
    ATCOS_INFO("Radar Initialized!");
}

void RadarControl::AddRenderEngine(std::shared_ptr<RenderEngine> re)
{
    mRenderEngine = std::move(re);
}

void RadarControl::SetWindowSize(unsigned int width, unsigned int height)
{
    const sf::Vector2f size{static_cast<float>(width), static_cast<float>(height)};
    mCommandInput->Initialize({0.f, size.y - 28.f}, size.x);
    mGameOverlay->Initialize(size);
    mRadarBackground->Initialize(size);
    mAirspaceShape->Initialize(size);

    mSim = Simulation({size.x, size.y});
    Reset();
}

Aircraft* RadarControl::Selected()
{
    return mSelected ? mSim.Find(*mSelected) : nullptr;
}

void RadarControl::Deselect()
{
    mSelected.reset();
    mDragging = false;
}

void RadarControl::Update(float dt)
{
    mSim.Update(dt);
    if (mSelected && !Selected()) Deselect();  // landed, exited or handed off

    mCommandInput->Update(dt);
    for (const auto& event : mSim.ConsumeEvents())
    {
        ATCOS_INFO("{}", event);
        mCommandInput->SetFeedback(event);
    }
    if (auto cmd = mCommandInput->ConsumePendingCommand())
        mCommandInput->SetFeedback(mSim.Execute(*cmd));

    // Rebuild the drawable list each frame, back to front
    SyncShapes();
    mRenderEngine->ClearDrawables();
    mRenderEngine->AddDrawables(mRadarBackground);
    mRenderEngine->AddDrawables(mAirspaceShape);
    for (const auto& [squawk, shape] : mShapes) mRenderEngine->AddDrawables(shape);
    if (const Aircraft* selected = Selected())
    {
        DrawPredictivePath(*selected);
        if (mDragging)
        {
            const Vec2 pos = selected->GetPosition();
            (*mHeadingDragLine)[0] = {{pos.x, pos.y}, sf::Color::Cyan};
            (*mHeadingDragLine)[1] = {mDragWorldPos, sf::Color{0, 255, 255, 80}};
            mRenderEngine->AddDrawables(mHeadingDragLine);
        }
    }
    mRenderEngine->AddDrawables(mCommandInput);
    mRenderEngine->AddDrawables(mGameOverlay);

    mGameOverlay->Update(mSim.GetSession(), mSim.HasConflict(), dt);
}

void RadarControl::SyncShapes()
{
    const auto& aircraft = mSim.GetAircraft();
    const Vec2 sector = mSim.GetSectorSize();

    // Drop shapes whose aircraft left; create shapes for new arrivals
    for (auto it = mShapes.begin(); it != mShapes.end();)
        it = aircraft.count(it->first) ? std::next(it) : mShapes.erase(it);

    for (const auto& [squawk, ac] : aircraft)
    {
        auto& shape = mShapes[squawk];
        if (!shape) shape = std::make_shared<AircraftShape>();
        shape->Sync(ac, {mSelected == squawk, mSim.IsInConflict(squawk), mSim.IsInProximity(squawk)},
                    {sector.x, sector.y});
    }
}

void RadarControl::DrawPredictivePath(const Aircraft& aircraft)
{
    // Fly a copy of the aircraft forward 90 s in 1 s steps: same flight model and
    // autopilot (direct-to, ILS) as the real one.
    static constexpr float kSimStep = 1.f;
    static constexpr int kSimSteps = 90;

    mPredictivePath->clear();
    Aircraft ghost = aircraft;
    Vec2 prev = ghost.GetPosition();

    for (int i = 1; i <= kSimSteps; ++i)
    {
        ghost.Update(kSimStep);
        const Vec2 p = ghost.GetPosition();
        const float t = static_cast<float>(i) / kSimSteps;
        const auto alpha = static_cast<uint8_t>(130.f * (1.f - t));

        if (i % 5 == 0)
        {
            // Tick marks across the track: long every 10 s, short every 5 s
            const bool major = i % 10 == 0;
            const float tickLen = major ? 6.f : 3.f;
            const sf::Color tickCol =
                major ? sf::Color{80, 200, 255, alpha} : sf::Color{40, 150, 200, alpha};
            const Vec2 perp = HeadingVector(ghost.GetHeading() + 90.f);
            mPredictivePath->append({{p.x + perp.x * tickLen, p.y + perp.y * tickLen}, tickCol});
            mPredictivePath->append({{p.x - perp.x * tickLen, p.y - perp.y * tickLen}, tickCol});
        }
        else
        {
            const sf::Color dashCol{0, 100, 160, static_cast<uint8_t>(alpha / 2)};
            mPredictivePath->append({{prev.x, prev.y}, dashCol});
            mPredictivePath->append({{p.x, p.y}, dashCol});
        }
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

    if (const auto* kp = event->getIf<sf::Event::KeyPressed>())
    {
        if (kp->code == sf::Keyboard::Key::F1)
        {
            mGameOverlay->ToggleHelp();
            return;
        }
        // R restarts only on the game-over screen; during play it is ordinary text
        if (kp->code == sf::Keyboard::Key::R && IsGameOver())
        {
            Reset();
            mSwallowRestartChar = true;
            return;
        }
    }

    // Block all game-play input during game over (R and F1 handled above)
    if (IsGameOver()) return;

    mCommandInput->HandleEvent(event);

    if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f worldPos = window.mapPixelToCoords(mb->position);

        if (mb->button == sf::Mouse::Button::Left)
        {
            // Click an aircraft to select it (and start a heading drag); empty space deselects
            Deselect();
            for (const auto& [squawk, shape] : mShapes)
            {
                if (shape->ContainsPoint(worldPos))
                {
                    mSelected = squawk;
                    mDragging = true;
                    mDragWorldPos = worldPos;
                    break;
                }
            }
        }

        // Right-click: turn the selected aircraft toward the cursor
        if (mb->button == sf::Mouse::Button::Right)
        {
            if (Aircraft* ac = Selected())
                ac->AssignHeading(BearingDeg(ac->GetPosition(), ToVec2(worldPos)));
        }
    }

    if (const auto* mm = event->getIf<sf::Event::MouseMoved>())
    {
        if (mDragging) mDragWorldPos = window.mapPixelToCoords(mm->position);
    }

    if (const auto* mr = event->getIf<sf::Event::MouseButtonReleased>())
    {
        if (mr->button == sf::Mouse::Button::Left && mDragging)
        {
            mDragging = false;
            if (Aircraft* ac = Selected())
            {
                // Only apply if dragged far enough to be intentional
                static constexpr float kMinDragPx = 15.f;
                const Vec2 target = ToVec2(mDragWorldPos);
                if (Distance(ac->GetPosition(), target) > kMinDragPx)
                    ac->AssignHeading(BearingDeg(ac->GetPosition(), target));
            }
        }
    }
}

void RadarControl::UpdateHeldKeys(float dt)
{
    Aircraft* ac = Selected();
    if (!ac || IsGameOver()) return;

    // Held arrows: heading at standard rate, speed at 50 kt per second
    static constexpr float kHeadingRateDegPerSec = 45.f;
    static constexpr float kSpeedRateKtPerSec = 50.f;
    using sf::Keyboard::isKeyPressed;
    using Key = sf::Keyboard::Key;

    const float turn =
        (isKeyPressed(Key::Right) ? 1.f : 0.f) - (isKeyPressed(Key::Left) ? 1.f : 0.f);
    if (turn != 0.f)
        ac->AssignHeading(ac->GetTargetHeading() + turn * kHeadingRateDegPerSec * dt);

    const float accel =
        (isKeyPressed(Key::Up) ? 1.f : 0.f) - (isKeyPressed(Key::Down) ? 1.f : 0.f);
    if (accel != 0.f)
        ac->SetTargetSpeed(ac->GetTargetSpeed() +
                           accel * kSpeedRateKtPerSec * kSpeedKtToInternal * dt);
}

bool RadarControl::IsGameOver() const
{
    return mSim.GetSession().state == GameState::GameOver;
}

void RadarControl::Reset()
{
    mSim.Reset();
    mShapes.clear();
    Deselect();
    mCommandInput->ClearBuffer();
    ATCOS_INFO("New game");
}
