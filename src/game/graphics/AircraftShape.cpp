#include "AircraftShape.hpp"
#include "core/conflict_detector.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

#include "Theme.hpp"
#include "UiFont.hpp"
#include "log.hpp"


// Speed vector: where the aircraft will be in 2 minutes (a common radar setting)
static constexpr float kVelVectorSecs = 120.f;
// History dots: one per this much distance flown
static constexpr float kTrailSpacingNM = 0.3f;

AircraftShape::AircraftShape(float size)
    : mSize(size),
      mBody(sf::PrimitiveType::LineStrip, 5),
      mVelocityVector(sf::PrimitiveType::Lines, 2),
      mLeaderLine(sf::PrimitiveType::Lines, 2),
      mFill(sf::PrimitiveType::TriangleFan),
      mOuter(sf::PrimitiveType::LineStrip),
      mLabel(UiFont())
{
    mRing.setFillColor(sf::Color::Transparent);
    mSepRing.setFillColor(sf::Color::Transparent);
    mSepRing.setPointCount(64);
    mDataBg.setOutlineThickness(0.5f);
}

void AircraftShape::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (mShowSepRing) target.draw(mSepRing, states);
    for (const auto& dot : mTrail) target.draw(dot, states);
    target.draw(mVelocityVector, states);
    target.draw(mLeaderLine, states);
    target.draw(mDataBg, states);
    target.draw(mLabel, states);
    target.draw(mFill, states);
    target.draw(mBody, states);
    target.draw(mOuter, states);
    if (mSelected) target.draw(mRing, states);
}

void AircraftShape::Sync(const Aircraft& aircraft, Highlight highlight,
                         const ScreenTransform& transform)
{
    Sync(Blip{aircraft.GetPosition(), aircraft.GetHeading(), aircraft.GetSpeed(),
              StateLabel(aircraft, highlight.selected)},
         highlight, transform);
}

void AircraftShape::Sync(const Blip& blip, Highlight highlight, const ScreenTransform& transform)
{
    mSelected = highlight.selected;
    const float size = theme::Px(mSize);  // blip, at the UI scale
    const Vec2 pos = blip.position;
    const sf::Vector2f center = transform.ToScreen(pos);

    // Resolve display colour by priority: conflict > proximity > selected > normal
    sf::Color col;
    if (highlight.conflict)
        col = theme::kAlert;
    else if (highlight.proximity)
        col = theme::kWarning;
    else if (mSelected)
        col = theme::kSelected;
    else
        col = theme::kGood;

    // History trail: drop a dot each time the aircraft has flown kTrailSpacingNM
    if (mTrailWorld.empty() || Distance(mTrailWorld.front(), pos) >= kTrailSpacingNM)
        mTrailWorld.push_front(pos);
    while (mTrailWorld.size() > mTrailDots) mTrailWorld.pop_back();
    mTrail.clear();
    for (const Vec2& p : mTrailWorld)
    {
        const float r = theme::Px(2.f);
        sf::CircleShape dot(r);
        dot.setOrigin({r, r});
        dot.setPosition(transform.ToScreen(p));
        dot.setFillColor({col.r, col.g, col.b, 60});
        mTrail.push_back(dot);
    }

    // Diamond blip
    const float s = size / 2.f;
    mBody[0].position = center + sf::Vector2f{0.f, -s};
    mBody[1].position = center + sf::Vector2f{s, 0.f};
    mBody[2].position = center + sf::Vector2f{0.f, s};
    mBody[3].position = center + sf::Vector2f{-s, 0.f};
    mBody[4].position = center + sf::Vector2f{0.f, -s};  // close
    for (int i = 0; i < 5; ++i) mBody[i].color = col;
    mFill.clear();
    mOuter.clear();
    if (highlight.conflict)
        for (int i = 0; i < 4; ++i) mFill.append({mBody[i].position, col});
    else if (highlight.proximity)
        for (int i = 0; i < 5; ++i)
            mOuter.append({center + (mBody[i].position - center) * 2.f, col});

    // Speed vector
    const sf::Vector2f vecEnd = transform.ToScreen(
        pos + HeadingVector(blip.trackDeg) * DistanceFlown(blip.speedKt, kVelVectorSecs));
    mVelocityVector[0] = {center, {col.r, col.g, col.b, 180}};
    mVelocityVector[1] = {vecEnd, {col.r, col.g, col.b, 60}};

    // Selection ring
    const float ringR = size + theme::Px(4.f);
    mRing.setRadius(ringR);
    mRing.setOrigin({ringR, ringR});
    mRing.setPosition(center);
    mRing.setOutlineColor({col.r, col.g, col.b, 160});
    mRing.setOutlineThickness(highlight.conflict ? 2.f : 1.f);

    mShowSepRing = highlight.conflict || highlight.proximity;
    const float sepR = SeparationMinima{}.horizontal / 2.f * transform.pxPerNM;
    mSepRing.setRadius(sepR);
    mSepRing.setOrigin({sepR, sepR});
    mSepRing.setPosition(center);
    mSepRing.setOutlineColor({col.r, col.g, col.b, 110});
    mSepRing.setOutlineThickness(1.f);

    // In conflict the data block says so too, at the end of its first line
    std::string label = blip.label;
    if (highlight.conflict) label.insert(std::min(label.find('\n'), label.size()), " CNF");
    mLabel.setString(label);
    mLabel.setCharacterSize(theme::TextPx(mLabelPx));
    mLabel.setFillColor(col);
    const sf::FloatRect lb = mLabel.getLocalBounds();
    mBlockSize = {lb.size.x + theme::Px(8.f), lb.size.y + theme::Px(6.f)};
    mCenter = center;
    mDataBg.setFillColor(theme::Alpha(theme::kPanel, 195));
    mDataBg.setOutlineColor({col.r, col.g, col.b, 90});
    mLeaderLine[0].color = mLeaderLine[1].color = {col.r, col.g, col.b, 50};
    PlaceBlock(mSlot);
}

