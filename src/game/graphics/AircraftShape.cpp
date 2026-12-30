#include "AircraftShape.hpp"
#include "core/conflict_detector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>

#include "Theme.hpp"
#include "UiFont.hpp"
#include "log.hpp"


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
}

void AircraftShape::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (mShowSepRing) target.draw(mSepRing, states);
    for (const auto& dot : mTrail) target.draw(dot, states);
    target.draw(mVelocityVector, states);
    target.draw(mLeaderLine, states);
    target.draw(mLabel, states);
    target.draw(mFill, states);
    target.draw(mBody, states);
    target.draw(mOuter, states);
    if (mSelected) target.draw(mRing, states);
}

void AircraftShape::Sync(const Aircraft& aircraft, Highlight highlight,
                         const ScreenTransform& transform, const Airspace* airspace)
{
    Sync(Blip{aircraft.GetPosition(), aircraft.GetTrack(), aircraft.GetGroundSpeed(),
              StateLabel(aircraft, highlight.selected || highlight.expanded, airspace), true},
         highlight, transform);
}

void AircraftShape::Sync(const Blip& blip, Highlight highlight, const ScreenTransform& transform)
{
    mSelected = highlight.selected;
    const float size = theme::Px(mSize);  // blip, at the UI scale
    const Vec2 pos = blip.position;
    const sf::Vector2f center = transform.ToScreen(pos);

    // Resolve display colour by priority: conflict > proximity > selected > whose it is
    // (ours green, incoming white, handed on grey)
    sf::Color col;
    if (highlight.conflict)
        col = theme::kAlert;
    else if (highlight.proximity)
        col = theme::kWarning;
    else if (mSelected)
        col = theme::kSelected;
    else if (highlight.transferred)
        col = theme::kUnconcerned;
    else if (highlight.pending)
        col = theme::kText;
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
        pos + HeadingVector(blip.trackDeg) * DistanceFlown(blip.speedKt, mVectorSecs));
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

    // A safety net alert says so too, on a line of its own above the fields
    const std::string label = (highlight.alert.empty() ? "" : highlight.alert + "\n") + blip.label;
    mAlertLine = !highlight.alert.empty();
    mEditable = blip.editable;
    mLabel.setString(sf::String::fromUtf8(label.begin(), label.end()));
    mLabel.setCharacterSize(theme::TextPx(mLabelPx));
    mLabel.setFillColor(col);
    // Text only, as on a real scope: a dark halo keeps it readable over map lines
    mLabel.setOutlineColor(theme::kBackground);
    mLabel.setOutlineThickness(theme::Px(2.f));
    const sf::FloatRect lb = mLabel.getLocalBounds();
    mBlockSize = {lb.size.x + theme::Px(4.f), lb.size.y + theme::Px(4.f)};
    mCenter = center;
    mLeaderLine[0].color = mLeaderLine[1].color = {col.r, col.g, col.b, 140};
    PlaceBlock(mSlot);
}

// Data block spots: a leader line in one of 8 directions, clockwise from up-right (the
// usual spot), short or long; the block sits on the leader's end
static constexpr int kDirections = 8;
static constexpr int kSlots = kDirections * 2;
static constexpr std::array<sf::Vector2i, kDirections> kDirection{
    {{1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}}};

void AircraftShape::PinBlock(sf::Vector2f topLeft)
{
    mPinned = topLeft - mCenter;
    PlaceBlock(mSlot);
}

void AircraftShape::TurnLeader(int dir)
{
    mPinned.reset();
    mLeaderSet = true;
    const int far = mSlot >= kDirections ? kDirections : 0;
    PlaceBlock(far + ((mSlot % kDirections) + dir + kDirections) % kDirections);
}

void AircraftShape::SetLeaderLong(bool isLong)
{
    mPinned.reset();
    mLeaderSet = true;
    PlaceBlock(mSlot % kDirections + (isLong ? kDirections : 0));
}

sf::Vector2f AircraftShape::LeaderEnd(int slot) const
{
    const sf::Vector2i d = kDirection[static_cast<std::size_t>(slot % kDirections)];
    const float length = theme::Px(slot < kDirections ? 14.f : 36.f);
    const float diagonal = d.x != 0 && d.y != 0 ? 0.75f : 1.f;
    return mCenter + sf::Vector2f(d) * length * diagonal;
}

