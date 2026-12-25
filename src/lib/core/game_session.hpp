#pragma once

enum class GameState
{
    Playing,
    GameOver
};

class GameSession
{
   public:
    static constexpr float ConflictStrikeThreshold = 5.f;
    static constexpr float SpawnInterval = 15.f;
    static constexpr int MaxStrikes = 3;

    GameState state = GameState::Playing;
    int score = 0;
    int strikes = 0;
    float conflictTimer = 0.f;
    float spawnTimer = 0.f;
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

    // Returns true when a sustained conflict just cost a strike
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
