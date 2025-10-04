#include "RadarBackground.hpp"

void RadarBackground::Initialize(sf::Vector2f windowSize)
{
    // Full-screen dark charcoal background
    mBackground.setSize(windowSize);
    mBackground.setFillColor(sf::Color{10, 14, 20});

    // Range rings centered in window, spaced 110px (≈7 nm at 15px/nm display scale)
    const sf::Vector2f center = windowSize / 2.f;
    static constexpr float kRingSpacing = 110.f;
    static constexpr int kNumRings = 3;
    static const sf::Color kRingColor{25, 60, 38, 90};

    for (int i = 1; i <= kNumRings; ++i)
    {
        float r = kRingSpacing * static_cast<float>(i);
        sf::CircleShape ring(r);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineColor(kRingColor);
        ring.setOutlineThickness(1.f);
        sf::FloatRect rb = ring.getLocalBounds();
        ring.setOrigin(rb.getCenter());
        ring.setPosition(center);
        mRings.push_back(ring);
    }

    // Subtle crosshair at center
    mCrosshair = sf::VertexArray(sf::PrimitiveType::Lines, 4);
    const float crossLen = 10.f;
    const sf::Color crossColor{30, 70, 45, 120};
    mCrosshair[0] = {{center.x - crossLen, center.y}, crossColor};
    mCrosshair[1] = {{center.x + crossLen, center.y}, crossColor};
    mCrosshair[2] = {{center.x, center.y - crossLen}, crossColor};
    mCrosshair[3] = {{center.x, center.y + crossLen}, crossColor};
}

void RadarBackground::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    for (const auto& ring : mRings) target.draw(ring, states);
    target.draw(mCrosshair, states);
}
