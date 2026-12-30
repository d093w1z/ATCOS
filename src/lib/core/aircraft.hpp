#pragma once
#include <iostream>
#include <optional>
#include <string>

#include "aircraft_type.hpp"
#include "geometry.hpp"
#include "airspace.hpp"

class SquawkCode
{
   private:
    unsigned int A = 0, B = 0, C = 0, D = 0;

   public:
    SquawkCode() = default;

    SquawkCode(const std::string& input);

    SquawkCode(const char* input);

    SquawkCode(unsigned int a, unsigned int b, unsigned int c, unsigned int d);

    [[nodiscard]] bool IsValid() const;

    [[nodiscard]] static bool IsValid(unsigned int a, unsigned int b, unsigned int c,
                                      unsigned int d);

    void Set(unsigned int a, unsigned int b, unsigned int c, unsigned int d);

    void Set(const std::string& input);

    [[nodiscard]] std::string GetString() const;

    [[nodiscard]] int GetAsInt() const;

    bool operator==(const SquawkCode& other) const;
    bool operator<(const SquawkCode& other) const;

    friend std::ostream& operator<<(std::ostream& outs, const SquawkCode& s);

    friend std::istream& operator>>(std::istream& ins, SquawkCode& s);

    friend std::string to_string(const SquawkCode& s);
};

struct AircraftState
{
    SquawkCode squawkCode;
    float speed = 0;        // knots
    float heading = 0;      // degrees, [0, 360)
    float flightLevel = 0;  // float for smooth interpolation; exposed as uint via the API
    Vec2 position;          // world NM
};

struct AircraftTargetState
{
    float speed = 0;
    float heading = 0;
    float flightLevel = 0;
};

// A holding pattern: a racetrack with one end over `pos`, flown inbound on `inboundDeg`
// to the fix, then a 180° turn (right by default), an outbound leg of `legSec`, and a turn
// back in
struct Hold
{
    std::string fix;
    Vec2 pos;
    float inboundDeg = 0.f;
    bool rightTurns = true;
    float legSec = 60.f;
};

// ICAO holding: 1-minute legs at or below FL140, 1.5 minutes above; speed limits by level
[[nodiscard]] float HoldLegSec(float fl);
[[nodiscard]] float HoldMaxSpeedKt(float fl);

// What the controller must do with an aircraft before it leaves the sector
struct FlightPlan
{
    enum class Kind
    {
        Overflight,
        Arrival,
        Departure
    };
    Kind kind = Kind::Overflight;
    // Overflights and departures: leave the sector over this fix at this level.
    // Empty / 0 = unconstrained.
    std::string exitFix;
    Vec2 exitFixPos;  // where exitFix is
    unsigned int exitFL = 0;
    bool passedExitFix = false;  // set by the aircraft as it flies over exitFix
    std::string entryFix;        // arrivals: the gate it came in by (its route starts there)
    std::string origin, destination;  // ICAO codes; empty when not known

    // Whose it is: the last sector's until accepted (Pending), ours (Assumed), then the
    // next sector's or tower's (Transferred)
    enum class Control
    {
        Pending,
        Assumed,
        Transferred
    };
    Control control = Control::Assumed;
    float enteredAt = 0.f;  // game seconds when it came onto the scope

    [[nodiscard]] bool IsArrival() const { return kind == Kind::Arrival; }
};

// One aircraft's flight model and autopilot. A plain value type: copy it to predict
// its future path.
class Aircraft
{
   public:
    // Armed: cleared for the ILS, flying its heading (or direct-to) until it reaches the
    // capture cone; then Intercepting the localiser, then OnGlideslope down to Landed
    enum class ApproachMode
    {
        None,
        Armed,
        Intercepting,
        OnGlideslope,
        Landed
    };

    struct ILSTarget
    {
        float localiserHeadingDeg;    // heading aircraft fly on approach
        float thresholdX, thresholdY; // touchdown point (NM)
        float glideslopeFLPerNM;      // FL per NM from threshold (3.18 for a 3° slope)
        float captureRangeNM = kIlsCaptureRangeNM;
        float captureHalfAngleDeg = kIlsCaptureHalfAngleDeg;
    };

    // Advance the autopilot and flight model by dt simulated seconds
    void Update(float dt);