sf::FloatRect AircraftShape::BlockRect(int slot) const
{
    if (mPinned) return {mCenter + *mPinned, mBlockSize};
    const sf::Vector2i d = kDirection[static_cast<std::size_t>(slot % kDirections)];
    const sf::Vector2f end = LeaderEnd(slot);
    const sf::Vector2f size = mBlockSize;
    const float x = d.x > 0 ? end.x : d.x < 0 ? end.x - size.x : end.x - size.x / 2.f;
    const float y = d.y > 0 ? end.y : d.y < 0 ? end.y - size.y : end.y - size.y / 2.f;
    return {{x, y}, size};
}

void AircraftShape::PlaceBlock(int slot)
{
    mSlot = slot;
    const sf::FloatRect box = BlockRect(slot);
    mBlock = box;
    mLabel.setPosition(box.position + sf::Vector2f{theme::Px(2.f), theme::Px(2.f)} -
                       mLabel.getLocalBounds().position);

    // Leader line from the blip to the block: its end, or a pinned block's nearest corner
    mLeaderLine[0].position = mCenter;
    if (mPinned)
        mLeaderLine[1].position = {
            std::clamp(mCenter.x, box.position.x, box.position.x + box.size.x),
            std::clamp(mCenter.y, box.position.y, box.position.y + box.size.y)};
    else
        mLeaderLine[1].position = LeaderEnd(slot);
}

void AircraftShape::Declutter(const std::vector<AircraftShape*>& shapes, sf::FloatRect area,
                              float dt, const std::vector<sf::FloatRect>& labels)
{
    static constexpr float kOffScreenCost = 1000.f;
    static constexpr float kBlockCost = 10.f;  // per overlapping block, plus overlap area
    static constexpr float kBlipCost = 4.f;    // per covered blip
    static constexpr float kLabelCost = 2.f;   // per covered map label
    static constexpr float kFarCost = 0.5f;    // a long leader only when it helps
    // A block overlapping something waits this long before moving, so blocks don't hop
    // about as traffic passes; one off the scope moves at once
    static constexpr float kSettleSecs = 1.f;

    std::vector<AircraftShape*> order(shapes);
    std::stable_partition(order.begin(), order.end(),
                          [](const AircraftShape* s) { return s->mSelected; });

    std::vector<sf::FloatRect> placed;
    placed.reserve(order.size());
    const auto cost = [&](const AircraftShape* self, int slot)
    {
        const sf::FloatRect box = self->BlockRect(slot);
        float c = slot >= kDirections ? kFarCost : 0.f;
        if (box.findIntersection(area) != box) c += kOffScreenCost;
        for (const sf::FloatRect& other : placed)
            if (const auto hit = box.findIntersection(other))
                c += kBlockCost + hit->size.x * hit->size.y / 100.f;
        for (const AircraftShape* s : shapes)
        {
            const sf::Vector2f r{theme::Px(s->mSize), theme::Px(s->mSize)};
            if (s != self && box.findIntersection({s->mCenter - r, r * 2.f})) c += kBlipCost;
        }
        for (const sf::FloatRect& label : labels)
            if (box.findIntersection(label)) c += kLabelCost;
        return c;
    };

    for (AircraftShape* shape : order)
    {
        if (!shape->mPinned && !shape->mLeaderSet)
        {
            const float now = cost(shape, shape->mSlot);
            const float clear = shape->mSlot >= kDirections ? kFarCost : 0.f;
            shape->mOverlapSecs = now > clear ? shape->mOverlapSecs + dt : 0.f;
            if (now >= kOffScreenCost || shape->mOverlapSecs >= kSettleSecs)
            {
                // The current spot goes first, so a block only moves for a strictly better one
                int best = shape->mSlot;
                float bestCost = now;
                for (int slot = 0; slot < kSlots && bestCost > 0.f; ++slot)
                    if (const float c = cost(shape, slot); c < bestCost)
                    {
                        best = slot;
                        bestCost = c;
                    }
                shape->mOverlapSecs = 0.f;
                if (best != shape->mSlot) shape->PlaceBlock(best);
            }
        }
        placed.push_back(shape->BlockRect(shape->mSlot));
    }
}

