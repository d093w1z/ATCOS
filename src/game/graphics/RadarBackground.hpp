#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

class RadarBackground : public sf::Drawable
{
   public:
    void Initialize(sf::Vector2f windowSize);

   private:
    sf::RectangleShape mBackground;
    std::vector<sf::CircleShape> mRings;
    sf::VertexArray mCrosshair;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
