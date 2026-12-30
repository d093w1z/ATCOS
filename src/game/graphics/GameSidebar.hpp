#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>
#include <vector>

#include "Widgets.hpp"
#include "core/airspace.hpp"
#include "core/game_session.hpp"

// The column on the left of the game screen: how the game is going at the top, then
// pause / help / menu, then (laid out by the caller) the selected aircraft's clearances
// and the message log with the command line. The scope gets the rest of the window, so
// nothing covers the traffic.
class GameSidebar : public sf::Drawable
{
   public:
    enum class Action
    {
        Pause,  // or resume
        Help,
        Menu,  // the settings page, with the way out of the game
        Slower,
        Faster
    };
    struct Status
    {
        std::string airport;
        const GameSession* session = nullptr;
        float timeScale = 1.f;
        bool fixedSpeed = false;  // live traffic: real time only
        int aircraft = 0;
        int arrivals = 0;
        bool paused = false;
        bool settingsOpen = false;
        Wind wind;
        std::string runways;  // in use, e.g. "27L 27R"
    };

    GameSidebar();
    // How wide the sidebar is in a window of this size
    [[nodiscard]] static float WidthFor(sf::Vector2f windowSize);
    void Layout(sf::Vector2f windowSize);
    void Update(const Status& status);
    [[nodiscard]] sf::FloatRect Bounds() const
    {
        return mBackground.getGlobalBounds();
    }
    // Where the caller's content (the clearance panel) starts
    [[nodiscard]] float ContentTop() const
    {
        return mContentTop;
    }
    // A click on a button gives its action; `consumed`: the event was on the sidebar
    std::optional<Action> HandleEvent(const sf::Event& event, bool& consumed);

   private:
    sf::RectangleShape mBackground;
    sf::RectangleShape mEdge;     // line between the sidebar and the scope
    sf::RectangleShape mDivider;  // under the buttons
    std::vector<sf::Text> mTexts;
    std::vector<sf::RectangleShape> mPips;  // strikes
    std::vector<std::pair<ui::Button, Action>> mButtons;
    float mWidth = 0.f;
    float mContentTop = 0.f;
    sf::Vector2f mMouse;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
