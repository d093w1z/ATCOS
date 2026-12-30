#include "AirspaceShape.hpp"
#include <algorithm>
#include <array>
#include <vector>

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

const sf::Color kCtrColor = theme::Alpha(theme::Map(theme::kMapLine), 150);
const sf::Color kWaypointColor = theme::Alpha(theme::Map(theme::kMapFeature), 180);
const sf::Color kRunwayColor = theme::Alpha(theme::Map(theme::kMapFeature), 200);
const sf::Color kThresholdColor = theme::Alpha(theme::Map(theme::kMapLabelActive), 220);
const sf::Color kArpColor = theme::Alpha(theme::Map(theme::kMapLabelActive), 200);
const sf::Color kIlsColor = theme::Alpha(theme::Map(theme::kIls), 100);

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
// ILS cone opening from the threshold back along the reciprocal of the landing heading,
// and the extended centreline beyond it: a tick every 2 NM and, every 4 NM, the
// glideslope's height there (to the nearest 100 ft)
void AppendIlsCone(sf::VertexArray& va, std::vector<sf::Text>& labels, const ScreenTransform& t,
                   const Runway& rwy)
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

    static constexpr int kCentrelineNM = 20;
    static constexpr int kTickEveryNM = 2;
    static constexpr int kLabelEveryNM = 4;
    static constexpr float kTickPx = 4.f;
    const sf::Color dash = Faded(kIlsColor, 0.8f);
    const Vec2 out = HeadingVector(reciprocal);
    const sf::Vector2f across = ScreenDir(rwy.headingDeg + 90.f);
    for (int nm = 0; nm < kCentrelineNM; ++nm)
    {
        const auto d = static_cast<float>(nm);
        if (nm % 2 == 0)  // 1 NM dashes
            AppendLine(va, t.ToScreen(threshold + out * d), t.ToScreen(threshold + out * (d + 1.f)),
                       dash, dash);
        if (nm == 0 || nm % kTickEveryNM != 0) continue;
        const sf::Vector2f p = t.ToScreen(threshold + out * d);
        AppendLine(va, p - across * theme::Px(kTickPx), p + across * theme::Px(kTickPx), dash,
                   dash);
        if (nm % kLabelEveryNM != 0) continue;
        const int feet = static_cast<int>(std::lround(d * kGlideslopeFLPerNM)) * 100;
        labels.push_back(MakeLabel(std::to_string(feet), p + across * theme::Px(kTickPx + 2.f),
                                   Faded(theme::Map(theme::kIls), 0.7f)));
    }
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

        if (ilsCones && rwy.active) AppendIlsCone(mIlsCones, mLabels, t, rwy);
    }
    PlaceRunwayLabels(t, airspace, ilsCones);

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
        mLabels.push_back(MakeLabel(wp.name,
                                    {p.x + theme::Px(kFixArmPx + 2.f), p.y - theme::Px(6.f)},
                                    theme::Map(theme::kMapLabel)));
    }

    // Procedure fixes: a small triangle (an RNAV point) and a fainter, smaller name
    const sf::Color procColor = theme::Alpha(theme::Map(theme::kMapFeature), 120);
    for (const auto& wp : airspace.points)
    {
        const sf::Vector2f p = t.ToScreen({wp.x, wp.y});
        const float r = theme::Px(kFixArmPx - 1.f);
        const sf::Vector2f top{p.x, p.y - r}, left{p.x - r, p.y + r * 0.7f},
            right{p.x + r, p.y + r * 0.7f};
        AppendLine(mWaypoints, top, right, procColor, procColor);
        AppendLine(mWaypoints, right, left, procColor, procColor);
        AppendLine(mWaypoints, left, top, procColor, procColor);
        sf::Text label = MakeLabel(wp.name, {p.x + r + theme::Px(2.f), p.y - theme::Px(5.f)},
                                   theme::Alpha(theme::Map(theme::kMapLabel), 150));
        label.setCharacterSize(theme::TextPx(9));
        mLabels.push_back(label);
    }
}

void AirspaceShape::PlaceRunwayLabels(const ScreenTransform& t, const Airspace& airspace,
                                      bool ilsCones)
{
    // Each designator goes beyond its threshold, on the side the approach comes from. At a
    // busy airport they would pile up, so: L and R step out to their own side, a label
    // that still collides tries further out, and one with no free spot is left out until
    // the scope is zoomed in. Active runways (the ones to clear for the ILS) go first.
    static constexpr std::array kOffsetsPx{12.f, 22.f, 32.f};
    static constexpr float kSideStepPx = 7.f;
    std::vector<const Runway*> order;
    for (const auto& rwy : airspace.runways) order.push_back(&rwy);
    std::stable_partition(order.begin(), order.end(), [](const Runway* r) { return r->active; });

    std::vector<sf::FloatRect> placed;
    for (const Runway* rwy : order)
    {
        // Active runways' designators stand out: those are the ones to clear for the ILS
        sf::Text label =
            MakeLabel(rwy->id, {},
                      rwy->active && ilsCones ? theme::Map(theme::kMapLabelActive)
                                              : theme::Alpha(theme::Map(theme::kMapLabel), 190));
        label.setOrigin(label.getLocalBounds().getCenter());
        const sf::Vector2f th = t.ToScreen({rwy->thresholdX, rwy->thresholdY});
        const sf::Vector2f back = ScreenDir(rwy->headingDeg + 180.f);
        // Looking along the landing direction, L is on the left (heading - 90)
        const char suffix = rwy->id.empty() ? ' ' : rwy->id.back();
        const float side = suffix == 'L' ? -1.f : suffix == 'R' ? 1.f : 0.f;
        const sf::Vector2f step =
            ScreenDir(rwy->headingDeg + 90.f) * (side * theme::Px(kSideStepPx));
        for (const float offset : kOffsetsPx)
        {
            label.setPosition(th + back * theme::Px(offset) + step);
            // With a small margin: glyph boxes are tight, and touching labels read as one
            const float margin = theme::Px(2.f);
            sf::FloatRect bounds = label.getGlobalBounds();
            bounds.position -= {margin, margin};
            bounds.size += {2 * margin, 2 * margin};
            const bool clear = std::none_of(placed.begin(), placed.end(), [&](const auto& r)
                                            { return r.findIntersection(bounds).has_value(); });
            if (!clear) continue;
            placed.push_back(bounds);
            mLabels.push_back(label);
            break;
        }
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

std::vector<sf::FloatRect> AirspaceShape::LabelBounds() const
{
    std::vector<sf::FloatRect> bounds;
    bounds.reserve(mLabels.size());
    for (const auto& lbl : mLabels) bounds.push_back(lbl.getGlobalBounds());
    return bounds;
}
