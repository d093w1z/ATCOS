#pragma once
#include <SFML/Graphics.hpp>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/simulation.hpp"

// The scope's alert list, top right: every separation alert now, the worst first, each
// with the aircraft, their distance and vertical separation, and (STCA) the time left.
// Words and colour both say how bad it is: CNF red, STCA / WAKE amber, PROX plain.
// A click on a line selects its first aircraft.
class AlertList : public sf::Drawable
{
   public:
    using NameOf = std::function<std::string(const SquawkCode&)>;
    void Sync(const std::vector<Simulation::Alert>& alerts, const NameOf& name,
              sf::FloatRect scope);
    [[nodiscard]] std::optional<SquawkCode> At(sf::Vector2f point) const;

   private:
    struct Line
    {
        sf::Text text;
        sf::FloatRect bounds;
        SquawkCode aircraft;
    };
    std::vector<Line> mLines;
    sf::RectangleShape mBackground;
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
