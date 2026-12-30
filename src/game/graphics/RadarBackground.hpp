#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <vector>

#include "ScreenTransform.hpp"

// Scope background: dark fill, labelled range rings around the aerodrome, sector boundary
class RadarBackground : public sf::Drawable
{
   public:
    // Rebuild for a window size, the current zoom and the sector (world NM), if any
    void Build(sf::Vector2f windowSize, const ScreenTransform& transform,
               const std::optional<Rect>& sector, bool rings = true);

   private:
    sf::RectangleShape mBackground;
    std::vector<sf::CircleShape> mRings;
    std::vector<sf::Text> mRingLabels;  // distance, on the north-east of each ring
    sf::VertexArray mCrosshair{sf::PrimitiveType::Lines, 4};
    sf::VertexArray mSectorOutline{sf::PrimitiveType::LineStrip};

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
