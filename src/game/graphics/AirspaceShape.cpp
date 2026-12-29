#include "AirspaceShape.hpp"

#include <cmath>

#include "Theme.hpp"
#include "UiFont.hpp"
#include "core/geometry.hpp"

namespace
{
constexpr Vec2 kAirport{kAirportX, kAirportY};
constexpr float kCtrRadiusNM = 15.f;

// Screen-space sizes (px): stay the same at every zoom level
constexpr float kRunwayHalfWidthPx = 3.f;
constexpr float kThresholdBarPx = 5.f;
constexpr float kFixArmPx = 5.f;
constexpr float kArpSizePx = 3.f;

const sf::Color kCtrColor = theme::Alpha(theme::kMapLine, 150);
const sf::Color kWaypointColor = theme::Alpha(theme::kMapFeature, 180);
const sf::Color kRunwayColor = theme::Alpha(theme::kMapFeature, 200);
const sf::Color kThresholdColor = theme::Alpha(theme::kMapLabelActive, 220);
const sf::Color kArpColor = theme::Alpha(theme::kMapLabelActive, 200);
const sf::Color kIlsColor = theme::Alpha(theme::kIls, 100);

sf::Color Faded(sf::Color c, float alphaScale)
{
    return {c.r, c.g, c.b, static_cast<uint8_t>(static_cast<float>(c.a) * alphaScale)};
}

void AppendLine(sf::VertexArray& va, sf::Vector2f a, sf::Vector2f b, sf::Color ca, sf::Color cb)
{
    va.append({a, ca});
    va.append({b, cb});
}

// Dashed circle in world space: every other one of `segments` arcs
void AppendDashedCircle(sf::VertexArray& va, const ScreenTransform& t, Vec2 center,
                        float radiusNM, int segments, sf::Color color)
{
    for (int i = 0; i < segments; i += 2)
    {
        const float h0 = 360.f * static_cast<float>(i) / static_cast<float>(segments);
        const float h1 = 360.f * static_cast<float>(i + 1) / static_cast<float>(segments);
        AppendLine(va, t.ToScreen(center + HeadingVector(h0) * radiusNM),
                   t.ToScreen(center + HeadingVector(h1) * radiusNM), color, color);
    }
}

// ILS cone opening from the threshold back along the reciprocal of the landing heading,
// with a dashed localiser centreline
void AppendIlsCone(sf::VertexArray& va, const ScreenTransform& t, const Runway& rwy)
{
    const Vec2 threshold{rwy.thresholdX, rwy.thresholdY};
    const float reciprocal = rwy.headingDeg + 180.f;
    const float half = kIlsCaptureHalfAngleDeg;
    const float range = kIlsCaptureRangeNM;
    const sf::Color dim = Faded(kIlsColor, 1.f / 3.f);

    for (float edge : {reciprocal - half, reciprocal + half})
        AppendLine(va, t.ToScreen(threshold),
                   t.ToScreen(threshold + HeadingVector(edge) * range), kIlsColor, dim);

    constexpr int kArcSegments = 8;
    for (int i = 0; i < kArcSegments; ++i)
    {
        const float h0 = reciprocal - half + 2.f * half * static_cast<float>(i) / kArcSegments;
        const float h1 =
            reciprocal - half + 2.f * half * static_cast<float>(i + 1) / kArcSegments;
        AppendLine(va, t.ToScreen(threshold + HeadingVector(h0) * range),
                   t.ToScreen(threshold + HeadingVector(h1) * range), dim, dim);
    }

    constexpr int kDashes = 6;
    const sf::Color dash = Faded(kIlsColor, 0.8f);
    for (int i = 0; i < kDashes; ++i)
    {
        const float d0 = range * static_cast<float>(2 * i) / (2 * kDashes);
        const float d1 = range * static_cast<float>(2 * i + 1) / (2 * kDashes);
        AppendLine(va, t.ToScreen(threshold + HeadingVector(reciprocal) * d0),
                   t.ToScreen(threshold + HeadingVector(reciprocal) * d1), dash, dash);
    }
}

sf::Text MakeLabel(const std::string& text, sf::Vector2f pos, sf::Color color)
{
    sf::Text label(UiFont());
    label.setString(text);
    label.setCharacterSize(theme::TextPx(10));
    label.setFillColor(color);
    label.setPosition(pos);
    return label;
}

// World direction as a screen-space unit vector (screen y is down)
sf::Vector2f ScreenDir(float headingDeg)
{
    const Vec2 v = HeadingVector(headingDeg);
    return {v.x, -v.y};
}
}  // namespace

