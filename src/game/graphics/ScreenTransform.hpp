#pragma once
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

    // Show all of `area` (world NM) in a window of `size` px, centred
    void Fit(const Rect& area, sf::Vector2f size)
    {
        pxPerNM =
            std::clamp(std::min(size.x / (area.maxX - area.minX), size.y / (area.maxY - area.minY)),
                       kMinPxPerNM, kMaxPxPerNM);
        origin = {0.f, 0.f};
        origin =
            size / 2.f - ToScreen({(area.minX + area.maxX) / 2.f, (area.minY + area.maxY) / 2.f});
    }

    // The window changed size: keep the world point at the centre in the centre, and
    // scale so the area that was in view still is (by the smaller of the two ratios)
    void Resize(sf::Vector2f oldSize, sf::Vector2f newSize)
    {
        origin += (newSize - oldSize) / 2.f;
        ZoomAt(newSize / 2.f, std::min(newSize.x / oldSize.x, newSize.y / oldSize.y));
    }
};