// Fixed fields, so a block keeps its width as the values change (the font is monospace):
//   BAW81CB ARR        callsign, then ARR / ARM / ILS for an arrival, else its exit fix
//   063↓040 26         level (100s of ft), trend, cleared level while different, GS / 10
//   H250   S180 A320/M full block: heading (or >FIX: route or direct-to), speed, type/wake
std::string AircraftShape::StateLabel(const Aircraft& aircraft, bool full, const Airspace* airspace)
{
    using ApproachMode = Aircraft::ApproachMode;
    const auto three = [](int v)
    {
        std::ostringstream n;
        n << std::setw(3) << std::setfill('0') << std::clamp(v, 0, 999);
        return n.str();
    };
    const FlightPlan& plan = aircraft.GetFlightPlan();
    const ApproachMode mode = aircraft.GetApproachMode();
    std::ostringstream ss;

    // Line 1: who, and what it wants
    ss << std::left << std::setw(7)
       << (aircraft.GetCallsign().empty() ? aircraft.GetSquawkCode() : aircraft.GetCallsign())
       << std::right << ' ';
    if (mode == ApproachMode::Landed)
        ss << "LND";
    else if (mode == ApproachMode::Armed)
        ss << "ARM";
    else if (mode == ApproachMode::Intercepting || mode == ApproachMode::OnGlideslope)
        ss << "ILS";
    else if (plan.IsArrival())
        ss << "ARR";
    else if (!plan.exitFix.empty())
    {
        ss << plan.exitFix.substr(0, 3);
        if (full) ss << three(static_cast<int>(plan.exitFL));
    }

    // Line 2: level, trend and cleared level, groundspeed in tens of knots
    const int fl = static_cast<int>(aircraft.GetFlightLevel());
    const int cfl = static_cast<int>(aircraft.GetTargetFlightLevel());
    // (line 1 sets the block's width, so leaving out the cleared level doesn't change it)
    ss << '\n' << three(fl);
    if (cfl != fl) ss << (cfl > fl ? "\u2191" : "\u2193") << three(cfl);
    ss << ' ' << std::setw(2) << std::setfill('0')
       << std::clamp(static_cast<int>(std::lround(aircraft.GetGroundSpeed() / 10.f)), 0, 99);
    if (!full) return ss.str();

    // Line 3: what it was told: its own route's next fix, a direct-to, or a heading; speed
    ss << '\n';
    const auto field = [&](const std::string& text)
    { ss << std::left << std::setfill(' ') << std::setw(7) << text.substr(0, 6) << std::right; };
    const Waypoint* fix = nullptr;
    if (const auto& wp = aircraft.GetWaypoint(); wp && airspace)
        for (const auto* list : {&airspace->fixes, &airspace->points})
            for (const Waypoint& f : *list)
                if (Distance({f.x, f.y}, *wp) < 0.01f) fix = &f;
    if (const RouteLeg* next = aircraft.NextFix())
        field('>' + next->fix);
    else if (aircraft.IsHolding())
        field("HOLD");
    else if (fix)
        field('>' + fix->name);
    else if (aircraft.GetWaypoint())
        field(">DCT");
    else
        field('H' + three(static_cast<int>(std::lround(aircraft.GetTargetHeading())) % 360));
    ss << "S" << three(static_cast<int>(std::lround(aircraft.GetTargetSpeed()))) << ' '
       << aircraft.GetPerf().icaoCode << '/' << aircraft.GetPerf().wtcLabel;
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
    return mBlock.contains(point);
}

std::optional<AircraftShape::Field> AircraftShape::FieldAt(const sf::Vector2f& point) const
{
    if (!mEditable || !mBlock.contains(point)) return std::nullopt;
    // StateLabel's lines: callsign; "level[trend cleared] gs"; "Hhdg Sspd type"
    const sf::String text = mLabel.getString();
    std::vector<std::size_t> starts{0};
    for (std::size_t i = 0; i < text.getSize(); ++i)
        if (text[i] == U'\n') starts.push_back(i + 1);
    starts.push_back(text.getSize() + 1);
    const float lineHeight = mLabel.getFont().getLineSpacing(mLabel.getCharacterSize());
    // Characters [from, to) of line `line` (counted from the callsign) hold `point`
    const auto hit = [&](std::size_t line, std::size_t from, std::size_t to)
    {
        line += mAlertLine ? 1 : 0;
        if (line + 1 >= starts.size()) return false;
        const std::size_t begin = starts[line];
        const std::size_t end = starts[line + 1] - 1;
        if (begin + from >= end) return false;
        const sf::Vector2f a = mLabel.findCharacterPos(begin + from);
        const sf::Vector2f b = mLabel.findCharacterPos(std::min(begin + to, end));
        return point.x >= a.x && point.x < b.x && point.y >= a.y && point.y < a.y + lineHeight;
    };
    const auto lineLength = [&](std::size_t line)
    {
        line += mAlertLine ? 1 : 0;
        return line + 1 < starts.size() ? starts[line + 1] - 1 - starts[line] : 0;
    };
    const std::size_t level = lineLength(1);
    if (hit(1, 0, level - 3)) return Field::Level;  // up to the space before the speed
    if (hit(1, level - 2, level)) return Field::Speed;
    if (hit(2, 0, 6)) return Field::Heading;
    if (hit(2, 7, 11)) return Field::Speed;
    return std::nullopt;
}
