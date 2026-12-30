#include "GameOverlay.hpp"
#include "Theme.hpp"
#include "UiFont.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <string>

namespace
{
// Help for this game: the examples use the airport's own fixes and active runways
std::string BuildHelp(const Airspace& airspace)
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
    h += row("  Drag from aircraft", 23, "Heading now; onto a fix: DCT");
    h += row("  Right-click", 23, "The same, to the cursor");
    h += "\n  SET UP A CLEARANCE, then Enter sends it (Esc drops it):\n";
    h += row("  Sidebar panel", 23, "-/+, wheel, click a value, DCT/ILS");

    h += row("  Left / Right", 23, "Heading -/+ 5");
    h += row("  Up / Down", 23, "Speed -/+ 10 kt");
    h += row("  Shift+Up / Down", 23, "Altitude -/+ 1000 ft");
    h += "\n";
    h += row("  Mouse wheel", 23, "Zoom");
    h += row("  Middle/Shift+drag", 23, "Pan (Home: reset)");
    h += row("  Shift+Home", 23, "Centre on the selected aircraft");
    h += row("  Alert list", 23, "Bottom right; click: select");
    h += row("  Ctrl+drag", 23, "Range line (right-click: clear)");
    h += row("  Drag a data block", 23, "Move it (Ctrl+arrows: its leader)");
    h += row("  Click a block value", 23, "Type it (the wheel steps it)");
    h += "\n  TYPE COMMANDS + Enter (Up: previous):\n";
    h += "    (selecting types its name, Tab completes)\n";
    h += row("    NRV412 HDG 270", 24, "set heading");
    h += row("    NRV412 SPD 220", 24, "set speed (knots)");
    h += row("    NRV412 FL 40", 24, "set altitude (4000 ft)");
    h += row("    NRV412 DCT " + fix, 24, "fly direct to fix");
    h += row("    NRV412 ILS " + runway, 24, "cleared ILS approach");
    h += row("    NRV412 HOLD " + fix, 24, "hold at fix (right turns)");
    h += row("    NRV412 RES", 24, "resume own navigation");
    h += row("    NRV412 ACC", 24, "accept it (white: not yours yet)");
    h += row("    NRV412 TWR", 24, "to tower, once on the localiser");
    h += row("    NRV412 HND", 24, "to centre, near the boundary");
    h += "    several at once: NRV412 FL 40 HDG 120\n";
    h += "    or as said: DESCEND 4000 TURN LEFT HDG 250\n";
    h += "\n";
    if (!fixes.empty()) h += "  Fixes: " + fixes + "\n";
    h += "  Runways in use: " + airspace.ActiveRunways() + "\n\n";
    const std::string exit = fix.substr(0, 3) + "120";
    h += row("  ARR", 13, "land it on the ILS         +3");
    h += "    Arrivals fly their route on their own: gate,\n";
    h += "    IAF, base, IF (triangles); they hold at the\n";
    h += "    end. A heading takes them off it, RES back on\n";
    std::string leave = "leave over " + fix + " at FL120";
    leave += std::string(leave.size() < 27 ? 27 - leave.size() : 1, ' ') + "+2";
    h += row("  " + exit, 13, leave);
    h += "  Departures (DEP in the panel) climb straight\n";
    h += "    ahead to 5000 ft: climb them, DCT the gate\n";
    h += "  The runway in use faces the wind (top left);\n";
    h += "    a shift is announced 3 minutes ahead\n";
    h += "  ILS: armed anywhere ahead, joins in the cone at\n";
    h += "    or below the glideslope; too high: go-around\n";
    h += "  Incident: an arrival leaving the sector, or\n";
    h += "    separation (3nm / 1000ft) lost for 5 s\n";
    h += "  Endless: -5 each. Challenge: 3 = GAME OVER\n";
    h += "  Not transferred (TWR / HND) in time: -1\n\n";
    h += "  F1: Help (pauses)  F2/Esc: Pause, resume\n";
    h += "  PgUp/PgDn: Game speed  MENU: Settings";
    return h;
}
std::string MinSec(float seconds)
{
    const int s = static_cast<int>(seconds);
    std::ostringstream out;
    out << s / 60 << ':' << std::setw(2) << std::setfill('0') << s % 60;
    return out.str();
}
}  // namespace

static constexpr float kTimerBarWPx = 120.f;
static constexpr float kTimerBarHPx = 8.f;

