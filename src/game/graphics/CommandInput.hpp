#pragma once
#include <SFML/Graphics.hpp>
#include <deque>
#include <optional>
#include <string>
#include <vector>

// The command line at the bottom of the sidebar, with a log of replies and events
// stacked above it (newest lowest, wrapped to the width), so what is being typed always
// stays visible
class CommandInput : public sf::Drawable
{
   public:
    enum class Tone
    {
        Info,   // something happened (spawns, exits, landings)
        Ok,     // a command was carried out
        Error,  // a command was refused or not understood
        Warning,  // something to get ready for (a wind shift)
    };

    CommandInput();
    void Initialize(sf::Vector2f position, float width);
    // `arrowKeys`: the arrow keys edit the line (cursor, history) rather than being left
    // to steer the selected aircraft
    void HandleEvent(const std::optional<sf::Event>& event, bool arrowKeys);
    // The player typed something beyond the selected aircraft's name
    [[nodiscard]] bool HasText() const
    {
        return !mBuffer.empty() && mBuffer != mPrefill;
    }
    // The selected aircraft's name (empty: none) starts the line, so only the command
    // needs typing; it replaces the previous one if the line still starts with that
    void SetTarget(const std::string& name);
    [[nodiscard]] const std::string& Text() const
    {
        return mBuffer;
    }
    void SetText(std::string text);  // cursor to the end
    void Update(float dt);
    [[nodiscard]] std::optional<std::string> ConsumePendingCommand();
    // Add a line to the log; it fades out after `duration` seconds
    void Post(const std::string& msg, Tone tone = Tone::Info, float duration = 6.f);
    // The log fills the space between `y` and the bar; older messages that don't fit
    // are not shown
    void SetLogTop(float y)
    {
        mLogTop = y;
    }
    void ClearBuffer();
    // A muted line just above the bar: what can be typed next
    void SetHint(std::string hint)
    {
        mHint = std::move(hint);
    }

   private:
    sf::RectangleShape mBackground;
    sf::Text mText;
    std::string mBuffer;
    std::string mPrefill;               // "NAME " of the selected aircraft, or empty
    std::size_t mCursor = 0;            // insertion point in mBuffer
    std::vector<std::string> mHistory;  // sent commands, oldest first
    std::size_t mHistoryPos = 0;        // == size(): not browsing
    std::optional<std::string> mPending;
    struct Message
    {
        sf::Text text;
        float timeLeft;
    };
    std::deque<Message> mLog;  // oldest first
    sf::Vector2f mBarPos;
    float mWidth = 0.f;
    float mLogTop = 0.f;
    std::string mHint;

    void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
};