void AirspaceShape::Build(const ScreenTransform& t, const Airspace& airspace, bool ilsCones)
{
    mCtr.clear();
    mWaypoints.clear();
    mRunway.clear();
    mIlsCones.clear();
    mLabels.clear();

    AppendDashedCircle(mCtr, t, kAirport, kCtrRadiusNM, 64, kCtrColor);

    // Each runway: two edge lines (once per strip: the two landing directions of a strip
    // have reciprocal headings, so exactly one is below 180), a bar across each threshold,
    // and the designator beyond the threshold on the side the approach comes from
    static constexpr float kLabelOffsetPx = 12.f;
    for (const auto& rwy : airspace.runways)
    {
        const sf::Vector2f th = t.ToScreen({rwy.thresholdX, rwy.thresholdY});
        const sf::Vector2f across = ScreenDir(rwy.headingDeg + 90.f);
        if (rwy.headingDeg < 180.f)
        {
            const sf::Vector2f end = t.ToScreen({rwy.endX, rwy.endY});
            for (float side : {-theme::Px(kRunwayHalfWidthPx), theme::Px(kRunwayHalfWidthPx)})
                AppendLine(mRunway, th + across * side, end + across * side, kRunwayColor,
                           kRunwayColor);
        }
        AppendLine(mRunway, th - across * theme::Px(kThresholdBarPx),
                   th + across * theme::Px(kThresholdBarPx), kThresholdColor, kThresholdColor);

        // Active runways' designators stand out: those are the ones to clear for the ILS
        sf::Text label = MakeLabel(
            rwy.id, {},
            rwy.active && ilsCones ? theme::kMapLabelActive : theme::Alpha(theme::kMapLabel, 190));
        label.setOrigin(label.getLocalBounds().getCenter());
        label.setPosition(th + ScreenDir(rwy.headingDeg + 180.f) * theme::Px(kLabelOffsetPx));
        mLabels.push_back(label);
        if (ilsCones && rwy.active) AppendIlsCone(mIlsCones, t, rwy);
    }

    // Aerodrome reference point: small diamond
    const sf::Vector2f arp = t.ToScreen(kAirport);
    const float s = theme::Px(kArpSizePx);
    const sf::Vector2f n{arp.x, arp.y - s}, e{arp.x + s, arp.y}, so{arp.x, arp.y + s},
        w{arp.x - s, arp.y};
    AppendLine(mRunway, n, e, kArpColor, kArpColor);
    AppendLine(mRunway, e, so, kArpColor, kArpColor);
    AppendLine(mRunway, so, w, kArpColor, kArpColor);
    AppendLine(mRunway, w, n, kArpColor, kArpColor);

    // Fixes: a cross and a name
    for (const auto& wp : airspace.fixes)
    {
        const sf::Vector2f p = t.ToScreen({wp.x, wp.y});
        AppendLine(mWaypoints, {p.x - theme::Px(kFixArmPx), p.y}, {p.x + theme::Px(kFixArmPx), p.y},
                   kWaypointColor, kWaypointColor);
        AppendLine(mWaypoints, {p.x, p.y - theme::Px(kFixArmPx)}, {p.x, p.y + theme::Px(kFixArmPx)},
                   kWaypointColor, kWaypointColor);
        mLabels.push_back(MakeLabel(
            wp.name, {p.x + theme::Px(kFixArmPx + 2.f), p.y - theme::Px(6.f)}, theme::kMapLabel));
    }
}

void AirspaceShape::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mCtr, states);
    target.draw(mRunway, states);
    target.draw(mIlsCones, states);
    target.draw(mWaypoints, states);
    for (const auto& lbl : mLabels) target.draw(lbl, states);
}
