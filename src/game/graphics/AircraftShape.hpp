#pragma once
#include <SFML/Graphics.hpp>
#include <chrono>
#include <deque>
#include <string>

#include "core/aircraft.hpp"

// Radar blip, velocity vector, trail and data block for one aircraft. Holds no flight
// state of its own: call Sync() each frame with the aircraft it represents.
class AircraftShape : public sf::Drawable
{
   public:
    explicit AircraftShape(float size = 8.f);

    struct Highlight
    {
        bool selected = false;
        bool conflict = false;
        bool proximity = false;
    };

    void Sync(const Aircraft& aircraft, Highlight highlight, sf::Vector2f screenSize);

    [[nodiscard]] bool ContainsPoint(const sf::Vector2f& point) const;

    [[nodiscard]] static std::string StateLabel(const Aircraft& aircraft);

   private:
    float mSize;

    sf::VertexArray mBody;           // diamond blip (5 vertices, LineStrip)
    sf::VertexArray mVelocityVector; // speed vector showing future position
    sf::VertexArray mLeaderLine;     // thin line from blip to data block
    sf::RectangleShape mDataBg;      // dark background behind the data block
    sf::Text mLabel;                 // data block text
    sf::CircleShape mRing;           // selection ring (drawn only when selected)
    std::deque<sf::CircleShape> mTrail;

    std::chrono::time_point<std::chrono::steady_clock> mTrailTimer =
        std::chrono::steady_clock::now();

    bool mSelected = false;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
