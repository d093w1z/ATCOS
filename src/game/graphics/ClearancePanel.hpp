#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/aircraft.hpp"
#include "core/airspace.hpp"

// The selected aircraft's clearances, for the mouse: heading, speed and level with -/+
// buttons (the mouse wheel steps them too) and a value to click and type into, then
// direct-to, ILS and hand-off buttons. It changes nothing itself: it hands back the
// command ("FL 120") for the caller to carry out, the same as one typed.
class ClearancePanel : public sf::Drawable
{
   public:
    ClearancePanel();
    // Show `aircraft` (called every frame while one is selected) from `topLeft` down,
    // `width` wide
    void Sync(const std::string& name, const Aircraft& aircraft, const Airspace& airspace,
              sf::Vector2f topLeft, float width);
    // Nothing selected: say how to select one
    void SyncEmpty(sf::Vector2f topLeft, float width);
    // The panel's lower edge, for laying out what comes under it
    [[nodiscard]] float Bottom() const
    {
        return mBackground.getPosition().y + mBackground.getSize().y;
    }
    // A mouse or key event. `consumed`: it was meant for the panel (a click or the wheel
    // over it, keys while a value is being typed), so nothing else should act on it.
    std::optional<std::string> HandleEvent(const sf::Event& event, bool& consumed);
    // A value is being typed: the keys belong to the panel
    [[nodiscard]] bool IsEditing() const
    {
        return mEditing.has_value();
    }

   private:
    enum class Field
    {
        Heading,
        Speed,
        Level
    };
    struct Button
    {
        sf::FloatRect bounds;
        std::string command;         // run when clicked; empty: starts typing `field`
        std::optional<Field> field;  // the row it belongs to, for the wheel and typing
    };

    bool mVisible = false;
    sf::RectangleShape mBackground;
    std::vector<sf::Text> mTexts;
    std::vector<sf::RectangleShape> mBoxes;
    std::vector<Button> mButtons;                                // one per box, in order
    std::vector<std::pair<sf::FloatRect, Field>> mRows;  // heading, speed, level rows
    std::string mName;
    sf::Vector2f mMouse;

    std::optional<Field> mEditing;
    std::string mEditText;
    float mValues[3] = {};  // cleared heading, speed, level, for the -/+ steps

    void AddText(const std::string& text, sf::Vector2f pos, sf::Color color, unsigned size = 12);
    // A clickable box with `label` centred in it; returns its right edge
    float AddButton(const std::string& label, sf::Vector2f pos, float width, Button button,
                    bool highlight = false);
    [[nodiscard]] std::string StepCommand(Field field, int dir) const;
    [[nodiscard]] std::optional<std::string> FinishEdit();

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
