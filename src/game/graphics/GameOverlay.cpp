#include "GameOverlay.hpp"
#include "UiFont.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <string>

namespace
{
// Help for this game: the examples use the airport's own fixes and active runways
std::string BuildHelp(const Airspace& airspace, bool callsigns)
{
    const std::string fix = airspace.fixes.empty() ? "FIX" : airspace.fixes.front().name;
    std::string runway = "27";
    for (const auto& rwy : airspace.runways)
        if (rwy.active)
        {
            runway = rwy.id;
            break;
        }
    std::string fixes;
    for (const auto& wp : airspace.fixes) fixes += (fixes.empty() ? "" : " ") + wp.name;

    const auto row = [](const std::string& left, std::size_t width, const std::string& right)
    {
        return left + std::string(left.size() < width ? width - left.size() : 1, ' ') + right +
               "\n";
    };
    std::string h;
    h += "  HOW TO PLAY  " + airspace.name + "\n";
    h += "  ----------------------------------------\n\n";
    h += row("  Click aircraft", 23, "Select (or its label)");
    h += row("  Tab / Shift+Tab", 23, "Next / previous aircraft");
    h += row("  Drag from aircraft", 23, "Set heading");
    h += row("  Right-click", 23, "Point to heading");
    h += row("  Arrows (hold)", 23, "Turn / speed");
    h += row("  Mouse wheel", 23, "Zoom");
    h += row("  Middle/Shift+drag", 23, "Pan (Home: reset)");
    h += "\n  TYPE COMMANDS + Enter (Up: previous):\n";
    h += "    (selecting types its name, Tab completes)\n";
    h += row("    1234 HDG 270", 20, "set heading");
    h += row("    1234 SPD 220", 20, "set speed (knots)");
    h += row("    1234 FL 090", 20, "set altitude (FL)");
    h += row("    1234 DCT " + fix, 20, "fly direct to fix");
    h += row("    1234 ILS " + runway, 20, "cleared ILS approach");
    h += row("    1234 HND", 20, "hand off at boundary");
    if (callsigns) h += "    Callsigns work too: BAW123 HDG 270\n";
    h += "\n";
    if (!fixes.empty()) h += "  Fixes: " + fixes + "\n";
    h += "  Runways in use: " + airspace.ActiveRunways() + "\n\n";
    const std::string exit = ">" + fix.substr(0, 3) + "120";
    h += row("  ARR", 13, "land it on the ILS         +3");
    std::string leave = "leave over " + fix + " at FL120";
    leave += std::string(leave.size() < 27 ? 27 - leave.size() : 1, ' ') + "+2";
    h += row("  " + exit, 13, leave);
    h += "  Arrival leaving the sector = strike\n";
    h += "  Separation 3nm / 1000ft; 5s loss = strike\n";
    h += "  3 strikes = GAME OVER\n\n";
    h += "  F1: Help (pauses)  F2: Pause  R: Restart";
    return h;
}
}  // namespace

static constexpr float kTimerBarW = 120.f;
static constexpr float kTimerBarH = 8.f;

GameOverlay::GameOverlay()
    : mScoreText(UiFont()),
      mStrikeText(UiFont()),
      mStatsText(UiFont()),
      mClockText(UiFont()),
      mAlertText(UiFont()),
      mGameOverText(UiFont()),
      mGameOverStats(UiFont()),
      mHelpText(UiFont()),
      mConflictTimerLabel(UiFont()),
      mPausedText(UiFont(), "PAUSED   F2 to resume", 13)
{
}

