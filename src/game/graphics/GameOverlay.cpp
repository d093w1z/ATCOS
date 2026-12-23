#include "GameOverlay.hpp"

#include <sstream>

static const char* kHelpContent =
    "  HOW TO PLAY\n"
    "  ----------------------------------------\n"
    "\n"
    "  Click aircraft       Select\n"
    "  Drag from aircraft   Set heading\n"
    "  Right-click          Point to heading\n"
    "  Left/Right (hold)    Turn\n"
    "  Up/Down (hold)       Adjust speed\n"
    "\n"
    "  TYPE COMMANDS + Enter:\n"
    "    1234 HDG 270    set heading\n"
    "    1234 SPD 220    set speed (knots)\n"
    "    1234 FL 090     set altitude (FL)\n"
    "    1234 DCT ALPHA  fly direct to fix\n"
    "    1234 ILS 27     cleared ILS approach\n"
    "    1234 HND        hand off at boundary\n"
    "  Escape clears the command line\n"
    "\n"
    "  SEPARATION STANDARDS:\n"
    "    Horizontal:  3 nm  (45 px)\n"
    "    Vertical:    1000 ft (10 FL)\n"
    "  5 sec violation = 1 strike\n"
    "  3 strikes = GAME OVER\n"
    "\n"
    "  F1: Toggle help   R: Restart (game over)";

static constexpr float kTimerBarW = 120.f;
static constexpr float kTimerBarH = 8.f;

GameOverlay::GameOverlay()
    : mScoreText(mFont),
      mStrikeText(mFont),
      mAlertText(mFont),
      mGameOverText(mFont),
      mHelpText(mFont),
      mConflictTimerLabel(mFont)
{
}

void GameOverlay::Initialize(sf::Vector2f windowSize)
{
    mWindowSize = windowSize;

    if (!mFont.openFromFile("assets/DejaVuSansMono-Bold.ttf"))
        throw std::runtime_error("Failed to load font for GameOverlay");

    // Top status bar background
    mTopBar.setSize({windowSize.x, 28.f});
    mTopBar.setFillColor(sf::Color{10, 14, 20, 210});
    mTopBar.setPosition({0.f, 0.f});

    // Score — top left
    mScoreText.setFont(mFont);
    mScoreText.setCharacterSize(13);
    mScoreText.setFillColor(sf::Color{0, 210, 120});
    mScoreText.setPosition({8.f, 6.f});

    // Strikes — top right
    mStrikeText.setFont(mFont);
    mStrikeText.setCharacterSize(13);
    mStrikeText.setFillColor(sf::Color{0, 210, 120});

    // Conflict alert — top centre
    mAlertText.setFont(mFont);
    mAlertText.setCharacterSize(13);
    mAlertText.setFillColor(sf::Color{255, 70, 70});
    mAlertText.setString("!! SEPARATION VIOLATION !!");
    {
        sf::FloatRect ar = mAlertText.getLocalBounds();
        mAlertText.setPosition({(windowSize.x - ar.size.x) / 2.f, 7.f});
    }

    // Conflict timer bar — just below top bar when active
    mConflictTimerBg.setSize({kTimerBarW, kTimerBarH});
    mConflictTimerBg.setFillColor(sf::Color{40, 40, 40, 200});
    mConflictTimerBg.setOutlineColor(sf::Color{80, 80, 80});
    mConflictTimerBg.setOutlineThickness(0.5f);

    mConflictTimerFill.setSize({0.f, kTimerBarH});
    mConflictTimerFill.setFillColor(sf::Color{255, 70, 70, 200});

    mConflictTimerLabel.setFont(mFont);
    mConflictTimerLabel.setCharacterSize(10);
    mConflictTimerLabel.setFillColor(sf::Color{200, 200, 200, 180});

    // Game over text
    mGameOverText.setFont(mFont);
    mGameOverText.setCharacterSize(22);
    mGameOverText.setFillColor(sf::Color::White);

    // Help text
    mHelpText.setFont(mFont);
    mHelpText.setCharacterSize(13);
    mHelpText.setFillColor(sf::Color{200, 220, 200});
    mHelpText.setString(kHelpContent);

    sf::FloatRect hb = mHelpText.getLocalBounds();
    mHelpText.setPosition({(windowSize.x - hb.size.x) / 2.f,
                           (windowSize.y - hb.size.y) / 2.f - 10.f});

    mHelpBg.setSize({hb.size.x + 32.f, hb.size.y + 28.f});
    mHelpBg.setPosition({mHelpText.getPosition().x - 16.f,
                         mHelpText.getPosition().y - 12.f});
    mHelpBg.setFillColor(sf::Color{8, 12, 20, 230});
    mHelpBg.setOutlineColor(sf::Color{0, 130, 90, 200});
    mHelpBg.setOutlineThickness(1.f);

    mInitialized = true;
}

void GameOverlay::Update(const GameSession& session, bool hasConflict, float dt)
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
    {
        sf::FloatRect sr = mStrikeText.getLocalBounds();
        mStrikeText.setPosition({mWindowSize.x - sr.size.x - 10.f, 7.f});
    }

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
    if (hasConflict && session.conflictTimer > 0.f)
    {
        const float pct =
            std::min(session.conflictTimer / GameSession::ConflictStrikeThreshold, 1.f);
        const float barX = (mWindowSize.x - kTimerBarW) / 2.f;
        const float barY = 30.f;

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
        std::ostringstream ss;
        ss << "  GAME OVER\n\n  Score: " << session.score
           << "\n\n  Press R to restart";
        mGameOverText.setString(ss.str());
        sf::FloatRect gr = mGameOverText.getLocalBounds();
        mGameOverText.setPosition(
            {(mWindowSize.x - gr.size.x) / 2.f, mWindowSize.y / 2.f - 60.f});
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

    if (mAlertVisible) target.draw(mAlertText, states);
    if (mAlertVisible)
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
        target.draw(mGameOverText, states);
    }

    if (mHelpVisible)
    {
        target.draw(mHelpBg, states);
        target.draw(mHelpText, states);
    }
}
