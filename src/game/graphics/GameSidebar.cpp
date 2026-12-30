#include "GameSidebar.hpp"

#include <SFML/Window/Event.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace
{
constexpr float kWidthPx = 272.f;
constexpr float kMaxShare = 0.42f;  // of the window width, so the scope keeps the most
constexpr float kPadPx = 12.f;

std::string Clock(float seconds)
{
    const int secs = static_cast<int>(seconds);
    std::ostringstream out;
    out << secs / 3600 << ':' << std::setw(2) << std::setfill('0') << secs / 60 % 60 << ':'
        << std::setw(2) << secs % 60;
    return out.str();
}

std::string Speed(float timeScale)
{
    std::ostringstream out;
    out << 'x' << timeScale;
    return out.str();
}
}  // namespace

GameSidebar::GameSidebar()
{
    mBackground.setFillColor(theme::kPanel);
    mEdge.setFillColor(theme::Alpha(theme::kBorder, 160));
    mDivider.setFillColor(theme::Alpha(theme::kBorder, 90));
}

float GameSidebar::WidthFor(sf::Vector2f windowSize)
{
    return std::round(std::min(theme::Px(kWidthPx), windowSize.x * kMaxShare));
}

void GameSidebar::Layout(sf::Vector2f windowSize)
{
    mWidth = WidthFor(windowSize);
    mBackground.setSize({mWidth, windowSize.y});
    mEdge.setSize({1.f, windowSize.y});
    mEdge.setPosition({mWidth - 1.f, 0.f});
}

