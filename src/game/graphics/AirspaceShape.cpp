#include "AirspaceShape.hpp"

#include <cmath>

#include "core/waypoint.hpp"

static constexpr float kPi = 3.14159265f;

// Airport / airspace geometry (screen pixels)
static constexpr sf::Vector2f kAirportCenter{300.f, 280.f};
static constexpr float kCtrRadius = 220.f;  // CTR boundary radius

// Runway 09/27 geometry
static constexpr sf::Vector2f kRwy27Threshold{260.f, 280.f};  // landing hdg 270°
static constexpr sf::Vector2f kRwy09Threshold{340.f, 280.f};  // landing hdg  90°
static constexpr float kRunwayHalfLen = 40.f;
static constexpr float kRunwayHalfWidth = 4.f;

static constexpr float kIlsConeLen = 130.f;
static constexpr float kIlsConeHalfAngleDeg = 15.f;

static sf::Color ctrColor{30, 80, 50, 120};
static sf::Color waypointColor{60, 120, 80, 180};
static sf::Color runwayColor{80, 120, 90, 200};
static sf::Color ilsColor{40, 80, 120, 100};

// Append a dashed arc (Lines pairs) to va.
static void AppendDashedCircle(sf::VertexArray& va, sf::Vector2f center, float radius,
                               int segments, int dashEvery, sf::Color color)
{
    for (int i = 0; i < segments; i += dashEvery)
    {
        float a0 = static_cast<float>(i) * 2.f * kPi / static_cast<float>(segments);
        float a1 = static_cast<float>(i + 1) * 2.f * kPi / static_cast<float>(segments);
        va.append(
            {{center.x + radius * std::sin(a0), center.y - radius * std::cos(a0)}, color});
        va.append(
            {{center.x + radius * std::sin(a1), center.y - radius * std::cos(a1)}, color});
    }
}

// Append an ILS cone (two edge lines + a base arc) to va.
// approachHeadingDeg: heading the aircraft FLY when on approach (e.g., 270° for RWY27).
// The cone opens in the RECIPROCAL direction from the threshold.
static void AppendIlsCone(sf::VertexArray& va, sf::Vector2f threshold, float approachHeadingDeg,
                          float coneLen, float halfAngleDeg, sf::Color color)
{
    // Reciprocal direction: aircraft approach from this bearing
    float reciprocalRad = (approachHeadingDeg + 180.f) * kPi / 180.f;
    float halfRad = halfAngleDeg * kPi / 180.f;

    float leftRad = reciprocalRad - halfRad;
    float rightRad = reciprocalRad + halfRad;

    sf::Vector2f leftEnd{threshold.x + coneLen * std::sin(leftRad),
                         threshold.y - coneLen * std::cos(leftRad)};
    sf::Vector2f rightEnd{threshold.x + coneLen * std::sin(rightRad),
                          threshold.y - coneLen * std::cos(rightRad)};

    // Two edge lines from threshold
    va.append({threshold, color});
    va.append({leftEnd, {color.r, color.g, color.b, static_cast<uint8_t>(color.a / 3)}});
    va.append({threshold, color});
    va.append({rightEnd, {color.r, color.g, color.b, static_cast<uint8_t>(color.a / 3)}});

    // Base arc connecting the two far ends (coarse, 8 segments within the cone)
    const int arcSegs = 8;
    for (int i = 0; i <= arcSegs; ++i)
    {
        float t0 = leftRad + (rightRad - leftRad) * static_cast<float>(i) / arcSegs;
        float t1 = leftRad + (rightRad - leftRad) * static_cast<float>(i + 1) / arcSegs;
        if (i < arcSegs)
        {
            sf::Color dim{color.r, color.g, color.b, static_cast<uint8_t>(color.a / 3)};
            va.append({{threshold.x + coneLen * std::sin(t0),
                        threshold.y - coneLen * std::cos(t0)},
                       dim});
            va.append({{threshold.x + coneLen * std::sin(t1),
                        threshold.y - coneLen * std::cos(t1)},
                       dim});
        }
    }

    // Centre-line (localizer course) — dotted by drawing short dashes
    const int kDashes = 6;
    for (int i = 0; i < kDashes; ++i)
    {
        float t0 = static_cast<float>(i * 2) / (kDashes * 2);
        float t1 = static_cast<float>(i * 2 + 1) / (kDashes * 2);
        sf::Color dashCol{color.r, color.g, color.b, static_cast<uint8_t>(color.a * 0.8f)};
        va.append({{threshold.x + coneLen * t0 * std::sin(reciprocalRad),
                    threshold.y - coneLen * t0 * std::cos(reciprocalRad)},
                   dashCol});
        va.append({{threshold.x + coneLen * t1 * std::sin(reciprocalRad),
                    threshold.y - coneLen * t1 * std::cos(reciprocalRad)},
                   dashCol});
    }
}

