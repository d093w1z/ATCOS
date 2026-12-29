#pragma once
#include <algorithm>

enum class GameState
{
    Playing,
    GameOver
};

class GameSession
{
   public:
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
    } stats;

    // Game seconds between spawns: 3 minutes at first, 5 s less for each point scored,
    // down to 90 s. On the game clock, so the time scale speeds the traffic up with it
    static constexpr float kFirstSpawnInterval = 180.f;
    static constexpr float kFastestSpawnInterval = 90.f;
    static constexpr float kSpawnRampPerPoint = 5.f;
    [[nodiscard]] float SpawnInterval() const
    {
        return std::max(kFastestSpawnInterval,
                        kFirstSpawnInterval - kSpawnRampPerPoint * static_cast<float>(score));
    }

    // dt is wall seconds (the conflict strike timer). Returns true when a sustained
    // conflict just cost a strike
    bool Update(float dt, bool hasActiveConflict);
    static constexpr int LandingPoints = 3;     // arrival landed on the ILS
    static constexpr int CleanExitPoints = 2;   // overflight left over its exit fix at its level
    static constexpr int ExitPoints = 0;        // left safely but off its clearance

    void RegisterLanding();
    void RegisterExit(bool metClearance);
    void RegisterMissedArrival();  // a strike: an arrival lost from the sector
    void Reset();

   private:
    void RegisterStrike();
};
