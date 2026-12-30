#include "EventCues.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "Theme.hpp"
#include "UiFont.hpp"

namespace
{
constexpr float kRingSec = 1.6f;    // strike rings expand and fade over this
constexpr float kPopupSec = 1.8f;   // points rise and fade over this
constexpr float kBannerSec = 3.5f;  // strike banner
constexpr float kRingStartPx = 10.f;
constexpr float kRingEndPx = 60.f;
constexpr float kPopupRisePx = 36.f;
constexpr int kRingSegments = 32;
const sf::Color kStrikeColor = theme::kAlert;
const sf::Color kPointsColor = theme::kGood;
const sf::Color kNoPointsColor = theme::kTextMuted;

std::uint8_t Alpha(float fraction)
{
    return static_cast<std::uint8_t>(255.f * std::clamp(fraction, 0.f, 1.f));
}
}  // namespace

EventCues::EventCues() : mBanner(UiFont()) {}

void EventCues::Add(const GameEvent& event, const GameSession& session)
{
    std::string warning;
    if (event.kind == GameEvent::Kind::GoAround)
        warning = "GO AROUND";
    else if (event.kind == GameEvent::Kind::SafetyWarning)
        warning = event.text.rfind("STCA", 0) == 0   ? "STCA"
                  : event.text.rfind("Wake", 0) == 0 ? "WAKE"
                                                     : "INTERCEPT";
    mCues.push_back({event.position, 0.f, event.IsStrike(), event.points, warning});
    if (!event.IsStrike()) return;
    // "Missed arrival 0002: strike" -> "STRIKE 1/3  Missed arrival 0002"
    std::string reason = event.text;
    static const std::string kSuffix = ": strike";
    if (reason.size() > kSuffix.size() &&
        reason.compare(reason.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0)
        reason.resize(reason.size() - kSuffix.size());
    // Endless: "INCIDENT  Missed arrival 0002: -5"
    if (session.mode == GameMode::Endless)
        mBanner.setString("INCIDENT  " + event.text);
    else
        mBanner.setString("STRIKE " + std::to_string(session.strikes) + "/" +
                          std::to_string(GameSession::MaxStrikes) + "  " + reason);
    mBannerTime = kBannerSec;
}

void EventCues::Clear()
{
    mCues.clear();
    mBannerTime = 0.f;
    mRings.clear();
    mPopups.clear();
}

void EventCues::Update(float dt, const ScreenTransform& transform, sf::FloatRect area)
{
    for (Cue& cue : mCues) cue.age += dt;
    mCues.erase(std::remove_if(mCues.begin(), mCues.end(),
                               [](const Cue& c) {
                                   return c.age > (c.strike ? kRingSec : kPopupSec);
                               }),
                mCues.end());
    mBannerTime = std::max(0.f, mBannerTime - dt);

    // Exits happen just past the screen edge: keep the cue where it can be seen
    const float kMarginPx = theme::Px(24.f);
    const float kTopPx = theme::Px(24.f);
    const float kBottomPx = theme::Px(24.f);
    mRings.clear();
    mPopups.clear();
    for (const Cue& cue : mCues)
    {
        sf::Vector2f p = transform.ToScreen(cue.position);
        p.x =
            std::clamp(p.x, area.position.x + kMarginPx, area.position.x + area.size.x - kMarginPx);
        p.y = std::clamp(p.y, area.position.y + kTopPx, area.position.y + area.size.y - kBottomPx);
        if (cue.strike)
        {
            // Two rings, the second a little behind the first
            for (float lag : {0.f, 0.35f})
            {
                const float t = std::max(0.f, cue.age - lag) / (kRingSec - lag);
                if (t <= 0.f || t >= 1.f) continue;
                const float r = theme::Px(kRingStartPx + (kRingEndPx - kRingStartPx) * t);
                sf::Color c = kStrikeColor;
                c.a = Alpha(1.f - t);
                for (int i = 0; i < kRingSegments; ++i)
                {
                    const float a0 = 2.f * 3.14159265f * static_cast<float>(i) / kRingSegments;
                    const float a1 = 2.f * 3.14159265f * static_cast<float>(i + 1) / kRingSegments;
                    mRings.append({p + sf::Vector2f{std::cos(a0), std::sin(a0)} * r, c});
                    mRings.append({p + sf::Vector2f{std::cos(a1), std::sin(a1)} * r, c});
                }
            }
            continue;
        }
        const float t = cue.age / kPopupSec;
        sf::Text popup(UiFont(),
                       !cue.warning.empty() ? cue.warning : "+" + std::to_string(cue.points),
                       theme::TextPx(15));
        sf::Color c = !cue.warning.empty() ? theme::kWarning
                      : cue.points > 0     ? kPointsColor
                                           : kNoPointsColor;
        c.a = Alpha((1.f - t) * 2.f);  // full for the first half, then fades
        popup.setFillColor(c);
        popup.setOrigin(popup.getLocalBounds().getCenter());
        popup.setPosition({p.x, p.y - theme::Px(14.f + kPopupRisePx * t)});
        mPopups.push_back(popup);
    }

    // Banner: centred in the upper part of the scope, clear of the conflict alert
    const float kBannerY = theme::Px(56.f);
    const float centreX = area.position.x + area.size.x / 2.f;
    mBanner.setCharacterSize(theme::TextPx(14));
    const sf::FloatRect bb = mBanner.getLocalBounds();
    mBanner.setOrigin({bb.position.x + bb.size.x / 2.f, bb.position.y});
    mBanner.setPosition({centreX, kBannerY});
    mBannerBg.setSize({bb.size.x + theme::Px(24.f), bb.size.y + theme::Px(14.f)});
    mBannerBg.setOrigin({mBannerBg.getSize().x / 2.f, theme::Px(7.f)});
    mBannerBg.setPosition({centreX, kBannerY});
    const float fade = std::min(mBannerTime / 0.5f, 1.f);
    mBanner.setFillColor(theme::Alpha(theme::kAlertText, Alpha(fade)));
    mBannerBg.setFillColor(
        theme::Alpha(theme::kAlertPanel, static_cast<std::uint8_t>(220.f * fade)));
    mBannerBg.setOutlineColor(theme::Alpha(theme::kAlert, static_cast<std::uint8_t>(200.f * fade)));
    mBannerBg.setOutlineThickness(1.f);
}

void EventCues::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mRings, states);
    for (const auto& popup : mPopups) target.draw(popup, states);
    if (mBannerTime > 0.f)
    {
        target.draw(mBannerBg, states);
        target.draw(mBanner, states);
    }
}