AirspaceShape::AirspaceShape()
    : mCtr(sf::PrimitiveType::Lines),
      mWaypoints(sf::PrimitiveType::Lines),
      mRunway(sf::PrimitiveType::Lines),
      mIlsCones(sf::PrimitiveType::Lines)
{
}

void AirspaceShape::Initialize(sf::Vector2f /*windowSize*/)
{
    mFont.openFromFile("assets/DejaVuSansMono-Bold.ttf");

    // CTR dashed circle (every other segment of 64 total)
    AppendDashedCircle(mCtr, kAirportCenter, kCtrRadius, 64, 2, ctrColor);

    // Runway stripes
    // RWY 09/27 is horizontal. Draw a thin rectangle as line pairs.
    const float rwy_y = kAirportCenter.y;
    const float rwy_x0 = kRwy27Threshold.x;
    const float rwy_x1 = kRwy09Threshold.x;

    // Centre line
    mRunway.append({{rwy_x0, rwy_y - kRunwayHalfWidth}, runwayColor});
    mRunway.append({{rwy_x1, rwy_y - kRunwayHalfWidth}, runwayColor});
    mRunway.append({{rwy_x0, rwy_y + kRunwayHalfWidth}, runwayColor});
    mRunway.append({{rwy_x1, rwy_y + kRunwayHalfWidth}, runwayColor});

    // Threshold bars
    sf::Color threshColor{100, 160, 110, 220};
    auto addThreshBar = [&](float x) {
        mRunway.append({{x, rwy_y - kRunwayHalfWidth - 2.f}, threshColor});
        mRunway.append({{x, rwy_y + kRunwayHalfWidth + 2.f}, threshColor});
    };
    addThreshBar(rwy_x0);
    addThreshBar(rwy_x1);

    // Runway designators (text labels) — drawn via mLabels below
    // Airport symbol: small diamond at center
    const float s = 3.f;
    mRunway.append({{kAirportCenter.x, kAirportCenter.y - s}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x + s, kAirportCenter.y}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x + s, kAirportCenter.y}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x, kAirportCenter.y + s}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x, kAirportCenter.y + s}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x - s, kAirportCenter.y}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x - s, kAirportCenter.y}, {120, 180, 130, 200}});
    mRunway.append({{kAirportCenter.x, kAirportCenter.y - s}, {120, 180, 130, 200}});

    // ILS cones for RWY27 and RWY09
    AppendIlsCone(mIlsCones, kRwy27Threshold, 270.f, kIlsConeLen, kIlsConeHalfAngleDeg, ilsColor);
    AppendIlsCone(mIlsCones, kRwy09Threshold, 90.f, kIlsConeLen, kIlsConeHalfAngleDeg, ilsColor);

    // Waypoint markers: cross (+) for each fix
    constexpr float crossArm = 5.f;
    for (const auto& wp : kWaypoints)
    {
        mWaypoints.append({{wp.x - crossArm, wp.y}, waypointColor});
        mWaypoints.append({{wp.x + crossArm, wp.y}, waypointColor});
        mWaypoints.append({{wp.x, wp.y - crossArm}, waypointColor});
        mWaypoints.append({{wp.x, wp.y + crossArm}, waypointColor});

        sf::Text label(mFont);
        label.setString(std::string(wp.name));
        label.setCharacterSize(9);
        label.setFillColor({80, 150, 90, 200});
        label.setPosition({wp.x + crossArm + 2.f, wp.y - 6.f});
        mLabels.push_back(std::move(label));
    }

    // Runway label (RWY 09/27)
    {
        sf::Text rwy27Label(mFont);
        rwy27Label.setString("27");
        rwy27Label.setCharacterSize(9);
        rwy27Label.setFillColor({80, 150, 90, 180});
        rwy27Label.setPosition({rwy_x0 - 18.f, rwy_y - 14.f});
        mLabels.push_back(std::move(rwy27Label));

        sf::Text rwy09Label(mFont);
        rwy09Label.setString("09");
        rwy09Label.setCharacterSize(9);
        rwy09Label.setFillColor({80, 150, 90, 180});
        rwy09Label.setPosition({rwy_x1 + 4.f, rwy_y - 14.f});
        mLabels.push_back(std::move(rwy09Label));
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
