#include "command_parser.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

#include "waypoint.hpp"

static std::string ToUpper(const std::string& s)
{
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

std::optional<CommandType> CommandParser::ParseVerb(const std::string& upperToken)
{
    if (upperToken == "HDG") return CommandType::Heading;
    if (upperToken == "SPD") return CommandType::Speed;
    if (upperToken == "FL")  return CommandType::FlightLevel;
    if (upperToken == "DCT") return CommandType::Dct;
    if (upperToken == "ILS") return CommandType::Ils;
    if (upperToken == "HND") return CommandType::Handoff;
    return std::nullopt;
}

ParseResult CommandParser::Parse(std::string_view input)
{
    std::istringstream stream{std::string(input)};
    std::string squawkToken, verbToken;

    if (!(stream >> squawkToken))
        return {{}, "Empty command"};
    if (!(stream >> verbToken))
        return {{}, "Missing command verb (HDG, SPD, FL, DCT, ILS, or HND)"};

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
        return {{}, "Unknown command '" + verbToken + "' (use HDG, SPD, FL, DCT, ILS, or HND)"};

    // HND requires no argument
    if (*verb == CommandType::Handoff)
        return {ParsedCommand{squawk, *verb, 0.f, {}}, {}};

    // DCT and ILS take a string argument
    if (*verb == CommandType::Dct || *verb == CommandType::Ils)
    {
        std::string nameToken;
        if (!(stream >> nameToken))
        {
            const char* expected = (*verb == CommandType::Dct) ? "waypoint name" : "runway ID";
            return {{}, std::string("Missing ") + expected};
        }
        const std::string nameUpper = ToUpper(nameToken);

        if (*verb == CommandType::Dct)
        {
            if (!FindWaypoint(nameUpper))
                return {{}, "Unknown waypoint '" + nameUpper + "'"};
        }

        return {ParsedCommand{squawk, *verb, 0.f, nameUpper}, {}};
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
