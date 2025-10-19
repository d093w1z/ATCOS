#pragma once
#include <SFML/Graphics.hpp>

// Draws static airspace overlay: CTR boundary, waypoints, runway, and ILS cones.
// This is a background layer — drawn once and never changes during a session.
class AirspaceShape : public sf::Drawable
{
   public:
    AirspaceShape();
    void Initialize(sf::Vector2f windowSize);

   private:
    // mFont before any sf::Text (SFML 3 construction order)
    sf::Font mFont;

    sf::VertexArray mCtr;          // dashed CTR boundary circle
    sf::VertexArray mWaypoints;    // waypoint cross-marks
    sf::VertexArray mRunway;       // runway stripe + thresholds
    sf::VertexArray mIlsCones;     // ILS approach cones
    std::vector<sf::Text> mLabels; // waypoint name labels

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