// Data block spots around the blip, the usual up-right one first: near the blip in
// the four diagonals, then the same pushed further out on a longer leader line
static constexpr int kSlots = 8;

void AircraftShape::PinBlock(sf::Vector2f topLeft)
{
    mPinned = topLeft - mCenter;
    PlaceBlock(mSlot);
}

sf::FloatRect AircraftShape::BlockRect(int slot) const
{
    if (mPinned) return {mCenter + *mPinned, mBlockSize};
    const float kGapX = theme::Px(10.f);
    const float kGapY = theme::Px(10.f);
    const float kFar = theme::Px(28.f);
    const float reach = slot < 4 ? 0.f : kFar;
    const bool left = (slot % 4) == 1 || (slot % 4) == 3;
    const bool below = (slot % 4) >= 2;
    const float x = left ? mCenter.x - kGapX - reach - mBlockSize.x : mCenter.x + kGapX + reach;
    const float y = below ? mCenter.y + kGapY + reach : mCenter.y - kGapY - reach - mBlockSize.y;
    return {{x, y}, mBlockSize};
}

void AircraftShape::PlaceBlock(int slot)
{
    mSlot = slot;
    const sf::FloatRect box = BlockRect(slot);
    mDataBg.setSize(box.size);
    mDataBg.setPosition(box.position);
    mLabel.setPosition(box.position + sf::Vector2f{theme::Px(4.f), theme::Px(2.f)});

    // Leader line from the blip to the nearest corner of the block
    const bool left = box.position.x < mCenter.x;
    const bool below = box.position.y > mCenter.y;
    mLeaderLine[0].position = mCenter;
    mLeaderLine[1].position = {left ? box.position.x + box.size.x : box.position.x,
                               below ? box.position.y : box.position.y + box.size.y};
}

