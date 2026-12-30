#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>
#include <vector>

#include "Widgets.hpp"
#include "config.hpp"

// The game's settings, in the sidebar where the clearance panel goes: game speed,
// traffic, mode and display. Each row steps its value with < and >. The values live in
// the start menu's settings, so they are saved with them.
class SettingsPanel : public sf::Drawable
{
   public:
    enum class Action
    {
        Changed,  // an option in the settings changed
        Slower,
        Faster,
        Close,
        Leave  // to the start menu
    };
    struct Game
    {
        std::string speed;        // "x15"; empty = fixed (live traffic)
        std::string currentMode;  // of this game, so a different choice says "next game"
    };

    void Sync(const Settings::_Menu& options, const Game& game, sf::Vector2f at, float width);
    // Clicks on the panel; `consumed`: the event was on it
    std::optional<Action> HandleEvent(const sf::Event& event, Settings::_Menu& options,
                                      bool& consumed);
    [[nodiscard]] float Bottom() const
    {
        return mBounds.position.y + mBounds.size.y;
    }

   private:
    struct Step
    {
        ui::Button button;
        int row;
        int dir;
    };
    sf::FloatRect mBounds;
    std::vector<sf::Text> mTexts;
    std::vector<Step> mSteps;
    std::vector<std::pair<ui::Button, Action>> mButtons;
    sf::Vector2f mMouse;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
