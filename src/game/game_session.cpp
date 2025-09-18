#include "game_session.hpp"

void GameSession::Update(float dt, bool hasActiveConflict)
{
    if (state == GameState::GameOver) return;

    spawnTimer += dt;

    if (hasActiveConflict)
    {
        conflictTimer += dt;
        if (conflictTimer >= ConflictStrikeThreshold)
        {
            ++strikes;
            conflictTimer = 0.f;
            if (strikes >= MaxStrikes) state = GameState::GameOver;
        }
    }
    else
    {
        conflictTimer = 0.f;
    }
}

void GameSession::RegisterHandoff()
{
    ++score;
}

void GameSession::RegisterLanding()
{
    score += 3;
}

void GameSession::Reset()
{
    state = GameState::Playing;
    score = 0;
    strikes = 0;
    conflictTimer = 0.f;
    spawnTimer = SpawnInterval;  // fire a spawn immediately after reset
}