void GameOverlay::Initialize(sf::Vector2f windowSize)
{
    mWindowSize = windowSize;

    // Top status bar background
    mTopBar.setSize({windowSize.x, 28.f});
    mTopBar.setFillColor(sf::Color{10, 14, 20, 210});
    mTopBar.setPosition({0.f, 0.f});

    // Score — top left
    mScoreText.setCharacterSize(13);
    mScoreText.setFillColor(sf::Color{0, 210, 120});
    mScoreText.setPosition({8.f, 6.f});

    // Strikes — top right
    mStrikeText.setCharacterSize(13);
    mStrikeText.setFillColor(sf::Color{0, 210, 120});

    // Secondary figures, quieter than the score and strikes
    for (sf::Text* t : {&mStatsText, &mClockText})
    {
        t->setCharacterSize(12);
        t->setFillColor(sf::Color{140, 175, 155});
    }

    // Conflict alert — centred just under the top bar, the countdown under it
    mAlertText.setCharacterSize(13);
    mAlertText.setFillColor(sf::Color{255, 70, 70});
    mAlertText.setString("!! SEPARATION VIOLATION !!");
    {
        sf::FloatRect ar = mAlertText.getLocalBounds();
        mAlertText.setPosition({(windowSize.x - ar.size.x) / 2.f, 33.f});
    }

    // Paused: where the conflict alert would be (nothing moves while paused)
    mPausedText.setFillColor(sf::Color{230, 200, 90});
    const sf::FloatRect pb = mPausedText.getLocalBounds();
    mPausedText.setPosition({(windowSize.x - pb.size.x) / 2.f, 33.f});
    mPausedBg.setSize({pb.size.x + 20.f, pb.size.y + 12.f});
    mPausedBg.setPosition(mPausedText.getPosition() + pb.position - sf::Vector2f{10.f, 6.f});
    mPausedBg.setFillColor(sf::Color{20, 18, 8, 225});
    mPausedBg.setOutlineColor(sf::Color{230, 200, 90, 160});
    mPausedBg.setOutlineThickness(1.f);

    // Conflict timer bar — just below top bar when active
    mConflictTimerBg.setSize({kTimerBarW, kTimerBarH});
    mConflictTimerBg.setFillColor(sf::Color{40, 40, 40, 200});
    mConflictTimerBg.setOutlineColor(sf::Color{80, 80, 80});
    mConflictTimerBg.setOutlineThickness(0.5f);

    mConflictTimerFill.setSize({0.f, kTimerBarH});
    mConflictTimerFill.setFillColor(sf::Color{255, 70, 70, 200});
    mConflictTimerLabel.setCharacterSize(10);
    mConflictTimerLabel.setFillColor(sf::Color{200, 200, 200, 180});

    // Game over text
    mGameOverText.setCharacterSize(22);
    mGameOverText.setFillColor(sf::Color{255, 110, 100});
    mGameOverStats.setCharacterSize(13);
    mGameOverStats.setFillColor(sf::Color{210, 225, 215});
    mGameOverBg.setFillColor(sf::Color{8, 12, 20, 235});
    mGameOverBg.setOutlineColor(sf::Color{255, 90, 80, 180});
    mGameOverBg.setOutlineThickness(1.f);

    // Help text
    mHelpText.setCharacterSize(13);
    mHelpText.setFillColor(sf::Color{200, 220, 200});
    if (mHelpText.getString().isEmpty()) mHelpText.setString(BuildHelp(Airspace::Builtin(), false));
    LayOutHelp();

    mInitialized = true;
}

void GameOverlay::SetHelp(const Airspace& airspace, bool callsigns)
{
    mHelpText.setString(BuildHelp(airspace, callsigns));
    LayOutHelp();
}

