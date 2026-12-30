#include "StartMenu.hpp"
#include "Theme.hpp"
#include "UiFont.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>

namespace
{
using Item = StartMenu::Item;
constexpr std::array kItems{
    Item::Continue,       Item::Play,          Item::Tutorial,  Item::PlayAirport,
    Item::WatchRecording, Item::PlayRecording, Item::WatchLive, Item::PlayLive,
    Item::GameSpeed,      Item::Mode,          Item::Quit};
constexpr std::array kSpeeds{1.f, 2.f, 5.f, 10.f, 15.f, 20.f, 30.f};
constexpr std::size_t kIcaoLength = 4;

const char* Label(Item item)
{
    switch (item)
    {
        case Item::Continue:
            return "Continue";
        case Item::Play: return "Play";
        case Item::Tutorial:
            return "Tutorial";
        case Item::PlayAirport: return "Play at airport";
        case Item::WatchRecording: return "Watch recording";
        case Item::PlayRecording: return "Play recording";
        case Item::WatchLive: return "Watch live";
        case Item::PlayLive: return "Play live traffic";
        case Item::GameSpeed: return "Game speed";
        case Item::Mode:
            return "Mode";
        case Item::Quit: return "Quit";
    }
    return "";
}

std::string Description(Item item, const std::string& liveCentre)
{
    switch (item)
    {
        case Item::Continue:
            return "The game you left, where you left it";
        case Item::Play: return "Generated traffic at the built-in airport";
        case Item::Tutorial:
            return "Land your first arrival, one step at a time";
        case Item::PlayAirport:
            return "Type an ICAO code to change it: a real airport's runways";
        case Item::WatchRecording: return "Real traffic, recorded, replayed in a loop";
        case Item::PlayRecording: return "A game with the recorded aircraft";
        case Item::WatchLive: return "Real aircraft near " + liveCentre + " now, from ADS-B";
        case Item::PlayLive: return "A game with the aircraft near " + liveCentre + " now";
        case Item::GameSpeed: return "Simulated seconds per second in Play (1 = real time)";
        case Item::Mode:
            return "Endless: mistakes cost points. Challenge: 3 strikes, game over";
        case Item::Quit: return "";
    }
    return "";
}

// Items with a list to step through: drawn with < > around the value
bool HasList(Item item)
{
    return item == Item::WatchRecording || item == Item::PlayRecording || item == Item::WatchLive ||
           item == Item::PlayLive || item == Item::GameSpeed || item == Item::Mode;
}

// The next (dir +1) or previous (-1) entry after `current`, wrapping round
template <typename T>
T Cycle(const std::vector<T>& list, const T& current, int dir)
{
    if (list.empty()) return current;
    auto it = std::find(list.begin(), list.end(), current);
    const auto n = static_cast<long>(list.size());
    const long i = it == list.end() ? 0 : (it - list.begin() + dir + n) % n;
    return list[static_cast<std::size_t>(i)];
}

sf::Text MakeText(const std::string& s, unsigned px, sf::Color color, sf::Vector2f pos)
{
    sf::Text t(UiFont(), sf::String::fromUtf8(s.begin(), s.end()), theme::TextPx(px));
    t.setFillColor(color);
    t.setPosition(pos);
    return t;
}
}  // namespace

StartMenu::StartMenu(Settings::_Menu state, Options options, sf::Vector2u windowSize)
    : mState(std::move(state)), mOptions(std::move(options))
{
    mState.Item = std::clamp(mState.Item, 0, static_cast<int>(kItems.size()) - 1);
    // A saved game is what you most likely want; without one, start on Play
    if (mOptions.savedGame) mState.Item = 0;
    if (!mOptions.savedGame && Current() == Item::Continue) mState.Item = 1;
    if (mState.Mode != "Challenge") mState.Mode = "Endless";
    auto& recs = mOptions.recordings;
    if (std::find(recs.begin(), recs.end(), mState.Recording) == recs.end())
        mState.Recording = recs.empty() ? "" : recs.front();
    if (!mState.Airport.empty()) mAirportName = mOptions.airportName(mState.Airport);
    Resize(windowSize);
}

void StartMenu::Resize(sf::Vector2u windowSize)
{
    mWindowSize = sf::Vector2f(windowSize);
    Layout();
}

void StartMenu::ShowError(const std::string& message)
{
    mError = message;
    Layout();
}

Item StartMenu::Current() const
{
    return kItems[static_cast<std::size_t>(mState.Item)];
}

void StartMenu::Step(int rows)
{
    const int n = static_cast<int>(kItems.size());
    mState.Item = (mState.Item + rows + n) % n;
}

