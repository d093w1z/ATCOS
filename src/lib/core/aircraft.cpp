#include "aircraft.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

#include "aircraft_type.hpp"
#include "log.hpp"

SquawkCode::SquawkCode(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
    Set(a, b, c, d);
}

SquawkCode::SquawkCode(const std::string& input)
{
    Set(input);
}

SquawkCode::SquawkCode(const char* input)
{
    Set(input);
}

bool SquawkCode::IsValid() const
{
    return IsValid(A, B, C, D);
}

bool SquawkCode::IsValid(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
    return a <= 7 && b <= 7 && c <= 7 && d <= 7;
}

void SquawkCode::Set(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
    if (!IsValid(a, b, c, d))
        throw std::invalid_argument("Invalid squawk code digits (must be in range 0-7)");
    A = a;
    B = b;
    C = c;
    D = d;
}

void SquawkCode::Set(const std::string& input)
{
    if (input.length() != 4 || input.find_first_not_of("01234567") != std::string::npos)
    {
        throw std::invalid_argument(
            "Invalid squawk code digits (there must be 4 digits & must be in range 0-7)");
    }

    A = input[0] - '0';
    B = input[1] - '0';
    C = input[2] - '0';
    D = input[3] - '0';
}

std::string SquawkCode::GetString() const
{
    std::ostringstream oss;
    oss << A << B << C << D;
    return oss.str();
}

int SquawkCode::GetAsInt() const
{
    return A * 1000 + B * 100 + C * 10 + D;
}

std::ostream& operator<<(std::ostream& outs, const SquawkCode& s)
{
    outs << s.A << s.B << s.C << s.D;
    return outs;
}

std::istream& operator>>(std::istream& ins, SquawkCode& s)
{
    std::string input;
    ins >> input;

    try
    {
        s.Set(input);
    }
    catch (const std::exception& e)
    {
        ins.setstate(std::ios::failbit);
    }

    return ins;
}

std::string to_string(const SquawkCode& s)
{
    return s.GetString();
}

bool SquawkCode::operator==(const SquawkCode& other) const
{
    return (A == other.A && B == other.B && C == other.C && D == other.D);
}

bool SquawkCode::operator<(const SquawkCode& other) const
{
    return GetAsInt() < other.GetAsInt();
}

// Below FL100 aircraft fly at most 250 kt
static constexpr float kLowLevelMaxKt = 250.f;
static constexpr float kLowLevelFL = 100.f;

static float step_toward_angle(float current, float target, float maxChange)
{
    float delta = fmodf((target - current + 540.0f), 360.0f) - 180.0f;
    if (fabsf(delta) <= maxChange) return target;
    return WrapHeading(current + (delta > 0.f ? maxChange : -maxChange));
}

static float step_toward(float current, float target, float maxChange)
{
    float delta = target - current;
    if (fabsf(delta) <= maxChange) return target;
    return current + (delta > 0.f ? maxChange : -maxChange);
}

void Aircraft::Update(float dt)
{
    // Autopilot modes set target heading / FL before the flight model runs
    if (mHold)
        UpdateHold(dt);
    else if (mOwnNav)
        UpdateRoute();
    else if (mWaypoint)
        UpdateWaypoint();
    if (!mPlan.exitFix.empty() && !mPlan.passedExitFix) UpdateExitFix();
    if (mApproachMode != ApproachMode::None && mApproachMode != ApproachMode::Landed)
        UpdateILS();

    const AircraftPerformance& perf = GetPerf();
    if (mState.flightLevel < kLowLevelFL && mTargetState.speed > kLowLevelMaxKt)
        mTargetState.speed = kLowLevelMaxKt;
    SetSpeed(step_toward(GetSpeed(), GetTargetSpeed(), perf.accelKtPerSec * dt));

    // Speed-dependent turn rate (bank-angle limited, capped at standard rate)
    const float turnRate =
        ComputeTurnRate(TrueAirspeed(mState.speed, mState.flightLevel), perf.maxBankDeg);
    const float left = std::remainder(GetTargetHeading() - GetHeading(), 360.f);
    if (mTurnDir != 0 && (mOwnNav || mWaypoint || mHold || IsOnLocaliser()))
        mTurnDir = 0;  // navigating again: its own turns
    if (mTurnDir != 0 && left * static_cast<float>(mTurnDir) < 0.f &&
        std::fabs(left) > turnRate * dt)
        SetHeading(GetHeading() + static_cast<float>(mTurnDir) * turnRate * dt);  // long way
    else
    {
        mTurnDir = 0;
        SetHeading(step_toward_angle(GetHeading(), GetTargetHeading(), turnRate * dt));
    }

    // FL stored as float — operate directly to avoid losing fractional progress per frame
    const bool climbing = mTargetState.flightLevel > mState.flightLevel;
    const float fpm = climbing ? perf.climbFpm : perf.descentFpm;
    mState.flightLevel =
        step_toward(mState.flightLevel, mTargetState.flightLevel, fpm / 100.f / 60.f * dt);

    mState.position = mState.position + GroundVelocity() * DistanceFlown(1.f, dt);
}

