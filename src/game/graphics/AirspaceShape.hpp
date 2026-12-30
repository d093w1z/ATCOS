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
    // ILS cones are drawn for the active runways only, and only when `ilsCones` is set
    void Build(const ScreenTransform& transform, const Airspace& airspace, bool ilsCones = true);

    // Where the fix, runway and centreline labels are (screen px), for data blocks to avoid
    [[nodiscard]] std::vector<sf::FloatRect> LabelBounds() const;

   private:
    sf::VertexArray mCtr{sf::PrimitiveType::Lines};        // dashed CTR boundary circle
    sf::VertexArray mWaypoints{sf::PrimitiveType::Lines};  // waypoint cross-marks
    sf::VertexArray mRunway{sf::PrimitiveType::Lines};     // runway, thresholds, ARP
    sf::VertexArray mIlsCones{sf::PrimitiveType::Lines};   // ILS approach cones
    std::vector<sf::Text> mLabels;                         // fix and runway labels

    // Runway designators, kept clear of each other (some left out if there's no room)
    void PlaceRunwayLabels(const ScreenTransform& t, const Airspace& airspace, bool ilsCones);
    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