void StartMenu::Change(int dir)
{
    switch (Current())
    {
        case Item::WatchRecording:
        case Item::PlayRecording:
            mState.Recording = Cycle(mOptions.recordings, mState.Recording, dir);
            break;
        case Item::WatchLive:
        case Item::PlayLive:
            mState.Provider = Cycle(mOptions.providers, mState.Provider, dir);
            break;
        case Item::GameSpeed:
        {
            // The next listed speed up or down from the current one (which may be unlisted)
            float next = mState.TimeScale;
            if (dir > 0)
            {
                auto it = std::upper_bound(kSpeeds.begin(), kSpeeds.end(), mState.TimeScale);
                if (it != kSpeeds.end()) next = *it;
            }
            else
            {
                auto it = std::lower_bound(kSpeeds.begin(), kSpeeds.end(), mState.TimeScale);
                if (it != kSpeeds.begin()) next = *(it - 1);
            }
            mState.TimeScale = next;
            break;
        }
        case Item::Mode:
            mState.Mode = mState.Mode == "Challenge" ? "Endless" : "Challenge";
            break;
        default: break;
    }
}

std::string StartMenu::Value(Item item) const
{
    std::string v;
    switch (item)
    {
        case Item::Continue:
            return mOptions.savedGame.value_or("no saved game");
        case Item::Play:
            return "ATCOS aerodrome";
        case Item::Tutorial:
            return "about 2 minutes";
        case Item::PlayAirport:
        {
            v = mState.Airport;
            if (Current() == item && mState.Airport.size() < kIcaoLength) v += "_";
            if (mState.Airport.empty()) return v.empty() ? "type an ICAO code" : v + "  type an ICAO code";
            // Not found is only worth saying once the code is complete
            if (!mAirportName && mState.Airport.size() < kIcaoLength) return v;
            // As much of the name as fits in the value column (monospace: ~0.6 em a char)
            const float column =
                std::min(mWindowSize.x - theme::Px(32.f), theme::Px(640.f)) * 0.55f;
            const auto fits = static_cast<std::size_t>(column / (theme::Px(14.f) * 0.6f));
            const std::size_t maxName = std::max<std::size_t>(fits, v.size() + 10) - v.size() - 3;
            std::string name = mAirportName ? *mAirportName : "not found";
            if (name.size() > maxName) name = name.substr(0, maxName - 1) + "\u2026";
            return v + "  " + name;
        }
        case Item::WatchRecording:
        case Item::PlayRecording:
            v = mState.Recording.empty() ? "no recordings"
                                         : std::filesystem::path(mState.Recording).stem().string();
            break;
        case Item::WatchLive:
        case Item::PlayLive: v = mState.Provider; break;
        case Item::GameSpeed:
        {
            v = std::to_string(static_cast<int>(mState.TimeScale)) + "x";
            break;
        }
        case Item::Mode:
            v = mState.Mode;
            break;
        case Item::Quit: return "";
    }
    return v;
}

std::optional<Item> StartMenu::HandleEvent(const sf::Event& event, const sf::RenderWindow& window)
{
    std::optional<Item> started;
    const auto start = [&]
    {
        const Item item = Current();
        if (item == Item::GameSpeed || item == Item::Mode) return Change(1);
        if (item == Item::Continue && !mOptions.savedGame)
            mError = "No saved game yet: games save as you play";
        else if (item == Item::PlayAirport && !mAirportName)
            mError = "Type the ICAO code of an airport, e.g. EGLL or KJFK";
        else if ((item == Item::WatchRecording || item == Item::PlayRecording) &&
                 mState.Recording.empty())
            mError = "No recordings: add one to assets/replays or recordings";
        else
            started = item;
    };

    if (const auto* key = event.getIf<sf::Event::KeyPressed>())
    {
        mError.clear();
        switch (key->code)
        {
            case sf::Keyboard::Key::Up: Step(-1); break;
            case sf::Keyboard::Key::Down:
            case sf::Keyboard::Key::Tab: Step(key->shift ? -1 : 1); break;
            case sf::Keyboard::Key::Left: Change(-1); break;
            case sf::Keyboard::Key::Right: Change(1); break;
            case sf::Keyboard::Key::Enter: start(); break;
            case sf::Keyboard::Key::Escape: started = Item::Quit; break;
            default: break;
        }
    }
    else if (const auto* text = event.getIf<sf::Event::TextEntered>();
             text && Current() == Item::PlayAirport)
    {
        // Letters and digits type the airport code, Backspace deletes
        const char32_t c = text->unicode;
        std::string& icao = mState.Airport;
        if (c == '\b' && !icao.empty())
            icao.pop_back();
        else if (c < 128 && std::isalnum(static_cast<int>(c)))
        {
            // Typing over a complete code starts a new one
            if (icao.size() >= kIcaoLength) icao.clear();
            icao += static_cast<char>(std::toupper(static_cast<int>(c)));
        }
        else
            return std::nullopt;
        mAirportName = icao.empty() ? std::nullopt : mOptions.airportName(icao);
    }
    else if (const auto* moved = event.getIf<sf::Event::MouseMoved>())
    {
        const sf::Vector2f p = window.mapPixelToCoords(moved->position);
        mMouse = p;
        for (std::size_t i = 0; i < mRowBounds.size(); ++i)
            if (mRowBounds[i].contains(p)) mState.Item = static_cast<int>(i);
    }
    else if (const auto* click = event.getIf<sf::Event::MouseButtonPressed>();
             click && click->button == sf::Mouse::Button::Left)
    {
        const sf::Vector2f p = window.mapPixelToCoords(click->position);
        for (std::size_t i = 0; i < mRowBounds.size(); ++i)
        {
            if (!mRowBounds[i].contains(p)) continue;
            mError.clear();
            mState.Item = static_cast<int>(i);
            // On a list's value: its left half (the <) steps back, its right half forward
            // The airport code is a text field: clicking it only chooses the row to type in
            const sf::FloatRect value = mValueBounds[i];
            const bool onValue = p.x >= value.position.x;
            if (HasList(Current()) && onValue)
                Change(p.x < value.getCenter().x ? -1 : 1);
            else if (!(Current() == Item::PlayAirport && onValue))
                start();
        }
    }
    else
        return std::nullopt;
    Layout();
    return started;
}

