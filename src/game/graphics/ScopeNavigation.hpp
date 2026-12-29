#pragma once
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <cmath>
#include <optional>

#include "ScreenTransform.hpp"

// Moving around a scope: the wheel zooms about the cursor, a middle-drag or Shift+drag
// pans. Shared by the game and watch mode.
class ScopeNavigation
{
   public:
    // True if the event was used (the view may have changed: rebuild what depends on it)
    bool HandleEvent(const sf::Event& event, const sf::RenderWindow& window,
                     ScreenTransform& transform)
    {
        if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>())
        {
            static constexpr float kZoomStep = 1.15f;
            transform.ZoomAt(window.mapPixelToCoords(wheel->position),
                             std::pow(kZoomStep, wheel->delta));
            return true;
        }
        if (const auto* mb = event.getIf<sf::Event::MouseButtonPressed>())
        {
            const bool shift = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift) ||
                               sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
            if (mb->button == sf::Mouse::Button::Middle ||
                (mb->button == sf::Mouse::Button::Left && shift))
            {
                mPanFrom = window.mapPixelToCoords(mb->position);
                return true;
            }
        }
        if (const auto* mm = event.getIf<sf::Event::MouseMoved>(); mm && mPanFrom)
        {
            const sf::Vector2f to = window.mapPixelToCoords(mm->position);
            transform.origin += to - *mPanFrom;
            mPanFrom = to;
            return true;
        }
        if (event.is<sf::Event::MouseButtonReleased>() && mPanFrom)
        {
            mPanFrom.reset();
            return true;
        }
        return false;
    }

   private:
    std::optional<sf::Vector2f> mPanFrom;  // last cursor position while panning
};
