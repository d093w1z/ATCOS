#include "AircraftShape.hpp"

#include <iomanip>
#include <sstream>

#include "log.hpp"

// Internal → displayed knots (15px/nm at 15× compression)
static constexpr float kToKnots = 15.f;

// Normal / proximity / conflict / selected colours
static const sf::Color kColorNormal{0, 210, 120};
static const sf::Color kColorProximity{255, 200, 50};
static const sf::Color kColorConflict{255, 70, 70};
static const sf::Color kColorSelected{0, 200, 255};

// Velocity vector: shows 8 visual seconds of future travel
static constexpr float kVelVectorSecs = 8.f;

void AircraftShape::Initialize()
{
    if (!mFont.openFromFile("assets/DejaVuSansMono-Bold.ttf"))
        throw std::runtime_error("Failed to load font for AircraftShape");

    mLabel.setFont(mFont);
    mLabel.setCharacterSize(11);

    mRing.setFillColor(sf::Color::Transparent);
    mRing.setRadius(mSize + 4.f);
    sf::FloatRect rb = mRing.getLocalBounds();
    mRing.setOrigin(rb.getCenter());

    mDataBg.setOutlineThickness(0.5f);
}

AircraftShape::AircraftShape(float size, float /*angleDeg*/)
    : mSize(size),
      mBody(sf::PrimitiveType::LineStrip, 5),
      mVelocityVector(sf::PrimitiveType::Lines, 2),
      mLeaderLine(sf::PrimitiveType::Lines, 2),
      mLabel(mFont)
{
    Initialize();
}

AircraftShape::AircraftShape(const AircraftShape& /*other*/) : mLabel(mFont)
{
    Initialize();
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

void AircraftShape::update()
{
    const sf::Vector2f center{GetPosition().Lat, GetPosition().Long};

    // Resolve display colour by priority: conflict > proximity > selected > normal
    sf::Color col;
    if (mConflictFlag)
        col = kColorConflict;
    else if (mProximityFlag)
        col = kColorProximity;
    else if (mSelected)
        col = kColorSelected;
    else
        col = kColorNormal;

    // Trail dots (update every 120 ms using wall clock)
    if (GetSpeed() > 0.f)
    {
        auto now = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - mTrailTimer).count();
        if (ms >= 120)
        {
            sf::CircleShape dot(2.f);
            dot.setOrigin({2.f, 2.f});
            dot.setPosition(center);
            dot.setFillColor({col.r, col.g, col.b, 60});
            mTrail.push_front(dot);
            mTrailTimer = std::chrono::steady_clock::now();
        }
        if (mTrail.size() > 8) mTrail.pop_back();
    }
    else
    {
        mTrail.clear();
    }

    // Diamond blip
    const float s = mSize / 2.f;
    mBody[0].position = center + sf::Vector2f{0.f, -s};
    mBody[1].position = center + sf::Vector2f{s, 0.f};
    mBody[2].position = center + sf::Vector2f{0.f, s};
    mBody[3].position = center + sf::Vector2f{-s, 0.f};
    mBody[4].position = center + sf::Vector2f{0.f, -s};  // close
    for (int i = 0; i < 5; ++i) mBody[i].color = col;

    // Velocity vector (8-second speed arrow)
    const float rad = GetHeading() * 3.14159265f / 180.f;
    const sf::Vector2f dir{std::sin(rad), -std::cos(rad)};
    const sf::Vector2f vecEnd = center + dir * GetSpeed() * kVelVectorSecs;
    mVelocityVector[0] = {center, {col.r, col.g, col.b, 180}};
    mVelocityVector[1] = {vecEnd, {col.r, col.g, col.b, 60}};

    // Selection ring
    mRing.setPosition(center);
    mRing.setOutlineColor({col.r, col.g, col.b, 160});
    mRing.setOutlineThickness(mConflictFlag ? 2.f : 1.f);

    // Data block — offset up-right from blip
    const sf::Vector2f labelOffset{14.f, -52.f};
    const sf::Vector2f labelPos = center + labelOffset;

    mLabel.setString(GetStateLabel());
    mLabel.setFillColor(col);
    mLabel.setPosition(labelPos);
    mLabel.setOrigin({0.f, 0.f});

    // Background box behind label
    sf::FloatRect lb = mLabel.getLocalBounds();
    mDataBg.setSize({lb.size.x + 8.f, lb.size.y + 6.f});
    mDataBg.setPosition({labelPos.x - 4.f, labelPos.y - 2.f});
    mDataBg.setFillColor({8, 12, 20, 195});
    mDataBg.setOutlineColor({col.r, col.g, col.b, 90});

    // Leader line from blip to data block midpoint
    const sf::Vector2f leaderEnd{labelPos.x, labelPos.y + lb.size.y * 0.5f};
    mLeaderLine[0] = {center, {col.r, col.g, col.b, 50}};
    mLeaderLine[1] = {leaderEnd, {col.r, col.g, col.b, 50}};
}

std::string AircraftShape::GetStateLabel() const
{
    std::ostringstream ss;
    const int spd = static_cast<int>(GetSpeed() * kToKnots);
    const int hdg = static_cast<int>(GetHeading());
    const int thdg = static_cast<int>(GetTargetHeading());
    const int fl = static_cast<int>(GetFlightLevel());
    const int tfl = static_cast<int>(GetTargetFlightLevel());

    // Line 1: squawk + type code + WTC
    const auto& perf = GetPerf();
    ss << GetSquawkCode() << " " << perf.icaoCode << "/" << perf.wtcLabel << "\n";

    // Line 2: flight level (with trend arrow) + speed
    ss << "FL" << std::setw(3) << std::setfill('0') << fl;
    if (fl != tfl) ss << (tfl > fl ? "+" : "-") << std::setw(3) << std::setfill('0') << tfl;
    ss << "  " << spd << "kt\n";

    // Line 3: heading (with target) or ILS mode indicator
    const ApproachMode mode = GetApproachMode();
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

void AircraftShape::SetConflictAlert(bool flag)
{
    mConflictFlag = flag;
}

void AircraftShape::SetProximityAlert(bool flag)
{
    mProximityFlag = flag;
}

void AircraftShape::SetWaypoint(float x, float y)
{
    mWaypoint = sf::Vector2f{x, y};
}

void AircraftShape::ClearWaypoint()
{
    mWaypoint.reset();
}

bool AircraftShape::HasWaypoint() const
{
    return mWaypoint.has_value();
}

sf::Vector2f AircraftShape::GetWaypoint() const
{
    return mWaypoint.value_or(sf::Vector2f{});
}

bool AircraftShape::ContainsPoint(const sf::Vector2f& point) const
{
    const sf::Vector2f c = mRing.getPosition();
    const float r = mRing.getRadius();
    const float dx = point.x - c.x;
    const float dy = point.y - c.y;
    return (dx * dx + dy * dy) <= (r * r);
}