GameOverlay::GameOverlay()
    : mAlertText(UiFont()),
      mGameOverText(UiFont()),
      mGameOverStats(UiFont()),
      mHelpText(UiFont()),
      mConflictTimerLabel(UiFont()),
      mPausedText(UiFont(), "PAUSED   Esc / F2 resume")
{
}

void GameOverlay::Initialize(sf::FloatRect area)
{
    mArea = area;
    const float centreX = area.position.x + area.size.x / 2.f;

    // Conflict alert — centred just under the top bar, the countdown under it
    mAlertText.setCharacterSize(theme::TextPx(13));
    mAlertText.setFillColor(theme::kAlert);
    mAlertText.setString("!! SEPARATION VIOLATION !!");
    {
        sf::FloatRect ar = mAlertText.getLocalBounds();
        mAlertText.setPosition({centreX - ar.size.x / 2.f, theme::Px(10.f)});
    }

    // Paused: where the conflict alert would be (nothing moves while paused)
    mPausedText.setCharacterSize(theme::TextPx(13));
    mPausedText.setFillColor(theme::kWarning);
    const sf::FloatRect pb = mPausedText.getLocalBounds();
    mPausedText.setPosition({centreX - pb.size.x / 2.f, theme::Px(10.f)});
    mPausedBg.setSize({pb.size.x + theme::Px(20.f), pb.size.y + theme::Px(12.f)});
    mPausedBg.setPosition(mPausedText.getPosition() + pb.position -
                          sf::Vector2f{theme::Px(10.f), theme::Px(6.f)});
    mPausedBg.setFillColor(theme::Alpha(theme::kWarningPanel, 225));
    mPausedBg.setOutlineColor(theme::Alpha(theme::kWarning, 160));
    mPausedBg.setOutlineThickness(1.f);

    // Conflict timer bar — just below top bar when active
    mConflictTimerBg.setSize({theme::Px(kTimerBarWPx), theme::Px(kTimerBarHPx)});
    mConflictTimerBg.setFillColor(theme::Alpha(theme::kPanel, 200));
    mConflictTimerBg.setOutlineColor(theme::kBorder);
    mConflictTimerBg.setOutlineThickness(0.5f);

    mConflictTimerFill.setSize({0.f, theme::Px(kTimerBarHPx)});
    mConflictTimerFill.setFillColor(theme::kAlert);
    mConflictTimerLabel.setCharacterSize(theme::TextPx(10));
    mConflictTimerLabel.setFillColor(theme::kText);

    // Game over text
    mGameOverText.setCharacterSize(theme::TextPx(22));
    mGameOverStats.setCharacterSize(theme::TextPx(13));
    mGameOverStats.setFillColor(theme::kText);
    mGameOverBg.setFillColor(theme::Alpha(theme::kPanel, 235));
    mGameOverBg.setOutlineThickness(1.f);

    // Help text
    mHelpText.setCharacterSize(theme::TextPx(13));
    mHelpText.setFillColor(theme::kText);
    if (mHelpText.getString().isEmpty()) mHelpText.setString(BuildHelp(Airspace::Builtin()));
    LayOutHelp();

    mInitialized = true;
}

void GameOverlay::SetHelp(const Airspace& airspace)
{
    mHelpText.setString(BuildHelp(airspace));
    LayOutHelp();
}

void GameOverlay::LayOutHelp()
{
    // Centred, and scaled down to fit between the HUD bars in a small window
    const float kMarginPx = theme::Px(24.f);
    const sf::Vector2f windowSize = mArea.size;
    const sf::FloatRect hb = mHelpText.getLocalBounds();
    const sf::Vector2f panel{hb.size.x + theme::Px(32.f), hb.size.y + theme::Px(28.f)};
    const float scale = std::min(
        {1.f, (windowSize.x - theme::Px(16.f)) / panel.x, (windowSize.y - kMarginPx) / panel.y});
    const sf::Vector2f panelPos = mArea.position + (windowSize - panel * scale) / 2.f;
    mHelpBg.setSize(panel);
    mHelpBg.setScale({scale, scale});
    mHelpBg.setPosition(panelPos);
    mHelpText.setScale({scale, scale});
    mHelpText.setPosition(panelPos +
                          sf::Vector2f{theme::Px(16.f), theme::Px(12.f) - hb.position.y} * scale);
    mHelpBg.setFillColor(theme::Alpha(theme::kPanel, 230));
    mHelpBg.setOutlineColor(theme::Alpha(theme::kBorder, 200));
    mHelpBg.setOutlineThickness(1.f);
}

