#include "AlertList.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Theme.hpp"
#include "UiFont.hpp"

namespace
{
constexpr std::size_t kMaxLines = 5;

sf::Color LevelColor(Simulation::Alert::Level level)
{
    using Level = Simulation::Alert::Level;
    return level == Level::Critical  ? theme::kAlertText
           : level == Level::Warning ? theme::kWarning
                                     : theme::kText;
}

// "CNF  AXL546/OBR221   2.4 NM   500 ft", "STCA ... in 1:45", "WAKE OBR725 behind SKR487"
std::string Describe(const Simulation::Alert& alert, const AlertList::NameOf& name)
{
    const bool wake = alert.tag == "WAKE";
    std::string pair = name(alert.a) + (wake ? " behind " : "/") + name(alert.b);
    char figures[48];
    std::snprintf(figures, sizeof figures, "%5.1f NM %5d ft", alert.nm,
                  static_cast<int>(std::lround(alert.feet)));
    std::string text = alert.tag + std::string(5 - std::min<std::size_t>(4, alert.tag.size()), ' ') +
                       pair + "  " + figures;
    if (alert.inSec)
    {
        const int s = static_cast<int>(std::lround(*alert.inSec));
        char in[16];
        std::snprintf(in, sizeof in, "  in %d:%02d", s / 60, s % 60);
        text += in;
    }
    return text;
}
}  // namespace

void AlertList::Sync(const std::vector<Simulation::Alert>& alerts, const NameOf& name,
                     sf::FloatRect scope)
{
    mLines.clear();
    if (alerts.empty()) return;
    const float pad = theme::Px(6.f);
    const float lineH = theme::Px(15.f);
    std::vector<std::pair<std::string, const Simulation::Alert*>> rows;
    for (std::size_t i = 0; i < alerts.size() && i < kMaxLines; ++i)
        rows.emplace_back(Describe(alerts[i], name), &alerts[i]);
    if (alerts.size() > kMaxLines)
        rows.emplace_back("+" + std::to_string(alerts.size() - kMaxLines) + " more", nullptr);

    float width = 0.f;
    std::vector<sf::Text> texts;
    for (const auto& [s, alert] : rows)
    {
        sf::Text t(UiFont(), s, theme::TextPx(11));
        t.setFillColor(alert ? LevelColor(alert->level) : theme::kTextMuted);
        width = std::max(width, t.getLocalBounds().size.x);
        texts.push_back(std::move(t));
    }
    const float right = scope.position.x + scope.size.x - theme::Px(8.f);
    const float left = right - width - 2.f * pad;
    // Bottom right: the banners and incident cues use the top of the scope
    const float top = scope.position.y + scope.size.y - theme::Px(8.f) - pad / 2.f -
                      lineH * static_cast<float>(texts.size()) - pad;
    float y = top + pad;
    for (std::size_t i = 0; i < texts.size(); ++i)
    {
        texts[i].setPosition({left + pad, y});
        const sf::FloatRect bounds({left, y - pad / 2.f}, {width + 2.f * pad, lineH});
        mLines.push_back({std::move(texts[i]), bounds,
                          rows[i].second ? rows[i].second->a : SquawkCode()});
        y += lineH;
    }
    mBackground.setPosition({left, top});
    mBackground.setSize({width + 2.f * pad, y - top + pad / 2.f});
    mBackground.setFillColor(theme::Alpha(theme::kPanel, 220));
    mBackground.setOutlineColor(theme::Alpha(LevelColor(alerts.front().level), 200));
    mBackground.setOutlineThickness(1.f);
}

std::optional<SquawkCode> AlertList::At(sf::Vector2f point) const
{
    for (std::size_t i = 0; i < mLines.size() && i < kMaxLines; ++i)
        if (mLines[i].bounds.contains(point)) return mLines[i].aircraft;
    return std::nullopt;
}

void AlertList::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    if (mLines.empty()) return;
    target.draw(mBackground, states);
    for (const auto& line : mLines) target.draw(line.text, states);
}
