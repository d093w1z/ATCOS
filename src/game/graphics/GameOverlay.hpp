#pragma once
#include <SFML/Graphics.hpp>

#include "core/airspace.hpp"
#include "core/game_session.hpp"

class GameOverlay : public sf::Drawable
{
   public:
    GameOverlay();
    // Lay out over `area`, the part of the window that shows the scope
    void Initialize(sf::FloatRect area);
    void Update(const GameSession& session, bool hasConflict, float dt);
    void ToggleHelp();
    // Fill the help with this game's fixes and runways
    void SetHelp(const Airspace& airspace);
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
    sf::Text mAlertText;
    sf::Text mGameOverText;   // title
    sf::Text mGameOverStats;  // what happened this game: at game over, and while paused
    sf::RectangleShape mGameOverBg;
    sf::Text mHelpText;
    sf::Text mConflictTimerLabel;
    sf::Text mPausedText;
    sf::RectangleShape mPausedBg;

    sf::RectangleShape mHelpBg;
    sf::RectangleShape mConflictTimerBg;  // grey track
    sf::RectangleShape mConflictTimerFill;// red fill bar

    sf::FloatRect mArea;  // the scope
    float mAlertFlashTimer = 0.f;
    bool mAlertVisible = false;
    bool mTimerVisible = false;
    bool mPaused = false;
    int mPreviousBest = 0;
    bool mBestBeaten = false;
    bool mShowGameOver = false;
    bool mShowStats = false;   // game over, or paused
    bool mHelpVisible = true;  // shown at game start
    bool mInitialized = false;

    void LayOutHelp();
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
