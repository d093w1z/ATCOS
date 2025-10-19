#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>

class CommandInput : public sf::Drawable
{
   public:
    CommandInput();
    void Initialize(sf::Vector2f position, float width);
    void HandleEvent(const std::optional<sf::Event>& event);
    void Update(float dt);
    [[nodiscard]] std::optional<std::string> ConsumePendingCommand();
    void SetFeedback(const std::string& msg, float duration = 2.f);
    void ClearBuffer();

   private:
    sf::RectangleShape mBackground;
    sf::Font mFont;   // must precede mText (construction order)
    sf::Text mText;
    std::string mBuffer;
    std::optional<std::string> mPending;
    std::string mFeedback;
    float mFeedbackTimer = 0.f;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
