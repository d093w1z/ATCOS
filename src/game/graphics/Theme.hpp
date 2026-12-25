#pragma once
#include <SFML/Graphics/Color.hpp>
#include <cstdint>

// The one palette for the scope and the HUD. Every colour on screen comes from here.
// Text is at least 4.5:1 against the background (WCAG AA), map lines stay quieter.
namespace theme
{
// The same colour at another opacity (0..255)
constexpr sf::Color Alpha(sf::Color c, std::uint8_t alpha)
{
    return {c.r, c.g, c.b, alpha};
}

// Surfaces
inline constexpr sf::Color kBackground{10, 14, 20};  // the scope
inline constexpr sf::Color kPanel{8, 12, 20};        // bars, boxes, data blocks (add alpha)
inline constexpr sf::Color kBorder{0, 130, 90};      // panel outlines
inline constexpr sf::Color kWarningPanel{20, 18, 8};  // behind warning text
inline constexpr sf::Color kAlertPanel{40, 8, 8};     // behind alert text

// Text
inline constexpr sf::Color kText{210, 225, 215};       // body text, info messages
inline constexpr sf::Color kTextMuted{140, 175, 155};  // secondary figures
inline constexpr sf::Color kCredit{125, 160, 145};     // data attribution

// States. Aircraft use them too: normal, close, in conflict, selected
inline constexpr sf::Color kGood{0, 210, 120};      // normal, command carried out, points
inline constexpr sf::Color kWarning{255, 200, 50};  // proximity, paused, feed trouble
inline constexpr sf::Color kAlert{255, 80, 75};     // conflict, strikes, errors
inline constexpr sf::Color kAlertText{255, 115, 105};  // red text on dark, easier to read
inline constexpr sf::Color kSelected{0, 200, 255};     // selection, drag, predicted path

// Map: rings, sector, fixes, runways, ILS
inline constexpr sf::Color kMapLine{45, 100, 65};      // rings, sector, CTR (add alpha)
inline constexpr sf::Color kMapFeature{80, 140, 100};  // fixes, runways
inline constexpr sf::Color kMapLabel{110, 175, 125};
inline constexpr sf::Color kMapLabelActive{150, 225, 165};  // runways in use
inline constexpr sf::Color kIls{40, 80, 120};
inline constexpr sf::Color kGhost{150, 150, 170};  // real position of a seeded aircraft
}  // namespace theme
