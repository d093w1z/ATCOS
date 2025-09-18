#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "aircraft.hpp"

enum class CommandType
{
    Heading,
    Speed,
    FlightLevel,
    Dct,      // DCT <WAYPOINT> — direct-to waypoint
    Ils,      // ILS <RWY>     — arm ILS approach
    Handoff   // HND           — hand off to adjacent sector
};

struct ParsedCommand
{
    SquawkCode target;
    CommandType type;
    float value = 0.f;
    std::string strValue;  // waypoint name (DCT) or runway id (ILS)
};

struct ParseResult
{
    std::optional<ParsedCommand> command;  // empty on parse error
    std::string error;                     // non-empty on parse error
};

class CommandParser
{
   public:
    [[nodiscard]] static ParseResult Parse(std::string_view input);

   private:
    static std::optional<CommandType> ParseVerb(const std::string& upperToken);
};
