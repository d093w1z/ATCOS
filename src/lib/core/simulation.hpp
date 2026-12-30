#pragma once
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "aircraft.hpp"
#include "airspace.hpp"
#include "command_parser.hpp"
#include "conflict_detector.hpp"
#include "game_session.hpp"
#include "geometry.hpp"

// The game world: traffic, controller commands, separation monitoring and scoring.
// Knows nothing about rendering or input devices; the game layer reads state from here
// and feeds commands in.
// Something the player scored or lost, for the message log and the cues on the scope
struct GameEvent
{
    enum class Kind
    {
        Landed,
        CleanExit,         // overflight left over its exit fix at its level
        OffClearanceExit,  // left safely, but not as cleared
        MissedArrival,     // an arrival left the sector: strike
        ConflictStrike,    // separation lost for too long: strike
        GoAround,          // missed its ILS approach; still the player's to land
        WindWarning,       // the wind will change in a few minutes, maybe the runway too
        WindChange,        // it has: the runways in use follow it
        SafetyWarning,     // STCA, wake spacing on final, a bad localiser intercept
        WakeIncident,      // realistic mode: too close behind on final: strike
    };
    Kind kind;
    std::vector<SquawkCode> aircraft;  // the aircraft involved
    Vec2 position;                     // where it happened (world NM)
    int points = 0;
    std::string text;  // the message line, e.g. "BAW123 landed  +3"

    [[nodiscard]] bool IsStrike() const
    {
        return kind == Kind::MissedArrival || kind == Kind::ConflictStrike ||
               kind == Kind::WakeIncident;
    }
};

// The lowest level a controller can assign (FL030: 3000 ft)
inline constexpr unsigned int kMinAssignedFL = 30U;
// Below this flight level, levels are said in feet ("4000 ft"), above it as "FL120"
inline constexpr unsigned int kTransitionFL = 100U;
[[nodiscard]] std::string LevelName(float fl);
// Entry level for an arrival this far from the aerodrome: the glideslope's level there,
// plus `extraThousands` thousand feet, kept within FL040-FL100
[[nodiscard]] unsigned int ArrivalLevel(float distanceNM, unsigned int extraThousands);

class Simulation
{
   public:
    static constexpr unsigned int kMaxAircraft = 8;
    static constexpr int kInitialAircraft = 2;
    // HND is only accepted this close to the sector edge (NM)
    static constexpr float kHandoffZoneNM = 4.f;
    // 1.5x the standard minima: amber warning zone, and the clearance a new spawn needs
    static constexpr SeparationMinima kProximityMinima{4.5f, 15U};
    // Default sector: 40 x 33 NM around the aerodrome
    static constexpr Rect kDefaultSector{-20.f, 20.f, -16.7f, 16.7f};
    // The sector reaches at least this far from the aerodrome each way, so the approach
    // (IF 10 NM out, base 5 NM to the side, holds beyond them) fits in it
    static constexpr float kMinSectorHalfNM = 14.f;
    // `sector` grown where needed to that minimum (a small window gives a small one)
    [[nodiscard]] static Rect AtLeastMinimum(Rect sector);
    // Flies `aircraft` on as cleared for `seconds` of game time, in the steps and the
    // wind (for its level) the game flies it in: the predicted path and STCA look ahead
    // with it
    void FlyAhead(Aircraft& aircraft, float seconds) const;
    // Simulated seconds per wall-clock second for aircraft movement. Approach control is
    // slow in real time; 15x keeps the arcade pace. Session timers stay in wall time.
    static constexpr float kDefaultTimeScale = 15.f;
    // Fraction of spawns that are arrivals, and of the rest, departures (the others are
    // overflights)
    static constexpr double kArrivalShare = 0.5;
    static constexpr double kDepartureShare = 0.4;
    // Departures take off on runway heading and climb to this level (5000 ft)
    static constexpr unsigned int kDepartureFL = 50U;

    explicit Simulation(Rect sector = kDefaultSector, unsigned int seed = std::random_device{}(),
                        Airspace airspace = Airspace::Builtin());