    void SetFlightPlan(FlightPlan plan);
    [[nodiscard]] const FlightPlan& GetFlightPlan() const;
    void SetControl(FlightPlan::Control control)
    {
        mPlan.control = control;
    }
    // Overflight leaving now would meet its plan: over the exit fix, at the exit level
    [[nodiscard]] bool MeetsExitClearance() const;

    // Aircraft type and performance
    void SetType(AircraftType t);
    [[nodiscard]] AircraftType GetType() const;
    [[nodiscard]] const AircraftPerformance& GetPerf() const;

    // Controller instruction: fly this heading, cancelling any direct-to, and an ILS
    // clearance unless it is only armed (a heading to join the localiser keeps it).
    // `turnDir` -1 / +1: turn left / right onto it, the long way round if need be; 0: the
    // shorter way
    void AssignHeading(float deg, int turnDir = 0);

    // Controller level and speed: from then on route constraints leave them alone
    void AssignLevel(float fl);
    void AssignSpeed(float kt);

    // Own navigation along a route: it steers for each fix in turn, descending for the
    // lowest level constraint ahead and slowing for the next fix's speed (unless given a
    // level or speed). The last fix is its clearance limit: it holds there, inbound on
    // the last leg's course. A heading or a direct-to off the route stops it.
    void SetRoute(std::vector<RouteLeg> route);
    [[nodiscard]] const std::vector<RouteLeg>& GetRoute() const
    {
        return mRoute;
    }
    [[nodiscard]] bool IsOwnNav() const
    {
        return mOwnNav;
    }
    [[nodiscard]] bool IsLevelAssigned() const
    {
        return mLevelAssigned;
    }
    // Holding: to the fix, the entry its heading calls for (direct, parallel or teardrop),
    // then round the racetrack until given a heading, a direct-to, RES (on along its
    // route, if the fix was on it) or the ILS (it joins from the hold)
    void EnterHold(Hold hold);
    [[nodiscard]] bool IsHolding() const
    {
        return mHold.has_value();
    }
    [[nodiscard]] const std::optional<Hold>& GetHold() const
    {
        return mHold;
    }
    // The fix it is flying to on its own (nullptr when not), and the ones after it
    [[nodiscard]] const RouteLeg* NextFix() const;
    [[nodiscard]] std::vector<RouteLeg> RemainingRoute() const;
    // Direct to `fix` if it is still ahead on the route, then on along it; false if not
    bool DirectTo(std::string_view fix);
    // Back on the route, to its next fix; false when none is left
    bool Resume();
    // A new route (the runway changed) from its first fix, flown on its own only if it was
    // flying the old one on its own
    void Reroute(std::vector<RouteLeg> route);

    // Direct-to: steer toward a point until within arrival radius. Cancels ILS.
    void SetWaypoint(Vec2 point);
    void ClearWaypoint();
    [[nodiscard]] const std::optional<Vec2>& GetWaypoint() const;

    // ILS approach: accepted anywhere ahead of the runway (false, and nothing changes,
    // when the aircraft is past it). Inside the capture cone and heading roughly toward the
    // runway it starts intercepting at once; otherwise it is armed and keeps its heading
    // (or direct-to) until it gets there.
    [[nodiscard]] bool ArmILS(const ILSTarget& ils);
    // Whether a clearance for `ils` would be taken now: Now (inside the cone, heading
    // for it), Later (armed until it gets there), Never (past the runway); and the
    // glideslope's level at the aircraft's distance
    enum class IlsJoin
    {
        Now,
        Later,
        Never
    };
    struct IlsCheck
    {
        IlsJoin join;
        float glideslopeFL;
    };
    [[nodiscard]] IlsCheck CheckIls(const ILSTarget& ils) const;
    void CancelILS();
    [[nodiscard]] bool IsOnILS() const;
    [[nodiscard]] bool IsLanded() const;
    [[nodiscard]] ApproachMode GetApproachMode() const;
    // On the ILS: the glideslope's level at the aircraft's distance from the runway
    [[nodiscard]] std::optional<float> GlideslopeFL() const;
    // Why the aircraft went around since the last call ("too high"), once
    [[nodiscard]] std::optional<std::string> TakeGoAround();
    // Once, on joining the localiser against the rules: "joined the localiser at 50 degrees, more
    // than 30" or "joined above the glideslope"
    [[nodiscard]] std::optional<std::string> TakeApproachWarning();
    // Abandon the approach: climb to 3000 ft on the runway heading (TakeGoAround says why)
    void GoAround(std::string reason);
    [[nodiscard]] const std::optional<ILSTarget>& GetILSTarget() const
    {
        return mILSTarget;
    }
    // Intercepting or on the glideslope: tower's to land, the wake rules apply
    [[nodiscard]] bool IsOnLocaliser() const
    {
        return mApproachMode == ApproachMode::Intercepting ||
               mApproachMode == ApproachMode::OnGlideslope;
    }

