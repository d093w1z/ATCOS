#pragma once
#include <SFML/Graphics/Color.hpp>
#include <algorithm>
#include <cmath>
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
// The map's brightness setting (Dim 0.6, Normal 1, Bright 1.4): Map() applies it
inline float gMapBrightness = 1.f;
inline sf::Color Map(sf::Color c)
{
    const auto scale = [](std::uint8_t v)
    {
        return static_cast<std::uint8_t>(
            std::clamp(static_cast<float>(v) * gMapBrightness, 0.f, 255.f));
    };
    return {scale(c.r), scale(c.g), scale(c.b), c.a};
}
inline constexpr sf::Color kUnconcerned{105, 115, 112};  // traffic that isn't ours
inline constexpr sf::Color kGhost{150, 150, 170};  // real position of a seeded aircraft

// UI scale: text, blips, bars and gaps are given in px at scale 1 and grow with it, so
// the HUD stays readable on a large or high-DPI window. The scope's zoom is separate.
inline float gUiScale = 1.f;
inline float Px(float px)
{
    return px * gUiScale;
}
inline unsigned TextPx(unsigned px)
{
    return static_cast<unsigned>(std::lround(static_cast<float>(px) * gUiScale));
}
// Automatic scale for a window: 1 up to 720 px high, then in steps of 0.25, at most 3
inline float AutoUiScale(float windowHeight)
{
    static constexpr float kBaseHeight = 720.f;
    return std::clamp(std::round(windowHeight / kBaseHeight * 4.f) / 4.f, 1.f, 3.f);
}

// Bars (px at scale 1)
inline constexpr float kTopBarPx = 28.f;      // score and strikes
inline constexpr float kCommandBarPx = 24.f;  // command line, kBarMarginPx above the bottom
inline constexpr float kBarMarginPx = 4.f;
}  // namespace theme