    void SetTimeScale(float scale);
    // Kept by Reset(); Challenge unless set
    void SetMode(GameMode mode)
    {
        mSession.mode = mode;
    }
    [[nodiscard]] float GetTimeScale() const;
    // Realistic: pilots take a few seconds to act on an instruction, a flight takes none
    // until accepted (ACC), too close behind on final is an incident, and a localiser
    // joined against the rules is a go-around. Standard (the default) only warns.
    void SetRealistic(bool realistic)
    {
        mRealistic = realistic;
    }
    [[nodiscard]] bool IsRealistic() const
    {
        return mRealistic;
    }
    // Spawns this many times as often as the session's interval (1 = normal)
    void SetTrafficRate(float rate)
    {
        mTrafficRate = rate;
    }

    // Start a new game: clear traffic, reset the session, spawn the opening aircraft
    void Reset();

    // Advance one frame of dt wall-clock seconds. Frozen once the game is over.
    void Update(float dt);

    // Parse and carry out a typed clearance, one or more instructions for one aircraft
    // ("NRV412 FL 40 HDG 120 ILS 27"); the first word is a squawk code or a callsign.
    // `ok`: all of it was carried out. `text`: the readback ("NRV412, descend 4000 ft,
    // turn right heading 120, cleared ILS 27"), then anything that was refused.
    struct CommandResult
    {
        bool ok;
        std::string text;
    };
    CommandResult Execute(std::string_view commandText);
    CommandResult Execute(const ParsedCommand& cmd);
    CommandResult Execute(const std::vector<ParsedCommand>& commands);

    // Spawn one aircraft at a random sector entry, clear of existing traffic.
    // Returns false at the aircraft cap or when no clear entry was found.
    bool SpawnAircraft();
    // Insert or replace an aircraft (spawning, scenarios, tests)
    Aircraft& AddAircraft(const SquawkCode& squawk, const Aircraft& aircraft);
    // Add an aircraft from real traffic under a free squawk, if there is room and it is
    // clear of the traffic already in the sector
    std::optional<SquawkCode> AddSeeded(const Aircraft& aircraft);
    // Random spawns on the spawn timer (and at the start of a game). Off when the traffic
    // comes from real aircraft instead.
    void SetAutoSpawn(bool on) { mAutoSpawn = on; }

    // Callsign if it has one, else the squawk code: how messages name an aircraft
    [[nodiscard]] static std::string DisplayName(const SquawkCode& squawk, const Aircraft& aircraft);
    // Sent to tower or the next sector: no longer ours to talk to
    [[nodiscard]] static bool IsTransferred(const Aircraft& aircraft);

    [[nodiscard]] const std::map<SquawkCode, Aircraft>& GetAircraft() const;
    [[nodiscard]] Aircraft* Find(const SquawkCode& squawk);
    [[nodiscard]] bool IsInConflict(const SquawkCode& squawk) const;
    // In the warning zone but not (yet) a separation loss
    [[nodiscard]] bool IsInProximity(const SquawkCode& squawk) const;
    // Short-term conflict alert: flying on as cleared, it loses separation within
    // kStcaLookaheadSec (game seconds), though it hasn't yet
    [[nodiscard]] bool IsStca(const SquawkCode& squawk) const;
    static constexpr float kStcaLookaheadSec = 120.f;
    // On final closer than wake turbulence allows behind the aircraft ahead: {now, needed}
    struct WakeGap
    {
        float nm;
        float neededNM;
        SquawkCode leader;  // the aircraft ahead
    };
    [[nodiscard]] std::optional<WakeGap> WakeInfringement(const SquawkCode& squawk) const;
    [[nodiscard]] bool HasConflict() const;
    // Every alert now, the worst first: separation lost (Critical), STCA and wake spacing
    // (Warning), inside 1.5x the minima (Advisory). For the scope's alert list.
    struct Alert
    {
        enum class Level
        {
            Advisory,
            Warning,
            Critical
        };
        Level level;
        std::string tag;             // "CNF", "STCA", "WAKE", "PROX"
        SquawkCode a, b;             // for WAKE: the follower, then the leader
        float nm;                    // horizontal distance now
        float feet;                  // vertical separation now
        std::optional<float> inSec;  // STCA: game seconds until separation is lost
    };
    [[nodiscard]] std::vector<Alert> Alerts() const;
    // A hand-off the controller should make now: "TWR" for an arrival on the localiser,
    // "HND" for anything else within kHandoffZoneNM of the edge; nothing once transferred
    [[nodiscard]] std::optional<std::string> TransferDue(const SquawkCode& squawk) const;
    [[nodiscard]] const GameSession& GetSession() const;
    [[nodiscard]] Rect GetSector() const;
    [[nodiscard]] const Airspace& GetAirspace() const { return mAirspace; }