void GameOverlay::LayOutHelp()
{
    // Centred, and scaled down to fit between the HUD bars in a small window
    static constexpr float kHudBarsPx = 60.f;
    const sf::Vector2f windowSize = mWindowSize;
    const sf::FloatRect hb = mHelpText.getLocalBounds();
    const sf::Vector2f panel{hb.size.x + 32.f, hb.size.y + 28.f};
    const float scale =
        std::min({1.f, (windowSize.x - 16.f) / panel.x, (windowSize.y - kHudBarsPx) / panel.y});
    const sf::Vector2f panelPos = (windowSize - panel * scale) / 2.f;
    mHelpBg.setSize(panel);
    mHelpBg.setScale({scale, scale});
    mHelpBg.setPosition(panelPos);
    mHelpText.setScale({scale, scale});
    mHelpText.setPosition(panelPos + sf::Vector2f{16.f, 12.f - hb.position.y} * scale);
    mHelpBg.setFillColor(sf::Color{8, 12, 20, 230});
    mHelpBg.setOutlineColor(sf::Color{0, 130, 90, 200});
    mHelpBg.setOutlineThickness(1.f);
}

void GameOverlay::Update(const GameSession& session, bool hasConflict, float timeScale, float dt)
{
    if (!mInitialized) return;

    mScoreText.setString("SCORE  " + std::to_string(session.score));

    // Strike pips: filled circle for each strike
    std::string strikeStr = "STRIKES  ";
    for (int i = 0; i < GameSession::MaxStrikes; ++i)
        strikeStr += (i < session.strikes) ? "[X]" : "[ ]";
    mStrikeText.setString(strikeStr);
    mStrikeText.setFillColor(session.strikes > 0 ? sf::Color{255, 100, 100}
                                                  : sf::Color{0, 210, 120});
    const sf::FloatRect sr = mStrikeText.getLocalBounds();
    mStrikeText.setPosition({mWindowSize.x - sr.size.x - 10.f, 7.f});

    // After the score: what has been handled so far
    static constexpr float kGapPx = 18.f;
    const auto& st = session.stats;
    mStatsText.setString(std::to_string(st.landed) + " landed  " +
                         std::to_string(st.cleanExits + st.offClearanceExits) + " exited");
    mStatsText.setPosition(
        {mScoreText.getPosition().x + mScoreText.getLocalBounds().size.x + kGapPx, 8.f});

    // Before the strikes: game clock (h:mm:ss) and how fast it runs
    const int secs = static_cast<int>(session.simSeconds);
    std::ostringstream clock;
    clock << secs / 3600 << ':' << std::setw(2) << std::setfill('0') << secs / 60 % 60 << ':'
          << std::setw(2) << secs % 60 << "  x" << timeScale;
    mClockText.setString(clock.str());
    mClockText.setPosition(
        {mStrikeText.getPosition().x - mClockText.getLocalBounds().size.x - kGapPx, 8.f});
    // In a narrow window the counts give way to the clock
    mStatsFit = mStatsText.getPosition().x + mStatsText.getLocalBounds().size.x + kGapPx <=
                mClockText.getPosition().x;

    // Alert flashing
    if (hasConflict)
    {
        mAlertFlashTimer += dt;
        if (mAlertFlashTimer >= 0.35f)
        {
            mAlertFlashTimer = 0.f;
            mAlertVisible = !mAlertVisible;
        }
    }
    else
    {
        mAlertVisible = false;
        mAlertFlashTimer = 0.f;
    }

    // Conflict timer progress bar
    mTimerVisible = hasConflict && session.conflictTimer > 0.f;
    if (mTimerVisible)
    {
        const float pct =
            std::min(session.conflictTimer / GameSession::ConflictStrikeThreshold, 1.f);
        const float barX = (mWindowSize.x - kTimerBarW) / 2.f;
        const float barY = 52.f;

        mConflictTimerBg.setPosition({barX, barY});
        mConflictTimerFill.setSize({kTimerBarW * pct, kTimerBarH});
        mConflictTimerFill.setPosition({barX, barY});

        // Colour shifts from amber to red as bar fills
        const uint8_t r = 255;
        const uint8_t g = static_cast<uint8_t>(80.f * (1.f - pct));
        mConflictTimerFill.setFillColor({r, g, 40, 220});

        std::ostringstream tss;
        tss.precision(1);
        tss << std::fixed << session.conflictTimer << "s";
        mConflictTimerLabel.setString(tss.str());
        sf::FloatRect tlb = mConflictTimerLabel.getLocalBounds();
        mConflictTimerLabel.setPosition(
            {barX + kTimerBarW + 4.f, barY - 1.f});
    }

    // Game over screen
    mShowGameOver = (session.state == GameState::GameOver);
    if (mShowGameOver)
    {
        // Title, then what happened this game, in a box in the middle
        const auto& st = session.stats;
        const int secs = static_cast<int>(session.simSeconds);
        const auto line = [](const std::string& label, const std::string& value)
        {
            return label + std::string(label.size() < 20 ? 20 - label.size() : 1, ' ') + value +
                   "\n";
        };
        std::ostringstream time;
        time << secs / 3600 << ':' << std::setw(2) << std::setfill('0') << secs / 60 % 60 << ':'
             << std::setw(2) << secs % 60;
        const std::string best =
            mBestBeaten ? "  NEW BEST" : "  (best " + std::to_string(mPreviousBest) + ")";
        mGameOverStats.setString(line("Score", std::to_string(session.score) + best) + "\n" +
                                 line("Landed", std::to_string(st.landed)) +
                                 line("Clean exits", std::to_string(st.cleanExits)) +
                                 line("Off clearance", std::to_string(st.offClearanceExits)) +
                                 line("Missed arrivals", std::to_string(st.missedArrivals)) +
                                 line("Separation lost", std::to_string(st.conflictStrikes)) +
                                 line("Time controlled", time.str()) + "\nR  new game");

        mGameOverText.setString("GAME OVER");
        const sf::FloatRect tb = mGameOverText.getLocalBounds();
        const sf::FloatRect sb = mGameOverStats.getLocalBounds();
        static constexpr float kPadPx = 20.f;
        static constexpr float kGapPx = 14.f;
        const sf::Vector2f box{std::max(tb.size.x, sb.size.x) + 2 * kPadPx,
                               tb.size.y + kGapPx + sb.size.y + 2 * kPadPx};
        const sf::Vector2f boxPos = (mWindowSize - box) / 2.f;
        mGameOverBg.setSize(box);
        mGameOverBg.setPosition(boxPos);
        mGameOverText.setPosition({boxPos.x + (box.x - tb.size.x) / 2.f - tb.position.x,
                                   boxPos.y + kPadPx - tb.position.y});
        mGameOverStats.setPosition({boxPos.x + kPadPx - sb.position.x,
                                    boxPos.y + kPadPx + tb.size.y + kGapPx - sb.position.y});
        mHelpVisible = false;
    }
}

