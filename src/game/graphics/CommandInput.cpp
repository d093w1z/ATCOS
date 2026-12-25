#include "CommandInput.hpp"
#include "UiFont.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <algorithm>
#include <cstdint>

CommandInput::CommandInput() : mText(UiFont()), mReply(UiFont()) {}

void CommandInput::Initialize(sf::Vector2f position, float width)
{
    mBackground.setPosition(position);
    mBackground.setSize({width, 24.f});
    mBackground.setFillColor(sf::Color{20, 20, 20, 220});
    mBackground.setOutlineColor(sf::Color{80, 80, 80});
    mBackground.setOutlineThickness(1.f);
    mText.setCharacterSize(12);
    mText.setFillColor(sf::Color::Green);
    mText.setPosition({position.x + 6.f, position.y + 5.f});
    mText.setString("> _");

    // Reply row: just above the bar, on a dark strip as wide as the text
    static constexpr float kReplyRowPx = 18.f;
    mReply.setCharacterSize(12);
    mReply.setPosition({position.x + 6.f, position.y - kReplyRowPx + 2.f});
    mReplyBg.setPosition({position.x, position.y - kReplyRowPx});
}

void CommandInput::HandleEvent(const std::optional<sf::Event>& event)
{
    if (!event) return;

    if (const auto* kp = event->getIf<sf::Event::KeyPressed>())
    {
        if (kp->code == sf::Keyboard::Key::Backspace && !mBuffer.empty())
        {
            mBuffer.pop_back();
        }
        else if (kp->code == sf::Keyboard::Key::Enter && !mBuffer.empty())
        {
            mPending = mBuffer;
            mBuffer.clear();
        }
        else if (kp->code == sf::Keyboard::Key::Escape)
        {
            mBuffer.clear();
        }
    }

    if (const auto* te = event->getIf<sf::Event::TextEntered>())
    {
        const char32_t ch = te->unicode;
        if (ch >= 32 && ch < 127)
            mBuffer += static_cast<char>(ch);
    }
}

void CommandInput::Update(float dt)
{
    if (mFeedbackTimer > 0.f)
        mFeedbackTimer -= dt;
}

void CommandInput::ClearBuffer()
{
    mBuffer.clear();
    mPending.reset();
}

std::optional<std::string> CommandInput::ConsumePendingCommand()
{
    return std::exchange(mPending, std::nullopt);
}

void CommandInput::SetFeedback(const std::string& msg, Tone tone, float duration)
{
    static const sf::Color kInfo{215, 225, 215};
    static const sf::Color kOk{0, 220, 120};
    static const sf::Color kError{255, 95, 85};
    mReply.setString(msg);
    mReply.setFillColor(tone == Tone::Error ? kError : tone == Tone::Ok ? kOk : kInfo);
    mReplyBg.setSize({mReply.getLocalBounds().size.x + 14.f, 18.f});
    mReplyBg.setFillColor({8, 12, 20, 210});
    mFeedbackTimer = duration;
}

void CommandInput::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    sf::Text text = mText;
    text.setString("> " + mBuffer + "_");
    target.draw(text, states);

    if (mFeedbackTimer <= 0.f) return;
    // Fade out over the last half second
    static constexpr float kFadeSec = 0.5f;
    const float alpha = std::min(mFeedbackTimer / kFadeSec, 1.f);
    sf::RectangleShape bg = mReplyBg;
    sf::Color c = bg.getFillColor();
    c.a = static_cast<std::uint8_t>(static_cast<float>(c.a) * alpha);
    bg.setFillColor(c);
    sf::Text reply = mReply;
    c = reply.getFillColor();
    c.a = static_cast<std::uint8_t>(255.f * alpha);
    reply.setFillColor(c);
    target.draw(bg, states);
    target.draw(reply, states);
}