void StartMenu::Layout()
{
    using theme::Px;
    mTexts.clear();
    mButtons.clear();
    mRowBounds.clear();
    mValueBounds.clear();

    // Rows shrink (to a point) to fit a small window; gaps before Settings and Quit
    const bool compact = mWindowSize.y < Px(520.f);
    const unsigned titlePx = compact ? 30 : 44;
    const float top = Px(compact ? 12.f : 40.f);
    const float headerH = Px(static_cast<float>(titlePx) * 1.3f + 26.f);
    const float footerH = Px(64.f);
    const float rows = static_cast<float>(kItems.size()) + 1.5f;
    const float rowH =
        std::clamp((mWindowSize.y - top - headerH - footerH) / rows, Px(21.f), Px(32.f));
    const float width = std::min(mWindowSize.x - Px(32.f), Px(640.f));
    const float left = (mWindowSize.x - width) / 2.f;
    const float valueX = left + width * 0.45f;

    // Centred vertically when the window has room to spare
    const float content = headerH + rows * rowH + footerH;
    float y = std::max(top, (mWindowSize.y - content) / 2.f);
    mTexts.push_back(MakeText("ATCOS", titlePx, theme::kGood, {left, y}));
    y += Px(static_cast<float>(titlePx) * 1.3f);
    mTexts.push_back(
        MakeText("Air traffic control on a radar scope", 14, theme::kTextMuted, {left, y}));
    y += Px(26.f);

    for (const Item item : kItems)
    {
        if (item == Item::GameSpeed)
        {
            mTexts.push_back(MakeText("SETTINGS", 11, theme::kMapLabel,
                                      {left + Px(10.f), y + rowH * 0.6f - Px(11.f)}));
            y += rowH;
        }
        if (item == Item::Quit) y += rowH * 0.5f;
        const bool current = item == Current();
        const float textY = y + (rowH - Px(16.f)) / 2.f - Px(2.f);
        const bool unavailable = item == Item::Continue && !mOptions.savedGame;
        mTexts.push_back(MakeText(Label(item), 16,
                                  current       ? theme::kSelected
                                  : unavailable ? theme::kTextMuted
                                                : theme::kText,
                                  {left + Px(10.f), textY}));
        // The value column: < value > for lists
        const float arrow = Px(24.f);
        const float arrowH = rowH - Px(10.f);
        const sf::FloatRect column({valueX, y + Px(3.f)},
                                   {left + width - Px(6.f) - valueX, arrowH});
        mTexts.push_back(MakeText(Value(item), 14, current ? theme::kText : theme::kTextMuted,
                                  {valueX + arrow + Px(10.f), textY + Px(1.f)}));
        mValueBounds.push_back(column);
        const sf::FloatRect row({left, y}, {width, rowH - Px(4.f)});
        mButtons.push_back({row, "", current});
        if (HasList(item))
        {
            mButtons.push_back({{column.position, {arrow, arrowH}}, "<"});
            mButtons.push_back(
                {{{column.position.x + column.size.x - arrow, column.position.y}, {arrow, arrowH}},
                 ">"});
        }
        if (current)
        {
            mHighlight.setPosition(row.position);
            mHighlight.setSize(row.size);
        }
        mRowBounds.emplace_back(sf::Vector2f{left, y}, sf::Vector2f{width, rowH});
        y += rowH;
    }
    mHighlight.setFillColor(theme::Alpha(theme::kSelected, 28));

    y += Px(8.f);
    if (!mError.empty())
        mTexts.push_back(MakeText(mError, 13, theme::kAlertText, {left + Px(10.f), y}));
    else
        mTexts.push_back(
            MakeText(Description(Current(), mOptions.liveCentre), 13, theme::kTextMuted, {left + Px(10.f), y}));
    y += Px(24.f);
    mTexts.push_back(
        MakeText("\u2191\u2193 choose   \u2190\u2192 change   Enter start   Esc quit", 12,
                 theme::kCredit, {left + Px(10.f), y}));
}

void StartMenu::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mHighlight, states);
    // Rows light up by being chosen, not under the mouse: the mouse chooses them
    for (const ui::Button& b : mButtons)
        ui::DrawButton(target, states, b, b.label.empty() ? sf::Vector2f{-1.f, -1.f} : mMouse, 14);
    for (const auto& t : mTexts) target.draw(t, states);
}