void GameOverlay::ToggleHelp()
{
    mHelpVisible = !mHelpVisible;
}

void GameOverlay::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (!mInitialized) return;
    target.draw(mTopBar, states);
    target.draw(mScoreText, states);
    target.draw(mStrikeText, states);
    if (mStatsFit) target.draw(mStatsText, states);
    target.draw(mClockText, states);

    // The alert text flashes; the countdown under it stays put, so it can be read
    if (mAlertVisible) target.draw(mAlertText, states);
    if (mPaused)
    {
        target.draw(mPausedBg, states);
        target.draw(mPausedText, states);
    }
    if (mTimerVisible)
    {
        target.draw(mConflictTimerBg, states);
        target.draw(mConflictTimerFill, states);
        target.draw(mConflictTimerLabel, states);
    }

    if (mShowGameOver)
    {
        // Dark overlay behind game-over text
        sf::RectangleShape overlay;
        overlay.setSize(mWindowSize);
        overlay.setFillColor(sf::Color{0, 0, 0, 170});
        target.draw(overlay, states);
        target.draw(mGameOverBg, states);
        target.draw(mGameOverText, states);
        target.draw(mGameOverStats, states);
    }

    if (mHelpVisible)
    {
        target.draw(mHelpBg, states);
        target.draw(mHelpText, states);
    }
}