Vec2 Aircraft::GroundVelocity() const
{
    return HeadingVector(mState.heading) * TrueAirspeed(mState.speed, mState.flightLevel) + mWind;
}

float Aircraft::GetGroundSpeed() const
{
    const Vec2 v = GroundVelocity();
    return std::hypot(v.x, v.y);
}

float Aircraft::GetTrack() const
{
    return BearingDeg({0.f, 0.f}, GroundVelocity());
}

void Aircraft::SteerTrack(float trackDeg)
{
    // Wind correction angle: into the wind blowing across the track
    const Vec2 t = HeadingVector(trackDeg);
    const float cross = mWind.x * t.y - mWind.y * t.x;  // + blows it right of the track
    const float tas = TrueAirspeed(mState.speed, mState.flightLevel);
    if (tas <= 0.f)
    {
        SetTargetHeading(trackDeg);
        return;
    }
    SetTargetHeading(trackDeg - std::asin(std::clamp(cross / tas, -1.f, 1.f)) * kRadToDeg);
}

void Aircraft::UpdateExitFix()
{
    // Counts as overflying the fix within this radius (wider than the DCT arrival radius)
    static constexpr float kFixPassRadiusNM = 1.7f;
    mPlan.passedExitFix = Distance(mState.position, mPlan.exitFixPos) < kFixPassRadiusNM;
}

void Aircraft::SetFlightPlan(FlightPlan plan)
{
    mPlan = std::move(plan);
}

const FlightPlan& Aircraft::GetFlightPlan() const
{
    return mPlan;
}

bool Aircraft::MeetsExitClearance() const
{
    // Within 500 ft of the exit level
    static constexpr float kLevelToleranceFL = 5.f;
    const bool fixOk = mPlan.exitFix.empty() || mPlan.passedExitFix;
    const bool levelOk =
        mPlan.exitFL == 0 ||
        std::fabs(mState.flightLevel - static_cast<float>(mPlan.exitFL)) < kLevelToleranceFL;
    return fixOk && levelOk;
}

// Arrival radius: the fix counts as reached (a direct-to releases, a route goes on)
static constexpr float kArrivalRadiusNM = 1.3f;

void Aircraft::UpdateRoute()
{
    // A fix counts as flown when reached, or when passed close by (it is behind): an FMS
    // flies by a fix rather than circling back to it
    static constexpr float kPassedWithinNM = 3.f;
    const auto flown = [&](const RouteLeg& leg)
    {
        const float d = Distance(mState.position, leg.pos);
        return d < kArrivalRadiusNM ||
               (d < kPassedWithinNM &&
                HeadingDiff(GetTrack(), BearingDeg(mState.position, leg.pos)) > 90.f);
    };
    while (mLeg < mRoute.size() && flown(mRoute[mLeg]))
    {
        ++mLeg;
        if (mLeg < mRoute.size()) ApplyLegConstraints();
    }
    if (mLeg >= mRoute.size())
    {
        // The end of the route is its clearance limit: it holds there, inbound on the
        // course it came in on
        const RouteLeg& limit = mRoute.back();
        const Vec2 from = mRoute.size() > 1 ? mRoute[mRoute.size() - 2].pos : mState.position;
        EnterHold({limit.fix, limit.pos, BearingDeg(from, limit.pos), true,
                   HoldLegSec(mState.flightLevel)});
        return;
    }
    SteerTrack(BearingDeg(mState.position, mRoute[mLeg].pos));
}

float HoldLegSec(float fl)
{
    return fl <= 140.f ? 60.f : 90.f;
}

float HoldMaxSpeedKt(float fl)
{
    return fl <= 140.f ? 230.f : fl <= 200.f ? 240.f : 265.f;
}

