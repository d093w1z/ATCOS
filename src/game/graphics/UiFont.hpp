#pragma once
#include <SFML/Graphics/Font.hpp>
#include <stdexcept>

// The one UI font, loaded on first use and shared by every text element.
// Path is relative to the working directory (run the game from bin/).
inline const sf::Font& UiFont()
{
    static const sf::Font font = [] {
        sf::Font f;
        if (!f.openFromFile("assets/DejaVuSansMono-Bold.ttf"))
            throw std::runtime_error("Failed to load assets/DejaVuSansMono-Bold.ttf");
        return f;
    }();
    return font;
}
