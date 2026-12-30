#pragma once
#include <SFML/Graphics.hpp>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Widgets.hpp"
#include "core/aircraft.hpp"
#include "core/airspace.hpp"

// The selected aircraft's clearance editor, in the sidebar. -/+ (held: repeats), the
// mouse wheel, a typed value, the keys and the heading drag all change a *pending*
// clearance, shown next to what the aircraft is doing now and drawn as its predicted
// path; SEND (or Enter) gives it as one command, CANCEL (or Esc) drops it. The panel
// changes nothing itself: it hands back the command ("FL 40 HDG 120 ILS 27"), which the
// caller carries out the same as a typed one.
class ClearancePanel : public sf::Drawable
{
   public:
    enum class Field
    {
        Heading,
        Speed,
        Level
    };

    // Show `aircraft` (every frame while one is selected) from `topLeft` down, `width` wide.
    // Another aircraft than last time drops the pending clearance.
    void Sync(const std::string& name, const Aircraft& aircraft, const Airspace& airspace,
              sf::Vector2f topLeft, float width);
    // Nothing selected: the strips of the traffic that is ours or coming (clicking one
    // gives "SELECT <squawk>"), and how to select one
    // `flags`: what needs doing about an aircraft ("CNF", "STCA", "WAKE", "HAND OFF",
    // "TO TOWER"); those strips come first, the worst at the top, then the new ones
    void SyncEmpty(sf::Vector2f topLeft, float width, const std::map<SquawkCode, Aircraft>& traffic,
                   const std::map<SquawkCode, std::string>& flags);
    // The panel's lower edge, for laying out what comes under it
    [[nodiscard]] float Bottom() const
    {
        return mBottom;
    }

    // The pending clearance
    void Step(Field field, int dir);  // one step up (+1) or down (-1)
    void SetHeading(float deg);       // the heading drag, a right-click
    void SetDirect(const std::string& fix);  // the same, ending on a fix
    void Edit(Field field);           // start typing a value for it, as clicking it does
    [[nodiscard]] bool HasPending() const;
    [[nodiscard]] std::optional<std::string> TakePending();  // as a command, and clear it
    void ClearPending();
    // `aircraft` as it would fly with the pending clearance, for the predicted path
    void Preview(Aircraft& aircraft, const Airspace& airspace) const;

    // A mouse or key event; gives a command to carry out now (SEND, HAND OFF).
    // `consumed`: it was meant for the panel (a click or the wheel over it, keys while a
    // value is being typed), so nothing else should act on it.
    std::optional<std::string> HandleEvent(const sf::Event& event, bool& consumed);
    void Update(float dt);  // a held -/+ repeats
    // Where a control is, for pointing at it: a field's row, or a button by its command
    // ("ILS 27", "DCT ALPHA") or "SEND"
    [[nodiscard]] std::optional<sf::FloatRect> RowBounds(Field field) const;
    [[nodiscard]] std::optional<sf::FloatRect> ButtonBounds(const std::string& command) const;
    // A value is being typed: the keys belong to the panel
    [[nodiscard]] bool IsEditing() const
    {
        return mEditing.has_value();
    }

   private:
    struct Pending
    {
        std::array<std::optional<float>, 3> value;  // heading, speed, level
        std::optional<std::string> route;           // "DCT ALPHA" or "ILS 27"
    };
    enum class Kind
    {
        Command,  // run `command` now
        Step,     // -/+ on `field`
        Edit,     // start typing `field`
        Route,    // pending DCT / ILS (`command`); again: drop it
        Send,
        Cancel,
        Select  // a strip: select the aircraft (`command` = its squawk)
    };
    struct Button
    {
        ui::Button look;
        Kind kind;
        Field field = Field::Heading;
        int dir = 0;
        std::string command;
    };

    std::string mName;
    Pending mPending;
    std::array<float, 3> mCleared{};  // what the aircraft has been given
    std::array<float, 3> mMin{};      // the type's limits
    std::array<float, 3> mMax{};

    std::vector<sf::Text> mTexts;
    std::vector<Button> mButtons;
    std::vector<std::pair<sf::FloatRect, Field>> mRows;  // for the wheel
    sf::FloatRect mBounds;
    float mBottom = 0.f;
    sf::Vector2f mMouse;

    std::optional<Field> mEditing;
    std::string mEditText;
    // A -/+ held down: which, and for how long
    std::optional<std::size_t> mHeld;
    float mHeldFor = 0.f;

    [[nodiscard]] float Value(Field field) const;      // pending, else cleared
    [[nodiscard]] std::string PendingCommand() const;  // "FL 40 HDG 120"
    void AddText(const std::string& text, sf::Vector2f pos, sf::Color color, unsigned px);
    // One line under the ILS buttons: would it join, is it too high; greys out runways it
    // is past. Moves y down.
    void AddIlsStatus(const Aircraft& aircraft, const Airspace& airspace, float x, float& y);
    void FinishEdit();
    [[nodiscard]] std::optional<std::string> Press(const Button& button);

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