void Aircraft::EnterHold(Hold hold)
{
    // A fix on its route counts as flown: RES carries on from the one after
    for (std::size_t i = mLeg; i < mRoute.size(); ++i)
        if (mRoute[i].fix == hold.fix) mLeg = i + 1;
    mHold = std::move(hold);
    mHoldPhase = HoldPhase::ToFix;
    mWaypoint.reset();
    mOwnNav = false;
    if (mApproachMode != ApproachMode::Armed) CancelILS();
    // At or below the holding speed for its level, unless given a speed
    const float limit = std::max(HoldMaxSpeedKt(mState.flightLevel), GetPerf().minSpeedKt);
    if (!mSpeedAssigned && mTargetState.speed > limit) SetTargetSpeed(limit);
}

void Aircraft::TurnToward(float heading, int dir)
{
    const float left = std::fmod(
        dir > 0 ? heading - mState.heading + 720.f : mState.heading - heading + 720.f, 360.f);
    // More than a quarter turn to go: aim a quarter turn on, so it can't turn the short way
    SetTargetHeading(left > 90.f ? mState.heading + static_cast<float>(dir) * 90.f : heading);
}

void Aircraft::UpdateHold(float dt)
{
    const Hold& h = *mHold;
    const int dir = h.rightTurns ? 1 : -1;
    const float outbound = WrapHeading(h.inboundDeg + 180.f);
    const float toFix = BearingDeg(mState.position, h.pos);
    const float dist = Distance(mState.position, h.pos);
    // Over the fix: close, or passing it close by (over the ground: in a crosswind the
    // nose points off the track)
    static constexpr float kOverFixNM = 0.6f;
    const bool overFix = dist < kOverFixNM || (dist < 2.f && HeadingDiff(GetTrack(), toFix) > 90.f);
    // Inbound: the inbound course, cutting in at up to 30° when off it
    const Vec2 u = HeadingVector(h.inboundDeg);
    const Vec2 d = mState.position - h.pos;
    // Abeam or past the fix on the inbound course, however far off it the wind has put it:
    // close to the course it turns outbound as over the fix, else it goes back to the fix
    // and enters again
    const bool pastFix = u.x * d.x + u.y * d.y >= 0.f;
    static constexpr float kOnCourseNM = 1.f;
    const HoldPhase atFix =
        std::fabs(u.x * d.y - u.y * d.x) < kOnCourseNM ? HoldPhase::TurnOut : HoldPhase::ToFix;
    static constexpr float kInterceptDegPerNM = 30.f;
    const float intercept = WrapHeading(
        h.inboundDeg + std::clamp((u.x * d.y - u.y * d.x) * kInterceptDegPerNM, -30.f, 30.f));

    switch (mHoldPhase)
    {
        case HoldPhase::ToFix:
        {
            SteerTrack(toFix);
            if (!overFix) return;
            // The entry, from its heading against the inbound course (for right turns:
            // direct from 110° left to 70° right of it, teardrop beyond 70° right,
            // parallel beyond 110° left; mirrored for left turns)
            const float rel =
                std::remainder(mState.heading - h.inboundDeg, 360.f) * static_cast<float>(dir);
            if (rel >= -110.f && rel <= 70.f)
            {
                mHoldPhase = HoldPhase::TurnOut;
                return;
            }
            mTeardrop = rel > 70.f;
            mHoldPhase = HoldPhase::EntryLeg;
            mHoldTimer = h.legSec;
            return;
        }
        case HoldPhase::EntryLeg:
            // Teardrop: 30° off the outbound heading, into the holding side. Parallel:
            // outbound heading, on the other side.
            SteerTrack(mTeardrop ? outbound - 30.f * static_cast<float>(dir) : outbound);
            mHoldTimer -= dt;
            if (mHoldTimer > 0.f) return;
            mHoldPhase = mTeardrop ? HoldPhase::TurnIn : HoldPhase::ParallelBack;
            return;
        case HoldPhase::ParallelBack:
            // Back the other way round, more than 180°, then to the fix
            if (HeadingDiff(GetTrack(), toFix) > 45.f)
                TurnToward(toFix, -dir);
            else
                SteerTrack(toFix);
            if (overFix) mHoldPhase = HoldPhase::TurnOut;
            return;
        case HoldPhase::TurnOut:
            TurnToward(outbound, dir);
            if (HeadingDiff(mState.heading, outbound) < 5.f)
            {
                mHoldPhase = HoldPhase::Outbound;
                mHoldTimer = h.legSec;
            }
            return;
        case HoldPhase::Outbound:
        {
            // Along the outbound side of the racetrack, a turn's width off the inbound
            // course, cutting back to it when the wind has pushed it off: a fixed outbound
            // track would let each turn's drift add up lap after lap
            const float tas = TrueAirspeed(mState.speed, mState.flightLevel);
            const float turnRate = ComputeTurnRate(tas, GetPerf().maxBankDeg);
            const float widthNM = 2.f * DistanceFlown(tas, 1.f) / (turnRate * kDegToRad);
            const Vec2 side = Vec2{u.y, -u.x} * static_cast<float>(dir);  // the holding side
            const Vec2 off = d - side * widthNM;
            const float out = off.x * side.x + off.y * side.y;  // > 0: too far out
            SteerTrack(outbound +
                       static_cast<float>(dir) * std::clamp(out * kInterceptDegPerNM, -30.f, 30.f));
            mHoldTimer -= dt;
            if (mHoldTimer <= 0.f) mHoldPhase = HoldPhase::TurnIn;
            return;
        }
        case HoldPhase::TurnIn:
            // `intercept` is a track: in a crosswind the heading stays off it by the drift
            if (HeadingDiff(GetTrack(), intercept) > 45.f)
                TurnToward(intercept, dir);
            else
                SteerTrack(intercept);
            if (pastFix)
                mHoldPhase = atFix;  // the wind carried it there in the turn
            else if (HeadingDiff(GetTrack(), intercept) < 10.f)
                mHoldPhase = HoldPhase::Inbound;
            return;
        case HoldPhase::Inbound:
            SteerTrack(intercept);
            if (overFix)
                mHoldPhase = HoldPhase::TurnOut;
            else if (pastFix)
                mHoldPhase = atFix;
            return;
    }
}

