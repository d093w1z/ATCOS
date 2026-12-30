#include "command_parser.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>


static std::string ToUpper(const std::string& s)
{
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

bool CommandParser::TakesArgument(CommandType verb)
{
    return verb != CommandType::Handoff && verb != CommandType::Resume &&
           verb != CommandType::Accept && verb != CommandType::Tower;
}

std::optional<CommandType> CommandParser::ParseVerb(const std::string& upperToken)
{
    if (upperToken == "HDG" || upperToken == "TL" || upperToken == "TR")
        return CommandType::Heading;
    if (upperToken == "SPD") return CommandType::Speed;
    if (upperToken == "FL")  return CommandType::FlightLevel;
    if (upperToken == "DCT") return CommandType::Dct;
    if (upperToken == "ILS") return CommandType::Ils;
    if (upperToken == "HND") return CommandType::Handoff;
    if (upperToken == "RES" || upperToken == "RESUME") return CommandType::Resume;
    if (upperToken == "HOLD") return CommandType::Hold;
    if (upperToken == "ACC") return CommandType::Accept;
    if (upperToken == "TWR") return CommandType::Tower;
    return std::nullopt;
}

ParseResult CommandParser::Parse(std::string_view input)
{
    std::istringstream stream{std::string(input)};
    std::string squawkToken, verbToken;

    if (!(stream >> squawkToken))
        return {{}, "Empty command"};
    if (!(stream >> verbToken))
        return {{}, "Missing command verb (HDG, SPD, FL, DCT, ILS, HOLD, RES, ACC, TWR or HND)"};

    SquawkCode squawk;
    try
    {
        squawk.Set(squawkToken);
    }
    catch (const std::exception&)
    {
        return {{}, "Invalid squawk code '" + squawkToken + "' (must be 4 octal digits 0-7)"};
    }

    const std::string verbUpper = ToUpper(verbToken);
    auto verb = ParseVerb(verbUpper);
    if (!verb)
        return {{},
                "Unknown command '" + verbToken +
                    "' (use HDG, SPD, FL, DCT, ILS, HOLD, RES, ACC, TWR or HND)"};

    // HND, RES, ACC and TWR take no argument
    if (!TakesArgument(*verb)) return {ParsedCommand{squawk, *verb, 0.f, {}}, {}};

    // DCT, HOLD and ILS take a string argument
    if (*verb == CommandType::Dct || *verb == CommandType::Hold || *verb == CommandType::Ils)
    {
        std::string nameToken;
        if (!(stream >> nameToken))
        {
            const char* expected = (*verb == CommandType::Ils) ? "runway ID" : "waypoint name";
            return {{}, std::string("Missing ") + expected};
        }
        // Names are checked against the airspace when the command is executed
        return {ParsedCommand{squawk, *verb, 0.f, ToUpper(nameToken)}, {}};
    }

    // HDG, SPD, FL — numeric argument
    std::string valueToken;
    if (!(stream >> valueToken))
        return {{}, "Missing value"};

    float value = 0.f;
    try
    {
        value = std::stof(valueToken);
    }
    catch (const std::exception&)
    {
        return {{}, "Non-numeric value '" + valueToken + "'"};
    }

    if (*verb == CommandType::Heading && (value < 0.f || value > 360.f))
        return {{}, "Heading must be 0-360"};  // 360 is north, as controllers say it
    if ((*verb == CommandType::Speed || *verb == CommandType::FlightLevel) && value < 0.f)
        return {{}, "Value must be >= 0"};

    // TL / TR: turn left / right onto the heading, the long way round if need be
    const std::string turn = verbUpper == "TL" ? "L" : verbUpper == "TR" ? "R" : "";
    return {ParsedCommand{squawk, *verb, value, turn}, {}};
}

std::vector<std::string> CommandParser::Phraseology(const std::vector<std::string>& words)
{
    std::vector<std::string> w;
    for (const auto& word : words)
    {
        std::string up = ToUpper(word);
        up.erase(std::remove(up.begin(), up.end(), ','), up.end());
        if (!up.empty()) w.push_back(up);
    }
    std::vector<std::string> out;
    std::size_t i = 0;
    const auto at = [&](std::size_t k) { return k < w.size() ? w[k] : std::string(); };
    const auto skip = [&](std::initializer_list<const char*> fillers)
    {
        for (bool again = true; again;)
        {
            again = false;
            for (const char* f : fillers)
                if (at(i) == f)
                {
                    ++i;
                    again = true;
                }
        }
    };
    while (i < w.size())
    {
        const std::string word = w[i++];
        if (word == "AND" || word == "THEN") continue;
        if (word == "CLIMB" || word == "DESCEND")
        {
            skip({"AND", "MAINTAIN", "TO", "ALTITUDE"});
            std::string level = at(i++);
            if (level == "FL" || level == "FLIGHT")
            {
                if (at(i) == "LEVEL") ++i;
                level = at(i++);
            }
            else if (level.rfind("FL", 0) == 0)
                level = level.substr(2);
            else if (level.size() >= 4)  // feet: 4000 -> 40
                level = level.substr(0, level.size() - 2);
            skip({"FT", "FEET"});
            out.insert(out.end(), {"FL", level});
        }
        else if (word == "TURN" && (at(i) == "LEFT" || at(i) == "RIGHT"))
        {
            const std::string verb = w[i++] == "LEFT" ? "TL" : "TR";
            skip({"HEADING", "HDG"});
            out.insert(out.end(), {verb, at(i++)});
        }
        else if (word == "FLY" || word == "HEADING")
        {
            skip({"HEADING"});
            out.insert(out.end(), {"HDG", at(i++)});
        }
        else if (word == "REDUCE" || word == "INCREASE" || word == "SPEED")
        {
            skip({"SPEED", "TO"});
            out.insert(out.end(), {"SPD", at(i++)});
            skip({"KT", "KTS", "KNOTS"});
        }
        else if (word == "PROCEED" || word == "DIRECT")
        {
            skip({"DIRECT", "TO"});
            out.insert(out.end(), {"DCT", at(i++)});
        }
        else if (word == "HOLD")
        {
            skip({"AT", "OVER"});
            out.insert(out.end(), {"HOLD", at(i++)});
        }
        else if (word == "CLEARED")
        {
            skip({"FOR", "THE", "ILS", "APPROACH", "RUNWAY", "RWY"});
            out.insert(out.end(), {"ILS", at(i++)});
        }
        else if (word == "CONTACT" && at(i) == "TOWER")
        {
            ++i;
            out.emplace_back("TWR");
        }
        else if (word == "CONTACT" && (at(i) == "CENTRE" || at(i) == "CENTER"))
        {
            ++i;
            out.emplace_back("HND");
        }
        else if (word == "RADAR" && at(i) == "CONTACT")
        {
            ++i;
            out.emplace_back("ACC");
        }
        else if (word == "RESUME")
        {
            skip({"OWN", "NAVIGATION"});
            out.emplace_back("RES");
        }
        else
            out.push_back(word);
    }
    return out;
}

ParseAllResult CommandParser::ParseAll(std::string_view input)
{
    std::istringstream stream{std::string(input)};
    std::vector<std::string> words;
    for (std::string w; stream >> w;) words.push_back(w);
    if (words.size() < 2) return {{}, Parse(input).error};  // its message for these cases
    const auto spoken = Phraseology({words.begin() + 1, words.end()});
    words.resize(1);
    words.insert(words.end(), spoken.begin(), spoken.end());
    if (words.size() < 2) return {{}, Parse(words[0]).error};

    // Each clause is a verb and, except for HND and RES, its argument: one at a time
    ParseAllResult result;
    for (std::size_t i = 1; i < words.size();)
    {
        std::string clause = words[0] + " " + words[i];
        const auto verb = ParseVerb(ToUpper(words[i]));
        const bool takesArgument = !verb || TakesArgument(*verb);
        if (takesArgument && i + 1 < words.size()) clause += " " + words[i + 1];
        auto one = Parse(clause);
        if (!one.command) return {{}, one.error};
        result.commands.push_back(*one.command);
        i += takesArgument ? 2 : 1;
    }
    return result;
}

namespace
{
const std::vector<std::string> kVerbs{"HDG",  "SPD", "FL",  "DCT", "ILS",
                                      "HOLD", "RES", "HND", "ACC", "TWR"};

bool TakesArgument(const std::string& verb)
{
    return verb == "HDG" || verb == "SPD" || verb == "FL" || verb == "DCT" || verb == "ILS" ||
           verb == "HOLD";
}

// What the word at `index` is: "" = a verb, a verb = that verb's argument, nullopt = the
// callsign or past something unknown. Clauses follow each other: FL 40 HDG 120 ...
std::optional<std::string> Slot(const std::vector<std::string>& words, std::size_t index)
{
    if (index == 0) return std::nullopt;
    std::size_t i = 1;
    while (i < index)
    {
        if (std::find(kVerbs.begin(), kVerbs.end(), words[i]) == kVerbs.end()) return std::nullopt;
        if (!TakesArgument(words[i]))
        {
            ++i;
            continue;
        }
        if (i + 1 == index) return words[i];
        i += 2;
    }
    return std::string{};
}

struct Word
{
    std::vector<std::string> words;
    std::size_t index;
    std::string word;  // the part typed so far
};

Word LastWord(std::string_view line)
{
    Word w;
    std::istringstream stream{std::string(line)};
    for (std::string s; stream >> s;) w.words.push_back(ToUpper(s));
    const bool newWord = line.empty() || line.back() == ' ';
    w.index = newWord ? w.words.size() : w.words.size() - 1;
    w.word = newWord ? std::string{} : w.words.back();
    return w;
}

std::vector<std::string> Matches(const std::vector<std::string>& candidates,
                                 const std::string& word)
{
    std::vector<std::string> out;
    for (const auto& c : candidates)
        if (c.rfind(word, 0) == 0) out.push_back(c);
    return out;
}

const std::vector<std::string>* Candidates(const std::optional<std::string>& slot,
                                           const std::vector<std::string>& fixes,
                                           const std::vector<std::string>& runways)
{
    if (!slot) return nullptr;
    if (slot->empty()) return &kVerbs;
    if (*slot == "DCT" || *slot == "HOLD") return &fixes;
    if (*slot == "ILS") return &runways;
    return nullptr;
}

std::string Join(const std::vector<std::string>& items, std::size_t max)
{
    std::string out;
    for (std::size_t i = 0; i < items.size() && i < max; ++i) out += (i ? " " : "") + items[i];
    if (items.size() > max) out += " ...";
    return out;
}
}  // namespace

Completion CompleteCommand(std::string_view line, const std::vector<std::string>& fixes,
                           const std::vector<std::string>& runways)
{
    const Word w = LastWord(line);
    const auto* candidates = Candidates(Slot(w.words, w.index), fixes, runways);
    if (!candidates) return {std::string(line), {}};

    const std::vector<std::string> matches = Matches(*candidates, w.word);
    if (matches.empty()) return {std::string(line), {}};

    std::string common = matches.front();
    for (const auto& m : matches)
        common.resize(std::mismatch(common.begin(), common.end(), m.begin(), m.end()).first -
                      common.begin());
    std::string out(line.substr(0, line.size() - w.word.size()));
    out += common;
    if (matches.size() == 1) return {out + " ", {}};
    return {out, matches};
}

std::string CommandHint(std::string_view line, const std::vector<std::string>& fixes,
                        const std::vector<std::string>& runways)
{
    const Word w = LastWord(line);
    if (w.index == 0) return {};  // the strip bay says how to pick an aircraft
    const auto slot = Slot(w.words, w.index);
    if (!slot) return {};  // spoken phraseology or a typo: the parser will say
    if (slot->empty())
    {
        const auto matches = Matches(kVerbs, w.word);
        if (matches.empty()) return {};
        std::string hint = Join(matches, kVerbs.size());
        if (w.index == 1 && w.word.empty())
            hint += "  or say it: DESCEND 4000, TURN LEFT HEADING 250";
        else if (w.index > 1 && w.word.empty())
            hint = "Enter sends, or add " + hint;
        return hint;
    }
    if (*slot == "HDG") return "heading 0-360, e.g. HDG 090";
    if (*slot == "SPD") return "speed in knots, e.g. SPD 210";
    if (*slot == "FL") return "level: FL 40 = 4000 ft, FL 120 = FL120";
    const auto* candidates = Candidates(slot, fixes, runways);
    const auto matches = Matches(*candidates, w.word);
    return matches.empty() ? std::string{} : Join(matches, 8);
}
