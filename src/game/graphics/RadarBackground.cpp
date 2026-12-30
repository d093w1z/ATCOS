#include "RadarBackground.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "Theme.hpp"
#include "UiFont.hpp"

void RadarBackground::Build(sf::Vector2f windowSize, const ScreenTransform& transform,
                            const std::optional<Rect>& sector, bool rings)
{
    mBackground.setSize(windowSize);
    mBackground.setFillColor(theme::kBackground);

    // Range rings every 10 NM around the aerodrome, out to the farthest window corner
    static constexpr float kRingSpacingNM = 10.f;
    static const sf::Color kRingColor = theme::Alpha(theme::Map(theme::kMapLine), 130);
    const sf::Vector2f center = transform.ToScreen({0.f, 0.f});
    float farthestNM = 0.f;
    for (const sf::Vector2f corner :
         {sf::Vector2f{0.f, 0.f}, sf::Vector2f{windowSize.x, 0.f}, sf::Vector2f{0.f, windowSize.y},
          windowSize})
        farthestNM = std::max(farthestNM, Distance({0.f, 0.f}, transform.ToWorld(corner)));
    const int numRings = rings ? static_cast<int>(farthestNM / kRingSpacingNM) : 0;

    // Labels on every ring, or every few when zoomed out so they don't crowd
    const float kMinLabelGapPx = theme::Px(36.f);
    static constexpr float kLabelBearingDeg = 45.f;
    static const sf::Color kLabelColor = theme::Map(theme::kMapLabel);
    const int labelEvery = std::max(
        1, static_cast<int>(std::ceil(kMinLabelGapPx / (kRingSpacingNM * transform.pxPerNM))));

    mRings.clear();
    mRingLabels.clear();
    for (int i = 1; i <= numRings; ++i)
    {
        if (i % labelEvery == 0)
        {
            const float nm = kRingSpacingNM * static_cast<float>(i);
            sf::Text label(UiFont(),
                           std::to_string(static_cast<int>(nm)) + (i == labelEvery ? " NM" : ""),
                           theme::TextPx(10));
            label.setFillColor(kLabelColor);
            label.setPosition(transform.ToScreen(HeadingVector(kLabelBearingDeg) * nm) +
                              sf::Vector2f{theme::Px(3.f), -theme::Px(12.f)});
            mRingLabels.push_back(label);
        }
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
    const float kCrossLen = theme::Px(10.f);
    static const sf::Color kCrossColor = theme::Alpha(theme::Map(theme::kMapLine), 120);
    mCrosshair[0] = {{center.x - kCrossLen, center.y}, kCrossColor};
    mCrosshair[1] = {{center.x + kCrossLen, center.y}, kCrossColor};
    mCrosshair[2] = {{center.x, center.y - kCrossLen}, kCrossColor};
    mCrosshair[3] = {{center.x, center.y + kCrossLen}, kCrossColor};

    // Sector boundary: aircraft are handed off when they cross it (visible once zoomed out)
    static const sf::Color kSectorColor = theme::Alpha(theme::Map(theme::kMapFeature), 110);
    mSectorOutline.clear();
    if (!sector) return;
    for (const Vec2 corner : {Vec2{sector->minX, sector->maxY}, Vec2{sector->maxX, sector->maxY},
                              Vec2{sector->maxX, sector->minY}, Vec2{sector->minX, sector->minY},
                              Vec2{sector->minX, sector->maxY}})
        mSectorOutline.append({transform.ToScreen(corner), kSectorColor});
}

void RadarBackground::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    for (const auto& ring : mRings) target.draw(ring, states);
    for (const auto& label : mRingLabels) target.draw(label, states);
    target.draw(mCrosshair, states);
    target.draw(mSectorOutline, states);
}
