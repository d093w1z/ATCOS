#pragma once
#include <SFML/Graphics.hpp>

#include "core/game_session.hpp"

class GameOverlay : public sf::Drawable
{
   public:
    GameOverlay();
    void Initialize(sf::Vector2f windowSize);
    void Update(const GameSession& session, bool hasConflict, float dt);
    void ToggleHelp();

   private:
    sf::Font mFont;  // must precede all sf::Text members (construction order)
    sf::Text mScoreText;
    sf::Text mStrikeText;
    sf::Text mAlertText;
    sf::Text mGameOverText;
    sf::Text mHelpText;
    sf::Text mConflictTimerLabel;

    sf::RectangleShape mTopBar;           // dark header bar
    sf::RectangleShape mHelpBg;
    sf::RectangleShape mConflictTimerBg;  // grey track
    sf::RectangleShape mConflictTimerFill;// red fill bar

    sf::Vector2f mWindowSize;
    float mAlertFlashTimer = 0.f;
    bool mAlertVisible = false;
    bool mShowGameOver = false;
    bool mHelpVisible = true;  // shown at game start
    bool mInitialized = false;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
