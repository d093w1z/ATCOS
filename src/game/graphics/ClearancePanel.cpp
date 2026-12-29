#include "ClearancePanel.hpp"

#include <SFML/Window/Event.hpp>
#include <cmath>
#include <cstdio>
#include <utility>

#include "Theme.hpp"
#include "UiFont.hpp"

namespace
{
constexpr float kWidthPx = 232.f;
constexpr float kPadPx = 8.f;
constexpr float kRowPx = 22.f;
constexpr float kButtonPx = 18.f;
constexpr float kStep = 10.f;  // -/+ and the wheel: 10°, 10 kt, 1000 ft
constexpr const char* kVerbs[] = {"HDG", "SPD", "FL"};

std::string Three(float value)
{
    char text[8];
    std::snprintf(text, sizeof text, "%03d", static_cast<int>(std::lround(value)));
    return text;
}
}  // namespace

ClearancePanel::ClearancePanel()
{
    mBackground.setFillColor(theme::kPanel);
    mBackground.setOutlineColor(theme::Alpha(theme::kBorder, 200));
    mBackground.setOutlineThickness(1.f);
}

void ClearancePanel::AddText(const std::string& text, sf::Vector2f pos, sf::Color color,
                             unsigned size)
{
    sf::Text t(UiFont(), text, theme::TextPx(size));
    t.setFillColor(color);
    t.setPosition(pos);
    mTexts.push_back(std::move(t));
}

float ClearancePanel::AddButton(const std::string& label, sf::Vector2f pos, float width,
                                Button button, bool highlight)
{
    const sf::Vector2f size{width, theme::Px(kButtonPx)};
    sf::RectangleShape box(size);
    box.setPosition(pos);
    button.bounds = {pos, size};
    mButtons.push_back(button);
    box.setOutlineColor(highlight ? theme::kSelected : theme::Alpha(theme::kBorder, 220));
    box.setOutlineThickness(1.f);
    mBoxes.push_back(box);

    sf::Text t(UiFont(), label, theme::TextPx(12));
    t.setFillColor(highlight ? theme::kSelected : theme::kText);
    const sf::FloatRect b = t.getLocalBounds();
    t.setPosition({pos.x + (size.x - b.size.x) / 2.f - b.position.x,
                   pos.y + (size.y - b.size.y) / 2.f - b.position.y});
    mTexts.push_back(std::move(t));
    return pos.x + width;
}

