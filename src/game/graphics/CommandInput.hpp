#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>

// The command line at the bottom of the game screen, with the latest reply or event in
// a row just above it, so what is being typed always stays visible
class CommandInput : public sf::Drawable
{
   public:
    enum class Tone
    {
        Info,   // something happened (spawns, exits, landings)
        Ok,     // a command was carried out
        Error,  // a command was refused or not understood
    };

    CommandInput();
    void Initialize(sf::Vector2f position, float width);
    void HandleEvent(const std::optional<sf::Event>& event);
    void Update(float dt);
    [[nodiscard]] std::optional<std::string> ConsumePendingCommand();
    void SetFeedback(const std::string& msg, Tone tone = Tone::Info, float duration = 4.f);
    void ClearBuffer();

   private:
    sf::RectangleShape mBackground;
    sf::Text mText;
    std::string mBuffer;
    std::optional<std::string> mPending;
    sf::Text mReply;
    sf::RectangleShape mReplyBg;
    float mFeedbackTimer = 0.f;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
