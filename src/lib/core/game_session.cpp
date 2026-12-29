#include "game_session.hpp"

bool GameSession::Update(float dt, bool hasActiveConflict)
{
    if (state == GameState::GameOver) return false;

    if (hasActiveConflict)
    {
        conflictTimer += dt;
        if (conflictTimer >= ConflictStrikeThreshold)
        {
            conflictTimer = 0.f;
            ++stats.conflictStrikes;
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
    ++stats.landed;
}

void GameSession::RegisterExit(bool metClearance)
{
    score += metClearance ? CleanExitPoints : ExitPoints;
    ++(metClearance ? stats.cleanExits : stats.offClearanceExits);
}

void GameSession::RegisterMissedArrival()
{
    ++stats.missedArrivals;
    RegisterStrike();
}

void GameSession::RegisterGoAround()
{
    ++stats.goArounds;
    if (mode == GameMode::Endless) score += GoAroundPoints;
}

std::string GameSession::Penalty() const
{
    return mode == GameMode::Endless ? std::to_string(IncidentPoints) : "strike";
}

void GameSession::RegisterStrike()
{
    if (mode == GameMode::Endless)
    {
        score += IncidentPoints;
        return;
    }
    ++strikes;
    if (strikes >= MaxStrikes) state = GameState::GameOver;
}

void GameSession::Reset()
{
    state = GameState::Playing;
    score = 0;
    strikes = 0;
    conflictTimer = 0.f;
    simSeconds = 0.f;
    stats = {};
    spawnTimer = 0.f;
}
