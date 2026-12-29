#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "config.hpp"

// The start screen: what to play or watch. Up/Down choose, Left/Right change the value,
// letters type the airport, Enter (or a click) starts. The choice is kept in a
// Settings::_Menu so the app can save it for next time.
class StartMenu : public sf::Drawable
{
   public:
    enum class Item
    {
        Play,
        PlayAirport,
        WatchRecording,
        PlayRecording,
        WatchLive,
        PlayLive,
        GameSpeed,
        Quit
    };
    struct Options
    {
        std::vector<std::string> recordings;  // replay files
        std::vector<std::string> providers;
        std::string liveCentre;  // where the live feed looks, e.g. "EGLL"
        // The airport's name, or nullopt if the code isn't in the database
        std::function<std::optional<std::string>(const std::string& icao)> airportName;
    };

    StartMenu(Settings::_Menu state, Options options, sf::Vector2u windowSize);
    void Resize(sf::Vector2u windowSize);
    // The item started (Enter or a click); not GameSpeed, which only changes a value
    std::optional<Item> HandleEvent(const sf::Event& event, const sf::RenderWindow& window);
    // Why the last choice couldn't start, shown under the items until the next key
    void ShowError(const std::string& message);
    [[nodiscard]] const Settings::_Menu& State() const
    {
        return mState;
    }

   private:
    Settings::_Menu mState;
    Options mOptions;
    std::optional<std::string> mAirportName;  // of mState.Airport
    std::string mError;
    sf::Vector2f mWindowSize;

    std::vector<sf::Text> mTexts;
    sf::RectangleShape mHighlight;
    std::vector<sf::FloatRect> mRowBounds;    // per item, for the mouse
    std::vector<sf::FloatRect> mValueBounds;  // per item: its value text

    [[nodiscard]] Item Current() const;
    void Step(int rows);   // Up / Down
    void Change(int dir);  // Left / Right on the current item's value
    [[nodiscard]] std::string Value(Item item) const;
    void Layout();
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
