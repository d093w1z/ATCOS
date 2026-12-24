#include "AircraftShape.hpp"

#include <iomanip>
#include <sstream>

#include "UiFont.hpp"
#include "log.hpp"

// Normal / proximity / conflict / selected colours
static const sf::Color kColorNormal{0, 210, 120};
static const sf::Color kColorProximity{255, 200, 50};
static const sf::Color kColorConflict{255, 70, 70};
static const sf::Color kColorSelected{0, 200, 255};

// Speed vector: where the aircraft will be in 2 minutes (a common radar setting)
static constexpr float kVelVectorSecs = 120.f;
// History dots: one per this much distance flown, at most kTrailDots
static constexpr float kTrailSpacingNM = 0.3f;
static constexpr std::size_t kTrailDots = 8;

AircraftShape::AircraftShape(float size)
    : mSize(size),
      mBody(sf::PrimitiveType::LineStrip, 5),
      mVelocityVector(sf::PrimitiveType::Lines, 2),
      mLeaderLine(sf::PrimitiveType::Lines, 2),
      mLabel(UiFont())
{
    mLabel.setCharacterSize(11);

    mRing.setFillColor(sf::Color::Transparent);
    mRing.setRadius(mSize + 4.f);
    sf::FloatRect rb = mRing.getLocalBounds();
    mRing.setOrigin(rb.getCenter());

    mDataBg.setOutlineThickness(0.5f);
}

void AircraftShape::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    for (const auto& dot : mTrail) target.draw(dot, states);
    target.draw(mVelocityVector, states);
    target.draw(mLeaderLine, states);
    target.draw(mDataBg, states);
    target.draw(mLabel, states);
    target.draw(mBody, states);
    if (mSelected) target.draw(mRing, states);
}

void AircraftShape::Sync(const Aircraft& aircraft, Highlight highlight,
                         const ScreenTransform& transform, sf::Vector2f screenSize)
{
    Sync(Blip{aircraft.GetPosition(), aircraft.GetHeading(), aircraft.GetSpeed(),
              StateLabel(aircraft)},
         highlight, transform, screenSize);
}

void AircraftShape::Sync(const Blip& blip, Highlight highlight, const ScreenTransform& transform,
                         sf::Vector2f screenSize)
{
    mSelected = highlight.selected;
    const Vec2 pos = blip.position;
    const sf::Vector2f center = transform.ToScreen(pos);

    // Resolve display colour by priority: conflict > proximity > selected > normal
    sf::Color col;
    if (highlight.conflict)
        col = kColorConflict;
    else if (highlight.proximity)
        col = kColorProximity;
    else if (mSelected)
        col = kColorSelected;
    else
        col = kColorNormal;

    // History trail: drop a dot each time the aircraft has flown kTrailSpacingNM
    if (mTrailWorld.empty() || Distance(mTrailWorld.front(), pos) >= kTrailSpacingNM)
    {
        mTrailWorld.push_front(pos);
        if (mTrailWorld.size() > kTrailDots) mTrailWorld.pop_back();
    }
    mTrail.clear();
    for (const Vec2& p : mTrailWorld)
    {
        sf::CircleShape dot(2.f);
        dot.setOrigin({2.f, 2.f});
        dot.setPosition(transform.ToScreen(p));
        dot.setFillColor({col.r, col.g, col.b, 60});
        mTrail.push_back(dot);
    }

    // Diamond blip
    const float s = mSize / 2.f;
    mBody[0].position = center + sf::Vector2f{0.f, -s};
    mBody[1].position = center + sf::Vector2f{s, 0.f};
    mBody[2].position = center + sf::Vector2f{0.f, s};
    mBody[3].position = center + sf::Vector2f{-s, 0.f};
    mBody[4].position = center + sf::Vector2f{0.f, -s};  // close
    for (int i = 0; i < 5; ++i) mBody[i].color = col;

    // Speed vector
    const sf::Vector2f vecEnd = transform.ToScreen(
        pos + HeadingVector(blip.trackDeg) * DistanceFlown(blip.speedKt, kVelVectorSecs));
    mVelocityVector[0] = {center, {col.r, col.g, col.b, 180}};
    mVelocityVector[1] = {vecEnd, {col.r, col.g, col.b, 60}};

    // Selection ring
    mRing.setPosition(center);
    mRing.setOutlineColor({col.r, col.g, col.b, 160});
    mRing.setOutlineThickness(highlight.conflict ? 2.f : 1.f);

    // Data block: up-right of the blip, flipped left / below so it stays on screen
    // (clear of the HUD bar at the top)
    static constexpr float kGapX = 14.f;
    static constexpr float kAboveY = -52.f;
    static constexpr float kBelowY = 14.f;
    static constexpr float kTopBarHeight = 30.f;

    mLabel.setString(blip.label);
    mLabel.setFillColor(col);
    const sf::FloatRect lb = mLabel.getLocalBounds();

    const bool flipLeft = center.x + kGapX + lb.size.x + 4.f > screenSize.x;
    const bool flipDown = center.y + kAboveY < kTopBarHeight;
    const sf::Vector2f labelPos{flipLeft ? center.x - kGapX - lb.size.x : center.x + kGapX,
                                center.y + (flipDown ? kBelowY : kAboveY)};
    mLabel.setPosition(labelPos);

    // Background box behind label
    mDataBg.setSize({lb.size.x + 8.f, lb.size.y + 6.f});
    mDataBg.setPosition({labelPos.x - 4.f, labelPos.y - 2.f});
    mDataBg.setFillColor({8, 12, 20, 195});
    mDataBg.setOutlineColor({col.r, col.g, col.b, 90});

    // Leader line from blip to data block midpoint
    const sf::Vector2f leaderEnd{flipLeft ? labelPos.x + lb.size.x : labelPos.x,
                                 labelPos.y + lb.size.y * 0.5f};
    mLeaderLine[0] = {center, {col.r, col.g, col.b, 50}};
    mLeaderLine[1] = {leaderEnd, {col.r, col.g, col.b, 50}};
}