void Aircraft::ApplyLegConstraints()
{
    // Descends for the lowest level still ahead, so it gets down in time; slows only for
    // the next fix
    const RouteLeg& leg = mRoute[mLeg];
    for (std::size_t i = mLeg; i < mRoute.size() && !mLevelAssigned; ++i)
        if (mRoute[i].maxFL > 0.f && mRoute[i].maxFL < mTargetState.flightLevel)
            mTargetState.flightLevel = mRoute[i].maxFL;
    if (!mSpeedAssigned && leg.maxSpeedKt > 0.f && leg.maxSpeedKt < mTargetState.speed)
        SetTargetSpeed(std::max(leg.maxSpeedKt, GetPerf().minSpeedKt));
}

void Aircraft::AssignLevel(float fl)
{
    mLevelAssigned = true;
    mTargetState.flightLevel = fl;
}

void Aircraft::AssignSpeed(float kt)
{
    mSpeedAssigned = true;
    SetTargetSpeed(kt);
}

void Aircraft::SetRoute(std::vector<RouteLeg> route)
{
    mRoute = std::move(route);
    mLeg = 0;
    mOwnNav = !mRoute.empty();
    mWaypoint.reset();
    mHold.reset();
    if (mOwnNav) ApplyLegConstraints();
}

const RouteLeg* Aircraft::NextFix() const
{
    return mOwnNav && mLeg < mRoute.size() ? &mRoute[mLeg] : nullptr;
}

std::vector<RouteLeg> Aircraft::RemainingRoute() const
{
    if (mLeg >= mRoute.size()) return {};
    return {mRoute.begin() + static_cast<std::ptrdiff_t>(mLeg), mRoute.end()};
}

bool Aircraft::DirectTo(std::string_view fix)
{
    for (std::size_t i = mLeg; i < mRoute.size(); ++i)
    {
        if (mRoute[i].fix != fix) continue;
        // An ILS clearance waiting to be joined stays; a joined one gives way
        if (mApproachMode != ApproachMode::Armed) CancelILS();
        mWaypoint.reset();
        mHold.reset();
        mLeg = i;
        mOwnNav = true;
        ApplyLegConstraints();
        return true;
    }
    return false;
}

void Aircraft::Reroute(std::vector<RouteLeg> route)
{
    const bool ownNav = mOwnNav;
    mRoute = std::move(route);
    mLeg = 0;
    mOwnNav = ownNav && !mRoute.empty();
    if (mOwnNav) ApplyLegConstraints();
}

