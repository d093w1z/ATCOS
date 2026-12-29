#pragma once
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <algorithm>

#include "core/geometry.hpp"

// Maps world NM (x east, y north) to window pixels (x right, y down) and back.
// `origin` is where the world origin (aerodrome) appears on screen.
struct ScreenTransform
{
    static constexpr float kDefaultPxPerNM = 15.f;
    static constexpr float kMinPxPerNM = 2.f;
    static constexpr float kMaxPxPerNM = 80.f;

    sf::Vector2f origin;
    float pxPerNM = kDefaultPxPerNM;

    [[nodiscard]] sf::Vector2f ToScreen(Vec2 p) const
    {
        return {origin.x + p.x * pxPerNM, origin.y - p.y * pxPerNM};
    }

    [[nodiscard]] Vec2 ToWorld(sf::Vector2f s) const
    {
        return {(s.x - origin.x) / pxPerNM, (origin.y - s.y) / pxPerNM};
    }

    // Zoom by `factor`, keeping the world point under `anchor` (px) fixed on screen
    void ZoomAt(sf::Vector2f anchor, float factor)
    {
        const Vec2 anchorWorld = ToWorld(anchor);
        pxPerNM = std::clamp(pxPerNM * factor, kMinPxPerNM, kMaxPxPerNM);
        const sf::Vector2f moved = ToScreen(anchorWorld);
        origin += anchor - moved;
    }

    // Show all of `area` (world NM) in the part `view` of the window, centred
    void Fit(const Rect& area, sf::FloatRect view)
    {
        pxPerNM = std::clamp(
            std::min(view.size.x / (area.maxX - area.minX), view.size.y / (area.maxY - area.minY)),
            kMinPxPerNM, kMaxPxPerNM);
        origin = {0.f, 0.f};
        origin = view.getCenter() -
                 ToScreen({(area.minX + area.maxX) / 2.f, (area.minY + area.maxY) / 2.f});
    }
    void Fit(const Rect& area, sf::Vector2f size)
    {
        Fit(area, sf::FloatRect({0.f, 0.f}, size));
    }

    // The view changed: keep the world point at its centre in the centre, and scale so the
    // area that was in view still is (by the smaller of the two ratios)
    void Resize(sf::FloatRect oldView, sf::FloatRect newView)
    {
        origin += newView.getCenter() - oldView.getCenter();
        ZoomAt(newView.getCenter(),
               std::min(newView.size.x / oldView.size.x, newView.size.y / oldView.size.y));
    }
    void Resize(sf::Vector2f oldSize, sf::Vector2f newSize)
    {
        Resize(sf::FloatRect({0.f, 0.f}, oldSize), sf::FloatRect({0.f, 0.f}, newSize));
    }
};