std::string AircraftShape::StateLabel(const Aircraft& aircraft)
{
    using ApproachMode = Aircraft::ApproachMode;
    std::ostringstream ss;
    const int spd = static_cast<int>(aircraft.GetSpeed());
    const int hdg = static_cast<int>(aircraft.GetHeading());
    const int thdg = static_cast<int>(aircraft.GetTargetHeading());
    const int fl = static_cast<int>(aircraft.GetFlightLevel());
    const int tfl = static_cast<int>(aircraft.GetTargetFlightLevel());

    // Line 1: squawk + type code + WTC + clearance limit (ARR, or exit fix/level)
    const auto& perf = aircraft.GetPerf();
    const FlightPlan& plan = aircraft.GetFlightPlan();
    ss << (aircraft.GetCallsign().empty() ? aircraft.GetSquawkCode() : aircraft.GetCallsign())
       << " " << perf.icaoCode << "/" << perf.wtcLabel;
    if (plan.IsArrival())
        ss << " ARR";
    else if (!plan.exitFix.empty())
        ss << " >" << plan.exitFix.substr(0, 3) << std::setw(3) << std::setfill('0') << plan.exitFL;
    ss << "\n";

    // Line 2: flight level (with trend arrow) + speed
    ss << "FL" << std::setw(3) << std::setfill('0') << fl;
    if (fl != tfl) ss << (tfl > fl ? "+" : "-") << std::setw(3) << std::setfill('0') << tfl;
    ss << "  " << spd << "kt\n";

    // Line 3: heading (with target) or ILS mode indicator
    const ApproachMode mode = aircraft.GetApproachMode();
    if (mode == ApproachMode::Intercepting)
    {
        ss << "HDG " << std::setw(3) << std::setfill('0') << hdg << " [ILS]";
    }
    else if (mode == ApproachMode::OnGlideslope)
    {
        ss << "ILS  GS  " << spd << "kt";
    }
    else if (mode == ApproachMode::Landed)
    {
        ss << "LANDED";
    }
    else
    {
        ss << "HDG " << std::setw(3) << std::setfill('0') << hdg;
        if (hdg != thdg) ss << "->" << std::setw(3) << std::setfill('0') << thdg;
    }

    return ss.str();
}

bool AircraftShape::ContainsPoint(const sf::Vector2f& point) const
{
    const sf::Vector2f c = mRing.getPosition();
    const float r = mRing.getRadius();
    const float dx = point.x - c.x;
    const float dy = point.y - c.y;
    return (dx * dx + dy * dy) <= (r * r);
}