bool Aircraft::Resume()
{
    if (mLeg >= mRoute.size()) return false;
    if (mApproachMode != ApproachMode::Armed) CancelILS();
    mWaypoint.reset();
    mHold.reset();
    mOwnNav = true;
    ApplyLegConstraints();
    return true;
}

void Aircraft::UpdateWaypoint()
{
    if (Distance(mState.position, *mWaypoint) < kArrivalRadiusNM)
        mWaypoint.reset();
    else
        SteerTrack(BearingDeg(mState.position, *mWaypoint));
}

namespace
{
// Aircraft position relative to the localiser course
struct CourseOffset
{
    float distToGo;  // along-course distance to the threshold (> 0 before it)
    float cross;     // lateral offset from the centreline (> 0 = right of course)
};

CourseOffset OffsetFromCourse(Vec2 pos, const Aircraft::ILSTarget& ils)
{
    const float rad = ils.localiserHeadingDeg * kDegToRad;
    const float dx = pos.x - ils.thresholdX;
    const float dy = pos.y - ils.thresholdY;
    // Course direction (sin, cos); its right-hand normal is (cos, -sin)
    const float along = dx * std::sin(rad) + dy * std::cos(rad);
    const float cross = dx * std::cos(rad) - dy * std::sin(rad);
    return {-along, cross};
}
}  // namespace

namespace
{
// Closer than this to the threshold (or past it) the ILS can't be cleared any more
constexpr float kMinDistToGoNM = 2.f;

// Inside the capture cone and heading broadly toward the runway
bool CanCapture(const CourseOffset& off, const Aircraft::ILSTarget& ils, float heading)
{
    static constexpr float kMaxInterceptAngleDeg = 90.f;
    return off.distToGo >= kMinDistToGoNM && off.distToGo <= ils.captureRangeNM &&
           std::fabs(off.cross) <= off.distToGo * std::tan(ils.captureHalfAngleDeg * kDegToRad) &&
           HeadingDiff(heading, ils.localiserHeadingDeg) <= kMaxInterceptAngleDeg;
}
}  // namespace

void Aircraft::UpdateILS()
{
    // Localiser tracking: intercept angle proportional to lateral offset
    static constexpr float kInterceptDegPerNM = 22.5f;
    static constexpr float kMaxInterceptDeg = 30.f;
    // Established when nearly on the centreline and course
    static constexpr float kEstablishedCrossNM = 0.33f;
    static constexpr float kEstablishedHeadingDeg = 10.f;
    // Touchdown window
    static constexpr float kTouchdownDistNM = 1.5f;
    static constexpr float kTouchdownCrossNM = 0.5f;
    // Lenient touchdown height: the game "lands" at the end of the touchdown window,
    // and an aircraft slightly high on the glideslope still counts.
    static constexpr float kTouchdownMaxFL = 8.f;

    const ILSTarget ils = *mILSTarget;
    const CourseOffset off = OffsetFromCourse(mState.position, ils);

    // Stabilised by 1000 ft (about 3 NM out): no more than 300 ft above the glideslope
    static constexpr float kStableByNM = 3.f;
    static constexpr float kStableAboveFL = 3.f;
    const bool unstable =
        mApproachMode != ApproachMode::Armed && off.distToGo < kStableByNM &&
        mState.flightLevel > off.distToGo * ils.glideslopeFLPerNM + kStableAboveFL;
    if (off.distToGo < 0.f || unstable)
    {
        // Passed the threshold without landing, or not stable: go around
        GoAround(unstable                                      ? "too high"
                 : mApproachMode == ApproachMode::Armed        ? "never joined the localiser"
                 : mApproachMode == ApproachMode::Intercepting ? "not on the localiser"
                 : mState.flightLevel > kTouchdownMaxFL        ? "too high"
                                                               : "off the centreline");
        return;
    }

    // Armed: keep flying as cleared until the capture cone
    if (mApproachMode == ApproachMode::Armed)
    {
        if (CanCapture(off, ils, mState.heading)) Capture();
        return;
    }

    const float correction =
        std::clamp(off.cross * kInterceptDegPerNM, -kMaxInterceptDeg, kMaxInterceptDeg);
    SteerTrack(ils.localiserHeadingDeg - correction);

    if (mApproachMode == ApproachMode::Intercepting && fabsf(off.cross) < kEstablishedCrossNM &&
        HeadingDiff(GetTrack(), ils.localiserHeadingDeg) < kEstablishedHeadingDeg)
    {
        mApproachMode = ApproachMode::OnGlideslope;
    }

    // Cleared ILS: descend with the glideslope from clearance onward, never climb to meet it
    mTargetState.flightLevel =
        std::min(mTargetState.flightLevel, off.distToGo * ils.glideslopeFLPerNM);

    if (mApproachMode == ApproachMode::OnGlideslope)
    {
        if (off.distToGo < kTouchdownDistNM && fabsf(off.cross) < kTouchdownCrossNM &&
            mState.flightLevel <= kTouchdownMaxFL)
            mApproachMode = ApproachMode::Landed;
    }
}

