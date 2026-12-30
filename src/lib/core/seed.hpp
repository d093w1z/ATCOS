#pragma once
#include <optional>
#include <string>

#include "aircraft.hpp"
#include "airspace.hpp"
#include "traffic.hpp"

// Turning real traffic into game aircraft (the live-seeded game)

// Approach control works the traffic between these levels; above and below is left alone
inline constexpr float kSeedMinFL = 15.f;
inline constexpr float kSeedMaxFL = 200.f;

// Closest modelled type for an ICAO type designator ("A20N" -> A320, "B789" -> B777)
[[nodiscard]] AircraftType TypeFromIcao(const std::string& icaoType);

// A game aircraft flying where the real one is, as it is: callsign, type, track, ground
// speed, level. Descending aircraft heading for the airport become arrivals; the rest
// overflights, cleared to the gate ahead of them and a new level in the direction they
// were going; arrivals join the approach (JoinApproach). nullopt if the aircraft is outside the
// levels above, or would be out of the sector within two minutes (no time to work it).
[[nodiscard]] std::optional<Aircraft> AircraftFromTraffic(const TrafficTrack& track,
                                                          const Airspace& airspace,
                                                          const Rect& sector);

// An arrival taken over from real traffic: on the ILS if it is already lined up inside
// the capture cone of a runway in use, else flying the approach route from where it is
void JoinApproach(Aircraft& ac, const Airspace& airspace, float trackDeg);
