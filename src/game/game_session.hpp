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

    void Update(float dt, bool hasActiveConflict);
    void RegisterHandoff();   // safe exit  (+1 score)
    void RegisterLanding();   // ILS landed (+3 score)
    void Reset();
};