// ─── Type & ILS accessors ──────────────────────────────────────────────────────

void Aircraft::SetType(AircraftType t)
{
    mType = t;
}

AircraftType Aircraft::GetType() const
{
    return mType;
}

const AircraftPerformance& Aircraft::GetPerf() const
{
    return GetPerformance(mType);
}

Aircraft::IlsCheck Aircraft::CheckIls(const ILSTarget& ils) const
{
    const CourseOffset off = OffsetFromCourse(mState.position, ils);
    const IlsJoin join = off.distToGo < kMinDistToGoNM          ? IlsJoin::Never
                         : CanCapture(off, ils, mState.heading) ? IlsJoin::Now
                                                                : IlsJoin::Later;
    return {join, std::max(0.f, off.distToGo) * ils.glideslopeFLPerNM};
}

bool Aircraft::ArmILS(const ILSTarget& ils)
{
    const CourseOffset off = OffsetFromCourse(mState.position, ils);
    if (off.distToGo < kMinDistToGoNM) return false;
    mILSTarget = ils;
    mApproachMode = ApproachMode::Armed;
    if (CanCapture(off, ils, mState.heading)) Capture();
    return true;
}

void Aircraft::Capture()
{
    mWaypoint.reset();
    mHold.reset();
    mOwnNav = false;
    mApproachMode = ApproachMode::Intercepting;
    // Joining rules: an intercept of at most 30°, from at or below the glideslope
    static constexpr float kMaxInterceptDeg = 30.f;
    static constexpr float kAboveGlideslopeFL = 2.f;  // a little slack
    const CourseOffset off = OffsetFromCourse(mState.position, *mILSTarget);
    const float angle = HeadingDiff(GetTrack(), mILSTarget->localiserHeadingDeg);
    if (angle > kMaxInterceptDeg + 1.f)
        mApproachWarning = "joined the localiser at " + std::to_string(std::lround(angle)) +
                           " degrees, more than 30";
    else if (mState.flightLevel > off.distToGo * mILSTarget->glideslopeFLPerNM + kAboveGlideslopeFL)
        mApproachWarning = "joined above the glideslope";
    // Reduce to approach speed for this aircraft type
    SetTargetSpeed(GetPerf().approachSpeedKt);
}

void Aircraft::AssignHeading(float deg, int turnDir)
{
    mTurnDir = turnDir;
    ClearWaypoint();
    mHold.reset();
    mOwnNav = false;
    if (mApproachMode != ApproachMode::Armed) CancelILS();
    SetTargetHeading(deg);
}

void Aircraft::SetWaypoint(Vec2 point)
{
    CancelILS();
    mHold.reset();
    mOwnNav = false;
    mWaypoint = point;
}

void Aircraft::ClearWaypoint()
{
    mWaypoint.reset();
}

const std::optional<Vec2>& Aircraft::GetWaypoint() const
{
    return mWaypoint;
}

void Aircraft::CancelILS()
{
    mILSTarget.reset();
    mApproachMode = ApproachMode::None;
}

bool Aircraft::IsOnILS() const
{
    return mILSTarget.has_value();
}

bool Aircraft::IsLanded() const
{
    return mApproachMode == ApproachMode::Landed;
}

std::optional<float> Aircraft::GlideslopeFL() const
{
    if (!mILSTarget) return std::nullopt;
    return OffsetFromCourse(mState.position, *mILSTarget).distToGo * mILSTarget->glideslopeFLPerNM;
}

