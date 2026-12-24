#include "RadarBackground.hpp"

void RadarBackground::Build(sf::Vector2f windowSize, const ScreenTransform& transform,
                            const Rect& sector)
{
    mBackground.setSize(windowSize);
    mBackground.setFillColor(sf::Color{10, 14, 20});

    // Range rings every 10 NM around the aerodrome
    static constexpr float kRingSpacingNM = 10.f;
    static constexpr int kNumRings = 3;
    static const sf::Color kRingColor{25, 60, 38, 90};
    const sf::Vector2f center = transform.ToScreen({0.f, 0.f});

    mRings.clear();
    for (int i = 1; i <= kNumRings; ++i)
    {
        const float r = kRingSpacingNM * static_cast<float>(i) * transform.pxPerNM;
        sf::CircleShape ring(r, 96);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineColor(kRingColor);
        ring.setOutlineThickness(1.f);
        ring.setOrigin({r, r});
        ring.setPosition(center);
        mRings.push_back(ring);
    }

    // Subtle crosshair on the aerodrome
    static constexpr float kCrossLen = 10.f;
    static const sf::Color kCrossColor{30, 70, 45, 120};
    mCrosshair[0] = {{center.x - kCrossLen, center.y}, kCrossColor};
    mCrosshair[1] = {{center.x + kCrossLen, center.y}, kCrossColor};
    mCrosshair[2] = {{center.x, center.y - kCrossLen}, kCrossColor};
    mCrosshair[3] = {{center.x, center.y + kCrossLen}, kCrossColor};

    // Sector boundary: aircraft are handed off when they cross it (visible once zoomed out)
    static const sf::Color kSectorColor{40, 90, 60, 140};
    const Vec2 corners[] = {{sector.minX, sector.maxY}, {sector.maxX, sector.maxY},
                            {sector.maxX, sector.minY}, {sector.minX, sector.minY},
                            {sector.minX, sector.maxY}};
    for (std::size_t i = 0; i < 5; ++i)
        mSectorOutline[i] = {transform.ToScreen(corners[i]), kSectorColor};
}

void RadarBackground::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    for (const auto& ring : mRings) target.draw(ring, states);
    target.draw(mCrosshair, states);
    target.draw(mSectorOutline, states);
}
