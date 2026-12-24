#pragma once
#include <map>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "aircraft.hpp"
#include "command_parser.hpp"
#include "conflict_detector.hpp"
#include "game_session.hpp"
#include "geometry.hpp"

// The game world: traffic, controller commands, separation monitoring and scoring.
// Knows nothing about rendering or input devices; the game layer reads state from here
// and feeds commands in.
class Simulation
{
   public:
    static constexpr unsigned int kMaxAircraft = 8;
    static constexpr int kInitialAircraft = 2;
    // HND is only accepted this close to the sector edge
    static constexpr float kHandoffZonePx = 60.f;
    // 1.5x the standard minima: amber warning zone, and the clearance a new spawn needs
    static constexpr SeparationMinima kProximityMinima{67.5f, 15U};
    // Fraction of spawns that are arrivals (the rest overflights)
    static constexpr double kArrivalShare = 0.5;

    explicit Simulation(Vec2 sectorSize = {600.f, 500.f},
                        unsigned int seed = std::random_device{}());

    // Start a new game: clear traffic, reset the session, spawn the opening aircraft
    void Reset();

    // Advance one frame. Frozen once the game is over.
    void Update(float dt);

    // Parse and execute a typed command; returns the feedback line for the player
    std::string Execute(std::string_view commandText);
    std::string Execute(const ParsedCommand& cmd);

    // Spawn one aircraft at a random sector entry, clear of existing traffic.
    // Returns false at the aircraft cap or when no clear entry was found.
    bool SpawnAircraft();
    // Insert or replace an aircraft (spawning, scenarios, tests)
    Aircraft& AddAircraft(const SquawkCode& squawk, const Aircraft& aircraft);

    [[nodiscard]] const std::map<SquawkCode, Aircraft>& GetAircraft() const;
    [[nodiscard]] Aircraft* Find(const SquawkCode& squawk);
    [[nodiscard]] bool IsInConflict(const SquawkCode& squawk) const;
    // In the warning zone but not (yet) a separation loss
    [[nodiscard]] bool IsInProximity(const SquawkCode& squawk) const;
    [[nodiscard]] bool HasConflict() const;
    [[nodiscard]] const GameSession& GetSession() const;
    [[nodiscard]] Vec2 GetSectorSize() const;

    // Outcome messages since the last call (landings, exits, missed arrivals)
    [[nodiscard]] std::vector<std::string> ConsumeEvents();

   private:
    Vec2 mSectorSize;
    std::mt19937 mRng;
    unsigned int mNextSquawk = 0;
    std::map<SquawkCode, Aircraft> mAircraft;

    ConflictDetector mConflictDetector;
    ConflictDetector mProximityDetector{kProximityMinima};
    std::set<SquawkCode> mConflicting;
    std::set<SquawkCode> mProximate;
    GameSession mSession;
    std::vector<std::string> mEvents;

    void UpdateSeparation();
    void RemoveLandedAndExited();
    // Score an aircraft leaving the sector (flew out or handed off) and report it
    void ScoreExit(const SquawkCode& squawk, const Aircraft& aircraft);
    [[nodiscard]] SquawkCode NextFreeSquawk();
    [[nodiscard]] bool IsClearOfTraffic(Vec2 pos, unsigned int fl) const;
};
