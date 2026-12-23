#include "RenderEngine.hpp"

void RenderEngine::AddDrawables(std::shared_ptr<sf::Drawable> object)
{
    mDrawables.push_back(std::move(object));
}
void RenderEngine::ClearDrawables()
{
    mDrawables.clear();
}

void RenderEngine::draw(sf::RenderWindow& window)
{
    for (const auto& d : mDrawables)
    {
        if (d) window.draw(*d);
    }
}