void Aircraft::GoAround(std::string reason)
{
    // Climb to 3000 ft on the runway heading
    static constexpr unsigned int kMissedApproachFL = 30U;
    if (!mILSTarget) return;
    const float runwayHeading = mILSTarget->localiserHeadingDeg;
    mGoAround = std::move(reason);
    CancelILS();
    SetTargetHeading(runwayHeading);
    SetTargetFlightLevel(std::max(GetTargetFlightLevel(), kMissedApproachFL));
}

std::optional<std::string> Aircraft::TakeApproachWarning()
{
    return std::exchange(mApproachWarning, std::nullopt);
}

std::optional<std::string> Aircraft::TakeGoAround()
{
    return std::exchange(mGoAround, std::nullopt);
}

Aircraft::ApproachMode Aircraft::GetApproachMode() const
{
    return mApproachMode;
}

unsigned int Aircraft::GetFlightLevel() const
{
    return static_cast<unsigned int>(std::round(mState.flightLevel));
}

std::string Aircraft::GetSquawkCode() const
{
    return mState.squawkCode.GetString();
}

float Aircraft::GetHeading() const
{
    return mState.heading;
}

float Aircraft::GetSpeed() const
{
    return mState.speed;
}

Vec2 Aircraft::GetPosition() const
{
    return mState.position;
}

float Aircraft::GetTargetHeading() const
{
    return mTargetState.heading;
}

float Aircraft::GetTargetSpeed() const
{
    return mTargetState.speed;
}

void Aircraft::SetSquawkCode(const std::string& inputCode)
{
    mState.squawkCode.Set(inputCode);
}

void Aircraft::SetHeading(float h)
{
    mState.heading = WrapHeading(h);
}

void Aircraft::SetSpeed(float s)
{
    mState.speed = std::max(0.f, s);
}

void Aircraft::SetFlightLevel(unsigned int fl)
{
    mState.flightLevel = static_cast<float>(fl);
}

void Aircraft::SetPosition(float x, float y)
{
    mState.position = {x, y};
}

void Aircraft::SetTargetHeading(float h)
{
    mTargetState.heading = WrapHeading(h);
}

void Aircraft::SetTargetSpeed(float s)
{
    mTargetState.speed = std::max(0.f, s);
}

void Aircraft::SetTargetFlightLevel(unsigned int fl)
{
    mTargetState.flightLevel = static_cast<float>(fl);
}

unsigned int Aircraft::GetTargetFlightLevel() const
{
    return static_cast<unsigned int>(std::round(mTargetState.flightLevel));
}
namespace
{
// Empty strings as "-": the save format is space-separated words
std::string Word(const std::string& s)
{
    return s.empty() ? "-" : s;
}
std::string Unword(const std::string& s)
{
    return s == "-" ? "" : s;
}
}  // namespace

void Aircraft::Save(std::ostream& out) const
{
    const auto precision = out.precision(std::numeric_limits<float>::max_digits10);
    const Vec2 wp = mWaypoint.value_or(Vec2{});
    const ILSTarget ils = mILSTarget.value_or(ILSTarget{});
    out << static_cast<int>(mType) << ' ' << static_cast<int>(mApproachMode) << ' '
        << mState.position.x << ' ' << mState.position.y << ' ' << mState.heading << ' '
        << mState.speed << ' ' << mState.flightLevel << ' ' << mTargetState.heading << ' '
        << mTargetState.speed << ' ' << mTargetState.flightLevel << ' '
        << static_cast<int>(mPlan.kind) << ' ' << mPlan.exitFL << ' ' << mPlan.exitFixPos.x << ' '
        << mPlan.exitFixPos.y << ' ' << mPlan.passedExitFix << ' ' << mWaypoint.has_value() << ' '
        << wp.x << ' ' << wp.y << ' ' << mILSTarget.has_value() << ' ' << ils.localiserHeadingDeg
        << ' ' << ils.thresholdX << ' ' << ils.thresholdY << ' ' << ils.glideslopeFLPerNM << ' '
        << Word(mCallsign) << ' ' << Word(mPlan.exitFix);
    // The route, if any, at the end: saves from before routes stop short of it
    out << " route " << Word(mPlan.entryFix) << ' ' << mLeg << ' ' << mOwnNav << ' '
        << mLevelAssigned << ' ' << mSpeedAssigned << ' ' << mRoute.size();
    for (const RouteLeg& leg : mRoute)
        out << ' ' << leg.fix << ' ' << leg.pos.x << ' ' << leg.pos.y << ' ' << leg.maxFL << ' '
            << leg.maxSpeedKt;
    if (mHold)
        out << " hold " << mHold->fix << ' ' << mHold->pos.x << ' ' << mHold->pos.y << ' '
            << mHold->inboundDeg << ' ' << mHold->rightTurns << ' ' << mHold->legSec << ' '
            << static_cast<int>(mHoldPhase) << ' ' << mHoldTimer << ' ' << mTeardrop;
    out << " plan " << Word(mPlan.origin) << ' ' << Word(mPlan.destination) << ' '
        << static_cast<int>(mPlan.control) << ' ' << mPlan.enteredAt;
    out.precision(precision);
}

