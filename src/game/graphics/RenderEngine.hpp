#pragma once
#include <SFML/Graphics.hpp>
#include <memory>
#include <vector>

// Ordered list of drawables, rebuilt every frame and drawn back to front
class RenderEngine
{
   public:
    void AddDrawables(std::shared_ptr<sf::Drawable> object);
    void ClearDrawables();
    void draw(sf::RenderWindow& window);

   private:
    std::vector<std::shared_ptr<sf::Drawable>> mDrawables;
};