void ClearancePanel::Sync(const std::string& name, const Aircraft& aircraft,
                          const Airspace& airspace, sf::Vector2f windowSize, float bottom)
{
    if (name != mName) mEditing.reset();  // another aircraft: drop what was being typed
    mName = name;
    mVisible = true;
    mTexts.clear();
    mBoxes.clear();
    mButtons.clear();
    mRows.clear();

    // Lay out from the panel's top left, then move it all into place
    const float pad = theme::Px(kPadPx);
    const float width = theme::Px(kWidthPx);
    const float row = theme::Px(kRowPx);
    const sf::Vector2f origin{windowSize.x - width - theme::Px(6.f),
                              0.f};  // y set once the height is known
    float y = pad;

    // Who it is, what it has to do, and what it is doing now
    const FlightPlan& plan = aircraft.GetFlightPlan();
    const auto& perf = aircraft.GetPerf();
    AddText(name, {pad, y}, theme::kSelected, 13);
    AddText(std::string(perf.icaoCode) + " " + perf.wtcLabel, {pad + theme::Px(80.f), y + 1.f},
            theme::kTextMuted);
    y += row;
    std::string task = plan.IsArrival() ? "ARR  land on the ILS"
                                        : "EXIT " + plan.exitFix + " FL" + Three(plan.exitFL);
    std::string mode;
    std::string dctFix;
    if (aircraft.IsOnILS())
        mode = aircraft.GetApproachMode() == Aircraft::ApproachMode::OnGlideslope
                   ? "on glideslope"
                   : "ILS armed";
    else if (const auto& wp = aircraft.GetWaypoint())
    {
        for (const auto& fix : airspace.fixes)
            if (std::hypot(fix.x - wp->x, fix.y - wp->y) < 0.01f) dctFix = fix.name;
        mode = dctFix.empty() ? "inbound" : "DCT " + dctFix;  // arrivals head for the field
    }
    AddText(task, {pad, y}, theme::kText, 11);
    if (!mode.empty())
    {
        sf::Text probe(UiFont(), mode, theme::TextPx(11));
        AddText(mode, {width - pad - probe.getLocalBounds().size.x, y}, theme::kGood, 11);
    }
    y += row;

    // Heading, speed, level: now | - cleared +
    const float colNow = pad + theme::Px(36.f);
    const float colMinus = pad + theme::Px(96.f);
    const float colValue = colMinus + theme::Px(26.f);
    const float colPlus = colValue + theme::Px(58.f);
    AddText("now", {colNow, y}, theme::kTextMuted, 10);
    AddText("cleared", {colValue + theme::Px(4.f), y}, theme::kTextMuted, 10);
    y += theme::Px(16.f);

    mValues[0] = aircraft.GetTargetHeading();
    mValues[1] = aircraft.GetTargetSpeed();
    mValues[2] = static_cast<float>(aircraft.GetTargetFlightLevel());
    const float level = static_cast<float>(aircraft.GetFlightLevel());
    const std::string now[] = {
        Three(std::fmod(aircraft.GetHeading() + 359.5f, 360.f) + 0.5f),
        std::to_string(static_cast<int>(std::lround(aircraft.GetSpeed()))) + "kt",
        Three(level) + (mValues[2] > level ? " ^" : mValues[2] < level ? " v" : "")};
    for (int i = 0; i < 3; ++i)
    {
        const auto field = static_cast<Field>(i);
        mRows.push_back({{{0.f, y - theme::Px(2.f)}, {width, row}}, field});
        AddText(kVerbs[i], {pad, y + theme::Px(1.f)}, theme::kTextMuted);
        AddText(now[i], {colNow, y + theme::Px(1.f)}, theme::kText);
        AddButton("-", {colMinus, y}, theme::Px(22.f), {{}, StepCommand(field, -1), field});
        const bool editing = mEditing == field;
        std::string value = i == 0 ? Three(std::fmod(mValues[0] + 359.5f, 360.f) + 0.5f)
                                   : i == 1 ? std::to_string(static_cast<int>(mValues[1]))
                                            : Three(mValues[2]);
        AddButton(editing ? mEditText + "_" : value, {colValue, y}, theme::Px(52.f),
                  {{}, {}, field}, editing);
        AddButton("+", {colPlus, y}, theme::Px(22.f), {{}, StepCommand(field, 1), field});
        y += row;
    }

    // Buttons that flow and wrap after a label: fixes, runways, hand-off
    const auto buttonRow = [&](const std::string& label, const std::vector<std::string>& names,
                               const std::string& verb, const std::string& current)
    {
        AddText(label, {pad, y + theme::Px(1.f)}, theme::kTextMuted);
        float x = colNow;
        for (const auto& n : names)
        {
            sf::Text probe(UiFont(), n, theme::TextPx(12));
            const float w = probe.getLocalBounds().size.x + theme::Px(12.f);
            if (x + w > width - pad && x > colNow)
            {
                x = colNow;
                y += row;
            }
            x = AddButton(n, {x, y}, w, {{}, verb.empty() ? "HND" : verb + " " + n, {}},
                          n == current) +
                theme::Px(4.f);
        }
        y += row;
    };
    std::vector<std::string> fixes;
    for (const auto& fix : airspace.fixes) fixes.push_back(fix.name);
    if (!fixes.empty()) buttonRow("DCT", fixes, "DCT", dctFix);
    if (plan.IsArrival())
    {
        std::vector<std::string> runways;
        for (const auto& rwy : airspace.runways)
            if (rwy.active) runways.push_back(rwy.id);
        buttonRow("ILS", runways, "ILS", "");
    }
    else
    {
        buttonRow("", {"HAND OFF"}, "", "");
    }
    AddText("click a value to type, wheel steps", {pad, y}, theme::kTextMuted, 10);
    y += theme::Px(14.f) + pad;

    // Into place: bottom right, clear of the command line
    const sf::Vector2f offset{origin.x, windowSize.y - bottom - y - theme::Px(6.f)};
    mBackground.setPosition(offset);
    mBackground.setSize({width, y});
    for (auto& t : mTexts) t.move(offset);
    for (auto& b : mBoxes) b.move(offset);
    for (auto& b : mButtons) b.bounds.position += offset;
    for (auto& r : mRows) r.first.position += offset;
    // Hover was judged before the move: judge it again
    for (std::size_t i = 0; i < mButtons.size(); ++i)
        mBoxes[i].setFillColor(mButtons[i].bounds.contains(mMouse)
                                   ? theme::Alpha(theme::kSelected, 60)
                                   : theme::Alpha(theme::kPanel, 0));
}

