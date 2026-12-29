#pragma once
#include <SFML/Graphics.hpp>
#include <string>

#include "Theme.hpp"
#include "UiFont.hpp"

// The HUD's one button style: a box with its label centred, lit under the mouse
namespace ui
{
struct Button
{
    sf::FloatRect bounds;
    std::string label;
    bool active = false;   // drawn in the selection colour (on, current, being edited)
    bool enabled = true;   // greyed out and not clickable when false
};

inline void DrawButton(sf::RenderTarget& target, sf::RenderStates states, const Button& b,
                       sf::Vector2f mouse, unsigned textPx = 12)
{
    const bool hover = b.enabled && b.bounds.contains(mouse);
    sf::RectangleShape box(b.bounds.size);
    box.setPosition(b.bounds.position);
    box.setFillColor(hover ? theme::Alpha(theme::kSelected, 60) : theme::Alpha(theme::kPanel, 0));
    box.setOutlineColor(b.active    ? theme::kSelected
                        : b.enabled ? theme::Alpha(theme::kBorder, 230)
                                    : theme::Alpha(theme::kBorder, 90));
    box.setOutlineThickness(1.f);
    target.draw(box, states);

    sf::Text text(UiFont(), b.label, theme::TextPx(textPx));
    text.setFillColor(b.active    ? theme::kSelected
                      : b.enabled ? theme::kText
                                  : theme::Alpha(theme::kTextMuted, 140));
    const sf::FloatRect tb = text.getLocalBounds();
    text.setPosition({b.bounds.position.x + (b.bounds.size.x - tb.size.x) / 2.f - tb.position.x,
                      b.bounds.position.y + (b.bounds.size.y - tb.size.y) / 2.f - tb.position.y});
    target.draw(text, states);
}

// `text` cut to `chars` characters, with ".." when cut
inline std::string Fit(const std::string& text, std::size_t chars)
{
    if (text.size() <= chars) return text;
    return chars < 2 ? text.substr(0, chars) : text.substr(0, chars - 2) + "..";
}
}  // namespace ui