std::optional<Aircraft> Aircraft::Load(std::istream& in)
{
    Aircraft a;
    int type = 0;
    int mode = 0;
    int kind = 0;
    bool hasWp = false;
    bool hasIls = false;
    Vec2 wp;
    ILSTarget ils{};
    std::string callsign;
    std::string exitFix;
    in >> type >> mode >> a.mState.position.x >> a.mState.position.y >> a.mState.heading >>
        a.mState.speed >> a.mState.flightLevel >> a.mTargetState.heading >> a.mTargetState.speed >>
        a.mTargetState.flightLevel >> kind >> a.mPlan.exitFL >> a.mPlan.exitFixPos.x >>
        a.mPlan.exitFixPos.y >> a.mPlan.passedExitFix >> hasWp >> wp.x >> wp.y >> hasIls >>
        ils.localiserHeadingDeg >> ils.thresholdX >> ils.thresholdY >> ils.glideslopeFLPerNM >>
        callsign >> exitFix;
    const bool known = type >= 0 && type < static_cast<int>(kAircraftTypeCount) && mode >= 0 &&
                       mode <= static_cast<int>(ApproachMode::Landed) && kind >= 0 &&
                       kind <= static_cast<int>(FlightPlan::Kind::Departure);
    if (!in || !known) return std::nullopt;
    a.mType = static_cast<AircraftType>(type);
    a.mApproachMode = static_cast<ApproachMode>(mode);
    a.mPlan.kind = static_cast<FlightPlan::Kind>(kind);
    if (hasWp) a.mWaypoint = wp;
    if (hasIls) a.mILSTarget = ils;
    // Then optional sections (older saves stop before them): "route ...", "hold ...",
    // "plan ..."
    for (std::string tag; in >> tag;)
    {
        if (tag == "route")
        {
            std::size_t legs = 0;
            static constexpr std::size_t kMaxLegs = 64;
            std::string entry;
            if (!(in >> entry >> a.mLeg >> a.mOwnNav >> a.mLevelAssigned >> a.mSpeedAssigned >>
                  legs) ||
                legs > kMaxLegs || a.mLeg > legs)
                return std::nullopt;
            a.mRoute.resize(legs);
            for (RouteLeg& leg : a.mRoute)
                in >> leg.fix >> leg.pos.x >> leg.pos.y >> leg.maxFL >> leg.maxSpeedKt;
            a.mPlan.entryFix = Unword(entry);
        }
        else if (tag == "hold")
        {
            Hold h;
            int phase = 0;
            in >> h.fix >> h.pos.x >> h.pos.y >> h.inboundDeg >> h.rightTurns >> h.legSec >>
                phase >> a.mHoldTimer >> a.mTeardrop;
            if (phase < 0 || phase > static_cast<int>(HoldPhase::Inbound)) return std::nullopt;
            a.mHoldPhase = static_cast<HoldPhase>(phase);
            a.mHold = h;
        }
        else if (tag == "plan")
        {
            std::string origin, destination;
            int control = 0;
            in >> origin >> destination >> control;
            if (control < 0 || control > static_cast<int>(FlightPlan::Control::Transferred))
                return std::nullopt;
            a.mPlan.origin = Unword(origin);
            a.mPlan.destination = Unword(destination);
            a.mPlan.control = static_cast<FlightPlan::Control>(control);
            if (!(in >> a.mPlan.enteredAt)) in.clear();  // older saves end before it
        }
        else
            return std::nullopt;
        if (!in) return std::nullopt;
    }
    in.clear();  // the end of the line
    a.mCallsign = Unword(callsign);
    a.mPlan.exitFix = Unword(exitFix);
    return a;
}
