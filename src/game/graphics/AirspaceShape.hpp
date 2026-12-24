#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

#include "ScreenTransform.hpp"
#include "core/airspace.hpp"

// Static airspace overlay: CTR boundary, runways, ILS cones and fixes. Geometry is in world
// NM; Build() projects it to the screen and must be called again after a zoom.
class AirspaceShape : public sf::Drawable
{
   public:
    void Build(const ScreenTransform& transform, const Airspace& airspace);

   private:
    sf::VertexArray mCtr{sf::PrimitiveType::Lines};        // dashed CTR boundary circle
    sf::VertexArray mWaypoints{sf::PrimitiveType::Lines};  // waypoint cross-marks
    sf::VertexArray mRunway{sf::PrimitiveType::Lines};     // runway, thresholds, ARP
    sf::VertexArray mIlsCones{sf::PrimitiveType::Lines};   // ILS approach cones
    std::vector<sf::Text> mLabels;                         // fix and runway labels

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
