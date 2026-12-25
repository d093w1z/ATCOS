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

    // Returns true when a sustained conflict just cost a strike
    bool Update(float dt, bool hasActiveConflict);
    static constexpr int LandingPoints = 3;     // arrival landed on the ILS
    static constexpr int CleanExitPoints = 2;   // overflight left over its exit fix at its level
    static constexpr int ExitPoints = 0;        // left safely but off its clearance

    void RegisterLanding();
    void RegisterExit(bool metClearance);
    void RegisterStrike();  // conflict timer, or an arrival lost from the sector
    void Reset();
};
