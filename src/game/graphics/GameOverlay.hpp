#pragma once
#include <SFML/Graphics.hpp>

#include "core/airspace.hpp"
#include "core/game_session.hpp"

class GameOverlay : public sf::Drawable
{
   public:
    GameOverlay();
    void Initialize(sf::Vector2f windowSize);
    void Update(const GameSession& session, bool hasConflict, float timeScale, float dt);
    void ToggleHelp();
    // Fill the help with this game's fixes and runways (and callsign use, if any)
    void SetHelp(const Airspace& airspace, bool callsigns);
    [[nodiscard]] bool IsHelpVisible() const
    {
        return mHelpVisible;
    }
    void SetPaused(bool paused)
    {
        mPaused = paused;
    }
    // For the game-over screen: the best score before this game, and whether it was beaten
    void SetBest(int previousBest, bool beaten)
    {
        mPreviousBest = previousBest;
        mBestBeaten = beaten;
    }

   private:
    sf::Text mScoreText;
    sf::Text mStrikeText;
    sf::Text mStatsText;  // landed / exits, after the score
    sf::Text mClockText;  // game clock and time scale, before the strikes
    sf::Text mAlertText;
    sf::Text mGameOverText;   // title
    sf::Text mGameOverStats;  // what happened this game
    sf::RectangleShape mGameOverBg;
    sf::Text mHelpText;
    sf::Text mConflictTimerLabel;
    sf::Text mPausedText;
    sf::RectangleShape mPausedBg;

    sf::RectangleShape mTopBar;           // dark header bar
    sf::RectangleShape mHelpBg;
    sf::RectangleShape mConflictTimerBg;  // grey track
    sf::RectangleShape mConflictTimerFill;// red fill bar

    sf::Vector2f mWindowSize;
    float mAlertFlashTimer = 0.f;
    bool mAlertVisible = false;
    bool mTimerVisible = false;
    bool mStatsFit = true;
    bool mPaused = false;
    int mPreviousBest = 0;
    bool mBestBeaten = false;
    bool mShowGameOver = false;
    bool mHelpVisible = true;  // shown at game start
    bool mInitialized = false;

    void LayOutHelp();
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