void ClearancePanel::Hide()
{
    mVisible = false;
    mEditing.reset();
}

std::string ClearancePanel::StepCommand(Field field, int dir) const
{
    const int i = static_cast<int>(field);
    const float v = mValues[i];
    float next = dir > 0 ? std::floor(v / kStep) * kStep + kStep
                         : std::ceil(v / kStep) * kStep - kStep;
    if (field == Field::Heading) next = std::fmod(next + 360.f, 360.f);
    return std::string(kVerbs[i]) + " " + std::to_string(static_cast<int>(next));
}

std::optional<std::string> ClearancePanel::FinishEdit()
{
    const auto field = std::exchange(mEditing, std::nullopt);
    if (!field || mEditText.empty()) return std::nullopt;
    int value = std::stoi(mEditText);  // digits only, at most three
    if (*field == Field::Heading) value %= 360;
    return std::string(kVerbs[static_cast<int>(*field)]) + " " + std::to_string(value);
}

std::optional<std::string> ClearancePanel::HandleEvent(const sf::Event& event, bool& consumed)
{
    consumed = false;
    if (const auto* mm = event.getIf<sf::Event::MouseMoved>())
    {
        mMouse = sf::Vector2f(mm->position);
        return std::nullopt;
    }
    if (!mVisible) return std::nullopt;
    const sf::FloatRect panel = mBackground.getGlobalBounds();

    if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
    {
        const sf::Vector2f p(mb->position);
        if (!panel.contains(p))
        {
            mEditing.reset();  // clicking away drops what was being typed
            return std::nullopt;
        }
        consumed = true;
        if (mb->button != sf::Mouse::Button::Left) return std::nullopt;
        for (const auto& button : mButtons)
        {
            if (!button.bounds.contains(p)) continue;
            if (!button.command.empty())
            {
                mEditing.reset();
                return button.command;
            }
            if (button.field)
            {
                mEditing = button.field;
                mEditText.clear();
            }
            return std::nullopt;
        }
        return std::nullopt;
    }

    if (const auto* ws = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        const sf::Vector2f p(ws->position);
        if (!panel.contains(p)) return std::nullopt;
        consumed = true;
        if (ws->delta == 0.f) return std::nullopt;
        for (const auto& [bounds, field] : mRows)
            if (bounds.contains(p)) return StepCommand(field, ws->delta > 0.f ? 1 : -1);
        return std::nullopt;
    }

    if (!mEditing) return std::nullopt;
    using Key = sf::Keyboard::Key;
    if (const auto* kp = event.getIf<sf::Event::KeyPressed>())
    {
        // Function keys and the game speed still work while typing
        if ((kp->code >= Key::F1 && kp->code <= Key::F15) || kp->code == Key::PageUp ||
            kp->code == Key::PageDown)
            return std::nullopt;
        consumed = true;
        switch (kp->code)
        {
            case Key::Enter:
                return FinishEdit();
            case Key::Escape:
                mEditing.reset();
                break;
            case Key::Backspace:
                if (!mEditText.empty()) mEditText.pop_back();
                break;
            case Key::Tab:  // on to the next value
            {
                const auto next = static_cast<Field>((static_cast<int>(*mEditing) + 1) % 3);
                auto command = FinishEdit();
                mEditing = next;
                mEditText.clear();
                return command;
            }
            default:
                break;
        }
        return std::nullopt;
    }
    if (const auto* te = event.getIf<sf::Event::TextEntered>())
    {
        consumed = true;
        if (te->unicode >= '0' && te->unicode <= '9' && mEditText.size() < 3)
            mEditText += static_cast<char>(te->unicode);
    }
    return std::nullopt;
}

void ClearancePanel::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (!mVisible) return;
    target.draw(mBackground, states);
    for (const auto& b : mBoxes) target.draw(b, states);
    for (const auto& t : mTexts) target.draw(t, states);
}