    // The wind, and the runways in use for it. A game starts with the prevailing
    // westerly; the wind shifts every 20-40 game minutes, with a WindWarning event
    // kWindWarningSec ahead and a WindChange event when it does.
    static constexpr float kWindWarningSec = 180.f;
    [[nodiscard]] const Wind& GetWind() const
    {
        return mWind;
    }
    // A new wind; if it changes the runways in use, arrivals are routed to the new one
    void SetWind(Wind wind);

    // Saved games: the traffic, score, clocks and random state, as text. Not the airspace
    // (the caller saves which airport) or the time scale. Load returns false, and changes
    // nothing, if the text isn't a saved game.
    void Save(std::ostream& out) const;
    [[nodiscard]] bool Load(std::istream& in);

    // Outcomes since the last call (landings, exits, strikes)
    [[nodiscard]] std::vector<GameEvent> ConsumeEvents();

   private:
    // One instruction: the readback phrase ("climb FL120"), or why it was refused
    CommandResult Apply(const ParsedCommand& cmd);
    Rect mSector;
    Airspace mAirspace;
    float mTimeScale = kDefaultTimeScale;
    float mTrafficRate = 1.f;
    static constexpr float kFirstWindShiftSec = 1500.f;
    Wind mWind;
    std::optional<Wind> mNextWind;          // announced, coming when the timer runs out
    float mWindTimer = kFirstWindShiftSec;  // game seconds to the next change
    void UpdateWind(float simDt);
    bool mAutoSpawn = true;
    std::mt19937 mRng;
    unsigned int mNextSquawk = 0;
    std::map<SquawkCode, Aircraft> mAircraft;

    ConflictDetector mConflictDetector;
    ConflictDetector mProximityDetector{kProximityMinima};
    std::set<SquawkCode> mConflicting;
    std::vector<ConflictPair> mConflictPairs, mProximityPairs;
    // STCA pairs now, and how far ahead (game seconds) each loses separation
    std::map<std::pair<SquawkCode, SquawkCode>, float> mStcaAhead;
    std::set<SquawkCode> mProximate;
    // Pairs STCA has warned of, and the game time each was last predicted: one warning
    // per encounter, not one each time a pair flickers in and out of the prediction
    std::map<std::pair<SquawkCode, SquawkCode>, float> mStcaPairs;
    std::set<SquawkCode> mStca;
    std::map<SquawkCode, WakeGap> mWake;  // followers too close on final
    bool mRealistic = false;
    static constexpr float kPilotDelayMinSec = 3.f;
    static constexpr float kPilotDelayMaxSec = 8.f;
    // Realistic: instructions read back now and carried out when the pilot gets to them
    struct Delayed
    {
        float due;  // game seconds (session.simSeconds)
        std::vector<ParsedCommand> commands;
    };
    std::vector<Delayed> mDelayed;
    GameSession mSession;
    std::vector<GameEvent> mEvents;

    void UpdateSeparation();
    // Arrivals holding at the end of their route, or flying it on their own, are stacked
    // 1000 ft apart for it: those holding lowest, at the fix's level, then the rest in
    // the order they will get there. One the controller gave a
    // level, or cleared for the ILS, is left alone; when the bottom one leaves, the stack
    // steps down.
    void StackHolds();
    static constexpr float kStackStepFL = 10.f;
    void UpdateStca();
    void UpdateWake();
    void RemoveLandedAndExited();
    // Score an aircraft leaving the sector (flew out or handed off) and report it
    void ScoreExit(const SquawkCode& squawk, const Aircraft& aircraft);
    [[nodiscard]] SquawkCode NextFreeSquawk();
    // A made-up airline prefix and flight number not already on the scope, e.g. NRV412
    [[nodiscard]] std::string NewCallsign();
    [[nodiscard]] bool IsClearOfTraffic(Vec2 pos, unsigned int fl) const;
    // A departure rolling on a runway in use, if it is clear
    bool SpawnDeparture();
    // Where a line out from the airport through `point` leaves the sector (an arrival's
    // entry beyond its gate)
    [[nodiscard]] Vec2 EdgeBeyond(Vec2 point) const;
    void RerouteArrivals();
};