void GameOverlay::Update(const GameSession& session, bool hasConflict, float dt)
{
    if (!mInitialized) return;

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
        const float barW = theme::Px(kTimerBarWPx);
        const float barX = mArea.position.x + (mArea.size.x - barW) / 2.f;
        const float barY = theme::Px(30.f);

        mConflictTimerBg.setPosition({barX, barY});
        mConflictTimerFill.setSize({barW * pct, theme::Px(kTimerBarHPx)});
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
        mConflictTimerLabel.setPosition({barX + barW + theme::Px(4.f), barY - theme::Px(1.f)});
    }

    // Game over: what happened this game, in a box in the middle. Paused: the same, in the
    // corner, so the traffic can still be read to plan the next moves
    mShowGameOver = session.state == GameState::GameOver;
    mShowStats = mShowGameOver || (mPaused && !mHelpVisible);
    if (!mShowStats) return;
    const auto& st = session.stats;
    const int secs = static_cast<int>(session.simSeconds);
    const auto line = [](const std::string& label, const std::string& value)
    { return label + std::string(label.size() < 20 ? 20 - label.size() : 1, ' ') + value + "\n"; };
    std::ostringstream time;
    time << secs / 3600 << ':' << std::setw(2) << std::setfill('0') << secs / 60 % 60 << ':'
         << std::setw(2) << secs % 60;
    const std::string best = !mShowGameOver ? ""
                             : mBestBeaten  ? "  NEW BEST"
                                            : "  (best " + std::to_string(mPreviousBest) + ")";
    mGameOverStats.setString(
        line("Score", std::to_string(session.score) + best) + "\n" +
        line("Landed", std::to_string(st.landed)) +
        line("Clean exits", std::to_string(st.cleanExits)) +
        line("Off clearance", std::to_string(st.offClearanceExits)) +
        line("Go-arounds", std::to_string(st.goArounds)) +
        line("Missed arrivals", std::to_string(st.missedArrivals)) +
        line("Hand-offs made", std::to_string(st.HandoffsMade())) +
        line("Missed hand-offs", std::to_string(st.missedTransfers)) +
        (st.wakeIncidents > 0 ? line("Wake incidents", std::to_string(st.wakeIncidents)) : "") +
        line("Separation lost", std::to_string(st.conflictStrikes)) +
        line("Time controlled", time.str()) +
        (st.FlightsLeft() > 0 ? line("Avg time in sector", MinSec(st.AverageSecondsInSector()))
                              : "") +
        (mShowGameOver ? "\nR  new game    Esc  menu" : ""));

    mGameOverText.setString(mShowGameOver ? "GAME OVER" : "THIS GAME");
    mGameOverText.setFillColor(mShowGameOver ? theme::kAlertText : theme::kWarning);
    mGameOverBg.setOutlineColor(theme::Alpha(mShowGameOver ? theme::kAlert : theme::kWarning, 180));
    const sf::FloatRect tb = mGameOverText.getLocalBounds();
    const sf::FloatRect sb = mGameOverStats.getLocalBounds();
    const float kPadPx = theme::Px(20.f);
    const float kGapPx = theme::Px(14.f);
    const sf::Vector2f box{std::max(tb.size.x, sb.size.x) + 2 * kPadPx,
                           tb.size.y + kGapPx + sb.size.y + 2 * kPadPx};
    const float margin = theme::Px(12.f);
    const sf::Vector2f boxPos =
        mShowGameOver ? mArea.position + (mArea.size - box) / 2.f
                      : mArea.position + mArea.size - box - sf::Vector2f{margin, margin};
    mGameOverBg.setSize(box);
    mGameOverBg.setPosition(boxPos);
    mGameOverText.setPosition(
        {boxPos.x + (box.x - tb.size.x) / 2.f - tb.position.x, boxPos.y + kPadPx - tb.position.y});
    mGameOverStats.setPosition({boxPos.x + kPadPx - sb.position.x,
                                boxPos.y + kPadPx + tb.size.y + kGapPx - sb.position.y});
    if (mShowGameOver) mHelpVisible = false;
}

void GameOverlay::ToggleHelp()
{
    mHelpVisible = !mHelpVisible;
}

void GameOverlay::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (!mInitialized) return;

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
        overlay.setSize(mArea.size);
        overlay.setPosition(mArea.position);
        overlay.setFillColor(theme::Alpha(sf::Color::Black, 170));
        target.draw(overlay, states);
    }
    if (mShowStats)
    {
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
