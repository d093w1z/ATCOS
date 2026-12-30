#include "SettingsPanel.hpp"

#include <SFML/Window/Event.hpp>
#include <algorithm>
#include <array>

namespace
{
constexpr float kPadPx = 12.f;
constexpr int kSpeedRow = -1;

struct Option
{
    const char* label;
    std::string Settings::_Menu::*value;
    std::vector<std::string> values;
};

const std::array<Option, 9>& Options()
{
    static const std::array<Option, 9> options{
        {{"Traffic", &Settings::_Menu::Traffic, {"Light", "Normal", "Busy"}},
         {"Mode", &Settings::_Menu::Mode, {"Endless", "Challenge"}},
         {"Realism", &Settings::_Menu::Realism, {"Standard", "Realistic"}},
         {"Trails", &Settings::_Menu::Trails, {"Off", "Short", "Long"}},
         {"Speed vectors", &Settings::_Menu::Vectors, {"Off", "1 min", "2 min", "3 min"}},
         {"Range rings", &Settings::_Menu::Rings, {"On", "Off"}},
         {"Map", &Settings::_Menu::Map, {"Dim", "Normal", "Bright"}},
         {"Labels", &Settings::_Menu::Labels, {"Small", "Medium", "Large"}},
         {"Sound", &Settings::_Menu::Sound, {"Off", "Low", "Medium", "High"}}}};
    return options;
}

// The next (dir +1) or previous (-1) value, wrapping round; an unknown one starts the list
std::string Cycle(const std::vector<std::string>& values, const std::string& current, int dir)
{
    const auto it = std::find(values.begin(), values.end(), current);
    if (it == values.end()) return values.front();
    const auto n = static_cast<long>(values.size());
    return values[static_cast<std::size_t>((it - values.begin() + dir + n) % n)];
}
}  // namespace

void SettingsPanel::Sync(const Settings::_Menu& options, const Game& game, sf::Vector2f at,
                         float width)
{
    using theme::Px;
    mTexts.clear();
    mSteps.clear();
    mButtons.clear();
    const float pad = Px(kPadPx);
    const float right = at.x + width - pad;
    const float arrow = Px(22.f);
    const float arrowH = Px(20.f);
    const float valueW = Px(84.f);
    const float rowH = Px(26.f);
    const auto text = [&](const std::string& s, sf::Vector2f pos, sf::Color color, unsigned px)
    {
        sf::Text t(UiFont(), s, theme::TextPx(px));
        t.setFillColor(color);
        t.setPosition(pos);
        mTexts.push_back(std::move(t));
        return mTexts.back().getLocalBounds();
    };

    float y = at.y;
    text("SETTINGS", {at.x + pad, y}, theme::kTextMuted, 10);
    y += Px(18.f);
    // One row: its label on the left, then < value > on the right
    const auto row = [&](const char* label, const std::string& value, int index, bool steps)
    {
        text(label, {at.x + pad, y + Px(3.f)}, theme::kText, 12);
        const float valueX = right - arrow - valueW;
        const sf::FloatRect vb = text(value, {}, steps ? theme::kText : theme::kTextMuted, 12);
        mTexts.back().setPosition(
            {valueX + (valueW - vb.size.x) / 2.f - vb.position.x, y + Px(3.f)});
        if (steps)
        {
            mSteps.push_back({{sf::FloatRect({valueX - arrow, y}, {arrow, arrowH}), "<"}, index, -1});
            mSteps.push_back({{sf::FloatRect({right - arrow, y}, {arrow, arrowH}), ">"}, index, 1});
        }
        y += rowH;
    };

    row("Game speed", game.speed.empty() ? "x1 live" : game.speed, kSpeedRow,
        !game.speed.empty());
    for (std::size_t i = 0; i < Options().size(); ++i)
    {
        const Option& option = Options()[i];
        row(option.label, options.*option.value, static_cast<int>(i), true);
        if (option.value == &Settings::_Menu::Mode && options.Mode != game.currentMode)
        {
            text("from the next game", {right - arrow - valueW, y - Px(6.f)}, theme::kWarning, 10);
            y += Px(10.f);
        }
    }

    // Back to the game, or out of it
    y += Px(6.f);
    const float gap = Px(6.f);
    const float w = (width - 2.f * pad - gap) / 2.f;
    const float h = Px(26.f);
    mButtons.emplace_back(ui::Button{sf::FloatRect({at.x + pad, y}, {w, h}), "RESUME"},
                          Action::Close);
    mButtons.emplace_back(ui::Button{sf::FloatRect({at.x + pad + w + gap, y}, {w, h}), "LEAVE GAME"},
                          Action::Leave);
    y += h;
    mBounds = {at, {width, y - at.y}};
}

std::optional<SettingsPanel::Action> SettingsPanel::HandleEvent(const sf::Event& event,
                                                                Settings::_Menu& options,
                                                                bool& consumed)
{
    consumed = false;
    if (const auto* mm = event.getIf<sf::Event::MouseMoved>())
    {
        mMouse = sf::Vector2f(mm->position);
        return std::nullopt;
    }
    const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
    if (!mb || !mBounds.contains(sf::Vector2f(mb->position))) return std::nullopt;
    consumed = true;
    if (mb->button != sf::Mouse::Button::Left) return std::nullopt;
    const sf::Vector2f p(mb->position);
    for (const auto& [button, action] : mButtons)
        if (button.bounds.contains(p)) return action;
    for (const Step& step : mSteps)
    {
        if (!step.button.bounds.contains(p)) continue;
        if (step.row == kSpeedRow) return step.dir > 0 ? Action::Faster : Action::Slower;
        const Option& option = Options()[static_cast<std::size_t>(step.row)];
        options.*option.value = Cycle(option.values, options.*option.value, step.dir);
        return Action::Changed;
    }
    return std::nullopt;
}

void SettingsPanel::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    for (const auto& t : mTexts) target.draw(t, states);
    for (const Step& step : mSteps) ui::DrawButton(target, states, step.button, mMouse, 13);
    for (const auto& [button, action] : mButtons) ui::DrawButton(target, states, button, mMouse);
}