    // Saved games: everything but the squawk on one line of words (no newline), and back.
    // Load gives nullopt if the line doesn't hold an aircraft.
    void Save(std::ostream& out) const;
    [[nodiscard]] static std::optional<Aircraft> Load(std::istream& in);

    // Radio callsign, e.g. "BAW123" (real traffic); empty for generated aircraft
    void SetCallsign(std::string callsign) { mCallsign = std::move(callsign); }
    [[nodiscard]] const std::string& GetCallsign() const { return mCallsign; }

    void SetSquawkCode(const std::string&);
    [[nodiscard]] std::string GetSquawkCode() const;

    void SetHeading(float);
    [[nodiscard]] float GetHeading() const;

    void SetSpeed(float);  // indicated airspeed, kt
    [[nodiscard]] float GetSpeed() const;
    // The wind where it flies: the air's velocity in kt (x east, y north). The
    // simulation sets it each update; the aircraft drifts with it.
    void SetWind(Vec2 windKt)
    {
        mWind = windKt;
    }
    // Over the ground: true airspeed along the heading plus the wind
    [[nodiscard]] Vec2 GroundVelocity() const;
    [[nodiscard]] float GetGroundSpeed() const;
    [[nodiscard]] float GetTrack() const;

    void SetFlightLevel(unsigned int);
    [[nodiscard]] unsigned int GetFlightLevel() const;

    void SetTargetHeading(float);
    [[nodiscard]] float GetTargetHeading() const;

    void SetTargetSpeed(float);
    [[nodiscard]] float GetTargetSpeed() const;

    void SetTargetFlightLevel(unsigned int);
    [[nodiscard]] unsigned int GetTargetFlightLevel() const;

    void SetPosition(float x, float y);
    [[nodiscard]] Vec2 GetPosition() const;

   private:
    AircraftState mState;
    AircraftTargetState mTargetState;
    AircraftType mType = AircraftType::B737;
    ApproachMode mApproachMode = ApproachMode::None;
    std::optional<ILSTarget> mILSTarget;
    std::optional<Vec2> mWaypoint;
    std::vector<RouteLeg> mRoute;
    std::size_t mLeg = 0;  // the route's next fix
    bool mOwnNav = false;
    // Holding: where in the pattern, and seconds left on a timed leg
    enum class HoldPhase
    {
        ToFix,         // flying to the fix to enter
        EntryLeg,      // parallel or teardrop: away from the fix
        ParallelBack,  // parallel: turning back the other way, then to the fix
        TurnOut,       // turning onto the outbound heading
        Outbound,
        TurnIn,  // turning back toward the fix
        Inbound
    };
    Vec2 mWind{};  // kt, the air's velocity
    std::optional<std::string> mApproachWarning;
    int mTurnDir = 0;  // a turn the controller gave a direction for, until done
    std::optional<Hold> mHold;
    HoldPhase mHoldPhase = HoldPhase::ToFix;
    float mHoldTimer = 0.f;
    bool mTeardrop = false;
    bool mLevelAssigned = false;
    bool mSpeedAssigned = false;
    std::optional<std::string> mGoAround;  // reason, until taken
    FlightPlan mPlan;
    std::string mCallsign;

    void UpdateWaypoint();
    void UpdateRoute();
    // Heads so as to make good `trackDeg` over the ground (into the wind)
    void SteerTrack(float trackDeg);
    void UpdateHold(float dt);
    // Toward `heading`, turning the given way (+1 right, -1 left) even past 180°
    void TurnToward(float heading, int dir);
    void ApplyLegConstraints();  // the next fix's level and speed, unless assigned
    void Capture();  // armed -> intercepting
    void UpdateExitFix();
    void UpdateILS();
};
