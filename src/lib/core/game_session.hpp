#pragma once
#include <algorithm>
#include <string>

enum class GameState
{
    Playing,
    GameOver
};

// Challenge: three strikes and the game is over. Endless: no game over; an incident costs
// points instead, and so the traffic eases off after mistakes
enum class GameMode
{
    Challenge,
    Endless
};

class GameSession
{
   public:
    GameMode mode = GameMode::Challenge;
    static constexpr float ConflictStrikeThreshold = 5.f;
    static constexpr int MaxStrikes = 3;

    GameState state = GameState::Playing;
    int score = 0;
    int strikes = 0;
    float conflictTimer = 0.f;
    float spawnTimer = 0.f;  // game seconds since the last spawn
    float simSeconds = 0.f;  // game clock: simulated time since the game started

    // What happened this game, for the HUD and the game-over summary
    struct Stats
    {
        int landed = 0;
        int cleanExits = 0;         // over the exit fix at the exit level
        int offClearanceExits = 0;  // left safely, but not as cleared
        int missedArrivals = 0;     // strikes: arrivals that left the sector
        int conflictStrikes = 0;    // strikes: separation lost for too long
        int goArounds = 0;
        int missedTransfers = 0;  // landed or left still on our frequency
        int wakeIncidents = 0;    // realistic mode: too close behind on final
        float secondsInSector = 0.f;  // game seconds, summed over the flights that left

        [[nodiscard]] int FlightsLeft() const
        {
            return landed + cleanExits + offClearanceExits + missedArrivals;
        }
        // Landings and exits that were on tower's or the next sector's frequency
        [[nodiscard]] int HandoffsMade() const
        {
            return landed + cleanExits + offClearanceExits - missedTransfers;
        }
        [[nodiscard]] float AverageSecondsInSector() const
        {
            return FlightsLeft() > 0 ? secondsInSector / static_cast<float>(FlightsLeft()) : 0.f;
        }
    } stats;

    // Game seconds between spawns: 3 minutes at first, 5 s less for each point scored,
    // down to 90 s (and, below zero points in Endless, up to 4 minutes). On the game
    // clock, so the time scale speeds the traffic up with it
    static constexpr float kFirstSpawnInterval = 180.f;
    static constexpr float kFastestSpawnInterval = 90.f;
    static constexpr float kSlowestSpawnInterval = 240.f;
    static constexpr float kSpawnRampPerPoint = 5.f;
    [[nodiscard]] float SpawnInterval() const
    {
        return std::clamp(kFirstSpawnInterval - kSpawnRampPerPoint * static_cast<float>(score),
                          kFastestSpawnInterval, kSlowestSpawnInterval);
    }

    // dt is wall seconds (the conflict strike timer). Returns true when a sustained
    // conflict just cost a strike
    bool Update(float dt, bool hasActiveConflict);
    static constexpr int LandingPoints = 3;     // arrival landed on the ILS
    static constexpr int CleanExitPoints = 2;   // overflight left over its exit fix at its level
    static constexpr int ExitPoints = 0;        // left safely but off its clearance
    static constexpr int IncidentPoints = -5;   // Endless: in place of a strike
    static constexpr int GoAroundPoints = -1;   // Endless
    static constexpr int MissedTransferPoints = -1;  // off a landing or exit's points

    // What an incident costs, for messages: "strike" or "-5"
    [[nodiscard]] std::string Penalty() const;

    // `transferred`: sent to tower / the next sector first. Returns the points it got
    int RegisterLanding(bool transferred);
    int RegisterExit(bool metClearance, bool transferred);
    void RegisterMissedArrival();  // a strike: an arrival lost from the sector
    void RegisterGoAround();
    void RegisterWakeIncident();  // a strike: realistic mode, too close behind on final
    void Reset();

   private:
    void RegisterStrike();
};
