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
    if (upperToken == "HDG") return CommandType::Heading;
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

    if (*verb == CommandType::Heading && (value < 0.f || value >= 360.f))
        return {{}, "Heading must be in [0, 360)"};
    if ((*verb == CommandType::Speed || *verb == CommandType::FlightLevel) && value < 0.f)
        return {{}, "Value must be >= 0"};

    return {ParsedCommand{squawk, *verb, value, {}}, {}};
}

ParseAllResult CommandParser::ParseAll(std::string_view input)
{
    std::istringstream stream{std::string(input)};
    std::vector<std::string> words;
    for (std::string w; stream >> w;) words.push_back(w);
    if (words.size() < 2) return {{}, Parse(input).error};  // its message for these cases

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

Completion CompleteCommand(std::string_view line, const std::vector<std::string>& fixes,
                           const std::vector<std::string>& runways)
{
    static const std::vector<std::string> kVerbs{"HDG",  "SPD", "FL",  "DCT", "ILS",
                                                 "HOLD", "RES", "HND", "ACC", "TWR"};
    std::vector<std::string> words;
    std::istringstream stream{std::string(line)};
    for (std::string w; stream >> w;) words.push_back(ToUpper(w));
    const bool newWord = line.empty() || line.back() == ' ';
    const std::size_t index = newWord ? words.size() : words.size() - 1;
    const std::string word = newWord ? std::string{} : words.back();

    const std::vector<std::string>* candidates = nullptr;
    if (index == 1)
        candidates = &kVerbs;
    else if (index == 2 && (words[1] == "DCT" || words[1] == "HOLD"))
        candidates = &fixes;
    else if (index == 2 && words[1] == "ILS")
        candidates = &runways;
    if (!candidates) return {std::string(line), {}};

    std::vector<std::string> matches;
    for (const auto& c : *candidates)
        if (c.rfind(word, 0) == 0) matches.push_back(c);
    if (matches.empty()) return {std::string(line), {}};

    std::string common = matches.front();
    for (const auto& m : matches)
        common.resize(std::mismatch(common.begin(), common.end(), m.begin(), m.end()).first -
                      common.begin());
    std::string out(line.substr(0, line.size() - word.size()));
    out += common;
    if (matches.size() == 1) return {out + " ", {}};
    return {out, matches};
}