void AircraftShape::Declutter(const std::vector<AircraftShape*>& shapes, sf::FloatRect area)
{
    static constexpr float kOffScreenCost = 1000.f;
    static constexpr float kBlockCost = 10.f;  // per overlapping block, plus overlap area
    static constexpr float kBlipCost = 4.f;    // per covered blip

    std::vector<AircraftShape*> order(shapes);
    std::stable_partition(order.begin(), order.end(),
                          [](const AircraftShape* s) { return s->mSelected; });

    std::vector<sf::FloatRect> placed;
    placed.reserve(order.size());
    const auto cost = [&](const AircraftShape* self, const sf::FloatRect& box)
    {
        float c = 0.f;
        if (box.findIntersection(area) != box) c += kOffScreenCost;
        for (const sf::FloatRect& other : placed)
            if (const auto hit = box.findIntersection(other))
                c += kBlockCost + hit->size.x * hit->size.y / 100.f;
        for (const AircraftShape* s : shapes)
        {
            const sf::Vector2f r{theme::Px(s->mSize), theme::Px(s->mSize)};
            if (s != self && box.findIntersection({s->mCenter - r, r * 2.f})) c += kBlipCost;
        }
        return c;
    };

    for (AircraftShape* shape : order)
    {
        if (shape->mPinned)
        {
            placed.push_back(shape->BlockRect(shape->mSlot));
            continue;
        }
        // The current spot goes first, so a block only moves for a strictly better one
        int best = shape->mSlot;
        float bestCost = cost(shape, shape->BlockRect(best));
        for (int slot = 0; slot < kSlots && bestCost > 0.f; ++slot)
        {
            const float c = cost(shape, shape->BlockRect(slot));
            if (c < bestCost)
            {
                best = slot;
                bestCost = c;
            }
        }
        if (best != shape->mSlot) shape->PlaceBlock(best);
        placed.push_back(shape->BlockRect(best));
    }
}

std::string AircraftShape::StateLabel(const Aircraft& aircraft, bool full)
{
    using ApproachMode = Aircraft::ApproachMode;
    std::ostringstream ss;
    const int spd = static_cast<int>(aircraft.GetSpeed());
    const int hdg = static_cast<int>(aircraft.GetHeading());
    const int thdg = static_cast<int>(aircraft.GetTargetHeading());
    const int fl = static_cast<int>(aircraft.GetFlightLevel());
    const int tfl = static_cast<int>(aircraft.GetTargetFlightLevel());

    // Line 1: squawk or callsign, type code + WTC (full block), clearance limit (ARR, or
    // exit fix/level)
    const auto& perf = aircraft.GetPerf();
    const FlightPlan& plan = aircraft.GetFlightPlan();
    ss << (aircraft.GetCallsign().empty() ? aircraft.GetSquawkCode() : aircraft.GetCallsign());
    if (full) ss << " " << perf.icaoCode << "/" << perf.wtcLabel;
    if (plan.IsArrival())
        ss << " ARR";
    else if (!plan.exitFix.empty())
        ss << " >" << plan.exitFix.substr(0, 3) << std::setw(3) << std::setfill('0') << plan.exitFL;
    ss << "\n";

    // Line 2: flight level (with trend arrow) + speed
    ss << "FL" << std::setw(3) << std::setfill('0') << fl;
    if (fl != tfl) ss << (tfl > fl ? "+" : "-") << std::setw(3) << std::setfill('0') << tfl;
    ss << "  " << spd << "kt";
    const ApproachMode mode = aircraft.GetApproachMode();
    if (!full)
    {
        if (mode == ApproachMode::Armed) ss << " ARM";
        if (mode == ApproachMode::Intercepting || mode == ApproachMode::OnGlideslope) ss << " ILS";
        return ss.str();
    }
    ss << "\n";

    // Line 3: heading (with target) or ILS mode indicator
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
        if (mode == ApproachMode::Armed) ss << " [ARM]";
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

bool AircraftShape::BlockContains(const sf::Vector2f& point) const
{
    return mDataBg.getGlobalBounds().contains(point);
}
