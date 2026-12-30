#include "CommandInput.hpp"
#include "Theme.hpp"
#include "UiFont.hpp"

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <algorithm>
#include <cstdint>
#include <sstream>
#include <utility>

namespace
{
constexpr std::size_t kMaxLogLines = 10;
constexpr float kLogRowPx = 17.f;
constexpr float kFadeSec = 0.5f;
}  // namespace

CommandInput::CommandInput() : mText(UiFont()) {}

void CommandInput::Initialize(sf::Vector2f position, float width)
{
    mBackground.setPosition(position);
    mBackground.setSize({width, theme::Px(theme::kCommandBarPx)});
    mBackground.setFillColor(theme::Alpha(theme::kPanel, 220));
    mBackground.setOutlineColor(theme::Alpha(theme::kBorder, 160));
    mBackground.setOutlineThickness(1.f);
    mText.setCharacterSize(theme::TextPx(12));
    mText.setFillColor(theme::kGood);
    mText.setPosition({position.x + theme::Px(6.f), position.y + theme::Px(5.f)});
    mText.setString("> _");
    mBarPos = position;
    mWidth = width;
}

void CommandInput::HandleEvent(const std::optional<sf::Event>& event, bool arrowKeys)
{
    if (!event) return;
    using Key = sf::Keyboard::Key;

    if (const auto* kp = event->getIf<sf::Event::KeyPressed>())
    {
        const auto recall = [this](std::size_t pos)
        {
            mHistoryPos = pos;
            mBuffer = pos < mHistory.size() ? mHistory[pos] : std::string{};
            mCursor = mBuffer.size();
        };
        switch (kp->code)
        {
            case Key::Backspace:
                if (mCursor > 0) mBuffer.erase(--mCursor, 1);
                break;
            case Key::Delete:
                if (mCursor < mBuffer.size()) mBuffer.erase(mCursor, 1);
                break;
            case Key::Enter:
            {
                if (!HasText()) break;
                if (mHistory.empty() || mHistory.back() != mBuffer) mHistory.push_back(mBuffer);
                std::string command = std::move(mBuffer);
                ClearBuffer();
                mPending = std::move(command);
                break;
            }
            case Key::Escape:  // back to just the name; with nothing typed the caller deselects
                ClearBuffer();
                break;
            case Key::Home:
                mCursor = 0;
                break;
            case Key::End:
                mCursor = mBuffer.size();
                break;
            case Key::Left:
                if (arrowKeys && mCursor > 0) --mCursor;
                break;
            case Key::Right:
                if (arrowKeys && mCursor < mBuffer.size()) ++mCursor;
                break;
            case Key::Up:
                if (arrowKeys && mHistoryPos > 0) recall(mHistoryPos - 1);
                break;
            case Key::Down:
                if (arrowKeys && mHistoryPos < mHistory.size()) recall(mHistoryPos + 1);
                break;
            default:
                break;
        }
    }

    if (const auto* te = event->getIf<sf::Event::TextEntered>())
    {
        const char32_t ch = te->unicode;
        if (ch >= 32 && ch < 127) mBuffer.insert(mCursor++, 1, static_cast<char>(ch));
    }
}

void CommandInput::Update(float dt)
{
    for (auto& message : mLog) message.timeLeft -= dt;
    mLog.erase(std::remove_if(mLog.begin(), mLog.end(),
                              [](const Message& m) { return m.timeLeft <= 0.f; }),
               mLog.end());
}

void CommandInput::SetTarget(const std::string& name)
{
    const std::string prefill = name.empty() ? "" : name + " ";
    if (!HasText())
        mBuffer = prefill;
    else if (!mPrefill.empty() && !prefill.empty() && mBuffer.rfind(mPrefill, 0) == 0)
        mBuffer.replace(0, mPrefill.size(), prefill);
    mPrefill = prefill;
    mCursor = mBuffer.size();
}

void CommandInput::SetText(std::string text)
{
    mBuffer = std::move(text);
    mCursor = mBuffer.size();
}

void CommandInput::ClearBuffer()
{
    mBuffer = mPrefill;
    mPending.reset();
    mCursor = mBuffer.size();
    mHistoryPos = mHistory.size();
}