void GameSidebar::Update(const Status& status)
{
    mTexts.clear();
    mPips.clear();
    mButtons.clear();
    if (!status.session) return;
    const GameSession& session = *status.session;
    const float pad = theme::Px(kPadPx);
    const float inner = mWidth - 2.f * pad;
    const float half = mWidth / 2.f;
    const auto text = [&](const std::string& s, sf::Vector2f pos, sf::Color color, unsigned px)
    {
        sf::Text t(UiFont(), s, theme::TextPx(px));
        t.setFillColor(color);
        t.setPosition(pos);
        mTexts.push_back(std::move(t));
        return mTexts.back().getLocalBounds();
    };
    // Monospaced: how many characters of this size fit in `width`
    const auto chars = [](float width, unsigned px)
    {
        const sf::Text probe(UiFont(), "M", theme::TextPx(px));
        return static_cast<std::size_t>(width / std::max(1.f, probe.getLocalBounds().size.x * 1.25f));
    };

    float y = theme::Px(10.f);
    // The airport, and the game mode on the right
    const bool endless = session.mode == GameMode::Endless;
    const std::string mode = endless ? "ENDLESS" : "CHALLENGE";
    text(ui::Fit(status.airport, chars(inner, 11) - mode.size() - 1), {pad, y}, theme::kTextMuted,
         11);
    const sf::Text probe(UiFont(), mode, theme::TextPx(11));
    text(mode, {mWidth - pad - probe.getLocalBounds().size.x, y}, theme::kTextMuted, 11);
    y += theme::Px(22.f);

    // Score, and the strikes as three boxes that fill red (Endless: incidents so far)
    text("SCORE", {pad, y}, theme::kTextMuted, 10);
    text(endless ? "INCIDENTS" : "STRIKES", {half, y}, theme::kTextMuted, 10);
    y += theme::Px(14.f);
    text(std::to_string(session.score), {pad, y}, theme::kGood, 26);
    const int incidents = session.stats.conflictStrikes + session.stats.missedArrivals;
    if (endless)
        text(std::to_string(incidents), {half, y}, incidents ? theme::kAlert : theme::kTextMuted,
             26);
    const float pip = theme::Px(16.f);
    for (int i = 0; i < GameSession::MaxStrikes && !endless; ++i)
    {
        sf::RectangleShape box({pip, pip});
        box.setPosition({half + static_cast<float>(i) * (pip + theme::Px(6.f)), y + theme::Px(8.f)});
        const bool struck = i < session.strikes;
        box.setFillColor(struck ? theme::kAlert : theme::Alpha(theme::kPanel, 0));
        box.setOutlineColor(struck ? theme::kAlert : theme::Alpha(theme::kGood, 180));
        box.setOutlineThickness(1.f);
        mPips.push_back(box);
    }
    y += theme::Px(40.f);

    // Game clock, and its speed with buttons to change it
    text(Clock(session.simSeconds), {pad, y + theme::Px(2.f)}, theme::kText, 14);
    const float button = theme::Px(24.f);
    const float buttonH = theme::Px(22.f);
    if (status.fixedSpeed)
    {
        text("x1 live", {half, y + theme::Px(3.f)}, theme::kTextMuted, 13);
    }
    else
    {
        text(Speed(status.timeScale), {half, y + theme::Px(3.f)}, theme::kText, 13);
        const float right = mWidth - pad;
        const auto add = [&](float x, const char* label, Action action)
        {
            ui::Button b{sf::FloatRect({x, y}, {button, buttonH}), label};
            mButtons.emplace_back(b, action);
        };
        add(right - 2.f * button - theme::Px(4.f), "-", Action::Slower);
        add(right - button, "+", Action::Faster);
    }
    y += theme::Px(32.f);

    // Traffic now, and what has been handled
    const auto& st = session.stats;
    text(std::to_string(status.aircraft) + " aircraft  " + std::to_string(status.arrivals) +
             " inbound",
         {pad, y}, theme::kTextMuted, 11);
    y += theme::Px(16.f);
    text(std::to_string(st.landed) + " landed  " +
             std::to_string(st.cleanExits + st.offClearanceExits) + " exited",
         {pad, y}, theme::kTextMuted, 11);
    y += theme::Px(16.f);
    // The wind, and the runway it puts in use
    char wind[48];
    std::snprintf(wind, sizeof wind, "WIND %03d/%dkt  RWY ",
                  static_cast<int>(std::lround(status.wind.fromDeg)) % 360,
                  static_cast<int>(std::lround(status.wind.kt)));
    const std::string windLine = wind + status.runways;
    sf::Text line(UiFont(), windLine, theme::TextPx(11));
    line.setFillColor(theme::kText);
    line.setPosition({pad, y});
    mTexts.push_back(std::move(line));
    y += theme::Px(26.f);

    // Pause, help, menu
    const float gap = theme::Px(6.f);
    const float w = (inner - 2.f * gap) / 3.f;
    const float h = theme::Px(26.f);
    const std::pair<const char*, Action> row[] = {
        {status.paused ? "RESUME" : "PAUSE", Action::Pause},
        {"HELP", Action::Help},
        {"MENU", Action::Menu}};
    for (int i = 0; i < 3; ++i)
    {
        ui::Button b{sf::FloatRect({pad + static_cast<float>(i) * (w + gap), y}, {w, h}),
                     row[i].first};
        b.active = (row[i].second == Action::Pause && status.paused) ||
                   (row[i].second == Action::Menu && status.settingsOpen);
        mButtons.emplace_back(b, row[i].second);
    }
    y += h + theme::Px(12.f);

    mDivider.setSize({inner, 1.f});
    mDivider.setPosition({pad, y});
    mContentTop = y + theme::Px(10.f);
}

std::optional<GameSidebar::Action> GameSidebar::HandleEvent(const sf::Event& event, bool& consumed)
{
    consumed = false;
    if (const auto* mm = event.getIf<sf::Event::MouseMoved>())
    {
        mMouse = sf::Vector2f(mm->position);
        return std::nullopt;
    }
    if (const auto* ws = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        consumed = Bounds().contains(sf::Vector2f(ws->position));
        return std::nullopt;
    }
    const auto* mb = event.getIf<sf::Event::MouseButtonPressed>();
    if (!mb || !Bounds().contains(sf::Vector2f(mb->position))) return std::nullopt;
    consumed = true;
    if (mb->button != sf::Mouse::Button::Left) return std::nullopt;
    for (const auto& [button, action] : mButtons)
        if (button.bounds.contains(sf::Vector2f(mb->position))) return action;
    return std::nullopt;
}

void GameSidebar::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    target.draw(mEdge, states);
    for (const auto& t : mTexts) target.draw(t, states);
    for (const auto& p : mPips) target.draw(p, states);
    for (const auto& [button, action] : mButtons)
        ui::DrawButton(target, states, button, mMouse, button.label.size() == 1 ? 14 : 12);
    target.draw(mDivider, states);
}
