#include "game_session.hpp"

bool GameSession::Update(float dt, bool hasActiveConflict)
{
    if (state == GameState::GameOver) return false;

    spawnTimer += dt;

    if (hasActiveConflict)
    {
        conflictTimer += dt;
        if (conflictTimer >= ConflictStrikeThreshold)
        {
            conflictTimer = 0.f;
            RegisterStrike();
            return true;
        }
    }
    else
    {
        conflictTimer = 0.f;
    }
    return false;
}

void GameSession::RegisterLanding()
{
    score += LandingPoints;
}

void GameSession::RegisterExit(bool metClearance)
{
    score += metClearance ? CleanExitPoints : ExitPoints;
}

void GameSession::RegisterStrike()
{
    ++strikes;
    if (strikes >= MaxStrikes) state = GameState::GameOver;
}

void GameSession::Reset()
{
    state = GameState::Playing;
    score = 0;
    strikes = 0;
    conflictTimer = 0.f;
    spawnTimer = SpawnInterval;  // fire a spawn immediately after reset
}
