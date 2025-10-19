#include "CommandInput.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>

CommandInput::CommandInput() : mText(mFont) {}

void CommandInput::Initialize(sf::Vector2f position, float width)
{
    if (!mFont.openFromFile("assets/DejaVuSansMono-Bold.ttf"))
        throw std::runtime_error("Failed to load font for CommandInput");

    mBackground.setPosition(position);
    mBackground.setSize({width, 24.f});
    mBackground.setFillColor(sf::Color{20, 20, 20, 220});
    mBackground.setOutlineColor(sf::Color{80, 80, 80});
    mBackground.setOutlineThickness(1.f);

    mText.setFont(mFont);
    mText.setCharacterSize(12);
    mText.setFillColor(sf::Color::Green);
    mText.setPosition({position.x + 6.f, position.y + 5.f});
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

void CommandInput::SetFeedback(const std::string& msg, float duration)
{
    mFeedback = msg;
    mFeedbackTimer = duration;
}

void CommandInput::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);

    const std::string& display = (mFeedbackTimer > 0.f) ? mFeedback : ("> " + mBuffer + "_");
    sf::Text text = mText;
    text.setString(display);
    text.setFillColor(mFeedbackTimer > 0.f ? sf::Color::Yellow : sf::Color::Green);
    target.draw(text, states);
}