std::optional<std::string> CommandInput::ConsumePendingCommand()
{
    return std::exchange(mPending, std::nullopt);
}

void CommandInput::Post(const std::string& msg, Tone tone, float duration)
{
    // Wrap at spaces to the bar's width (the font is monospaced)
    const sf::Text probe(UiFont(), "MMMMMMMMMM", theme::TextPx(12));
    const auto perLine = static_cast<std::size_t>(
        std::max(8.f, (mWidth - theme::Px(12.f)) / (probe.getLocalBounds().size.x / 10.f) - 1.f));
    std::string wrapped;
    std::size_t lineLen = 0;
    std::istringstream words(msg);
    for (std::string word; words >> word;)
    {
        while (word.size() > perLine)  // a word longer than a line: break it
        {
            wrapped += (lineLen ? "\n" : "") + word.substr(0, perLine);
            word.erase(0, perLine);
            lineLen = perLine;
        }
        if (lineLen && lineLen + 1 + word.size() > perLine)
        {
            wrapped += '\n';
            lineLen = 0;
        }
        else if (lineLen)
        {
            wrapped += ' ';
            ++lineLen;
        }
        wrapped += word;
        lineLen += word.size();
    }
    sf::Text text(UiFont(), wrapped, theme::TextPx(12));
    text.setFillColor(tone == Tone::Error     ? theme::kAlertText
                      : tone == Tone::Ok      ? theme::kGood
                      : tone == Tone::Warning ? theme::kWarning
                                              : theme::kText);
    mLog.push_back({std::move(text), duration});
    if (mLog.size() > kMaxLogLines) mLog.pop_front();
}

void CommandInput::draw(sf::RenderTarget& target, sf::RenderStates states) const
{
    target.draw(mBackground, states);
    sf::Text text = mText;
    text.setString("> " + mBuffer);
    target.draw(text, states);

    // Caret: an underline under the insertion point
    static constexpr std::size_t kPromptChars = 2;
    const sf::Vector2f at = text.findCharacterPos(kPromptChars + mCursor);
    const float charWidth = text.findCharacterPos(1).x - text.findCharacterPos(0).x;
    sf::RectangleShape caret({charWidth, theme::Px(2.f)});
    caret.setPosition({at.x, at.y + theme::Px(13.f)});
    caret.setFillColor(text.getFillColor());
    target.draw(caret, states);

    // Messages above the bar, newest lowest, as many as fit below the log's top
    const float rowPx = theme::Px(kLogRowPx);
    float y = mBarPos.y - theme::Px(4.f);
    if (!mHint.empty())
    {
        sf::Text hint = mText;
        hint.setCharacterSize(theme::TextPx(11));
        hint.setFillColor(theme::kTextMuted);
        hint.setString(mHint);
        // One line: cut it to the bar's width
        while (hint.getString().getSize() > 1 &&
               hint.getLocalBounds().size.x > mWidth - theme::Px(16.f))
            hint.setString(hint.getString().substring(0, hint.getString().getSize() - 1));
        y -= rowPx;
        hint.setPosition({mBarPos.x + theme::Px(8.f), y});
        target.draw(hint, states);
    }
    for (auto it = mLog.rbegin(); it != mLog.rend(); ++it)
    {
        const std::string str = it->text.getString().toAnsiString();
        const auto lines = static_cast<float>(1 + std::count(str.begin(), str.end(), '\n'));
        y -= rowPx * lines + theme::Px(3.f);
        if (y < mLogTop) break;
        const float alpha = std::min(it->timeLeft / kFadeSec, 1.f);
        sf::Text row = it->text;
        row.setCharacterSize(theme::TextPx(12));  // the UI scale may have changed
        row.setLineSpacing(rowPx / row.getFont().getLineSpacing(row.getCharacterSize()));
        sf::Color c = row.getFillColor();
        c.a = static_cast<std::uint8_t>(255.f * alpha);
        row.setFillColor(c);
        row.setPosition({mBarPos.x + theme::Px(8.f), y});
        target.draw(row, states);
    }
}
