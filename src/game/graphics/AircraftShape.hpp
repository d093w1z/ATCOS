#pragma once
#include <SFML/Graphics.hpp>
#include <chrono>
#include <deque>
#include <optional>
#include "core/aircraft.hpp"

class AircraftShape : public Aircraft, public sf::Drawable
{
   public:
    AircraftShape(const AircraftShape&);
    explicit AircraftShape(float size = 8.f, float angleDeg = 90.f);

   public:
    void Initialize();

    std::string GetStateLabel() const;

    bool ContainsPoint(const sf::Vector2f& point) const;
    void SetSelected(bool state)
    {
        mSelected = state;
        update();
    }

    void SetConflictAlert(bool flag);
    void SetProximityAlert(bool flag);
    void SetWaypoint(float x, float y);
    void ClearWaypoint();
    [[nodiscard]] bool HasWaypoint() const;
    [[nodiscard]] sf::Vector2f GetWaypoint() const;

   private:
    float mSize;

    // mFont MUST be declared before any sf::Text member (SFML 3 construction order)
    sf::Font mFont;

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
    bool mConflictFlag = false;
    bool mProximityFlag = false;
    std::optional<sf::Vector2f> mWaypoint;

    virtual void update() override;
    virtual void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
