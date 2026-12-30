#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "aircraft.hpp"

enum class CommandType
{
    Heading,
    Speed,
    FlightLevel,
    Dct,      // DCT <WAYPOINT> — direct-to waypoint
    Ils,      // ILS <RWY>     — arm ILS approach
    Handoff,  // HND           — hand off to adjacent sector
    Resume,   // RES / RESUME  — resume own navigation on the route
    Hold,     // HOLD <FIX>    — hold at a fix (published hold, or right turns)
    Accept,   // ACC           — accept the hand-off: take it from the last sector
    Tower     // TWR           — transfer an arrival on the localiser to tower
};

struct ParsedCommand
{
    SquawkCode target;
    CommandType type;
    float value = 0.f;
    // Waypoint name (DCT, HOLD), runway id (ILS), or the way to turn ("L"/"R", TL/TR)
    std::string strValue;
};

struct ParseResult
{
    std::optional<ParsedCommand> command;  // empty on parse error
    std::string error;                     // non-empty on parse error
};

// Several instructions for one aircraft: "1234 FL 40 HDG 120 ILS 27"
struct ParseAllResult
{
    std::vector<ParsedCommand> commands;  // in the order given; empty on error
    std::string error;
};

class CommandParser
{
   public:
    // One instruction: "<squawk> <verb> [argument]"
    [[nodiscard]] static ParseResult Parse(std::string_view input);
    // One or more: "<squawk> <verb> [argument] <verb> [argument] ...". The verbs can also
    // be said as a controller would: "DESCEND 4000 TURN LEFT HEADING 250", see Phraseology
    [[nodiscard]] static ParseAllResult ParseAll(std::string_view input);
    // Radio phrases to verbs: "DESCEND [AND MAINTAIN] [TO] 4000" -> FL 40, "TURN LEFT
    // [HEADING] 250" -> TL 250, "REDUCE [SPEED] [TO] 180 [KT]" -> SPD 180, "[PROCEED]
    // DIRECT [TO] X" -> DCT X, "HOLD AT X" -> HOLD X, "CLEARED [FOR THE] ILS [APPROACH]
    // [RUNWAY] 27" -> ILS 27, "CONTACT TOWER" -> TWR, "CONTACT CENTRE" -> HND, "RADAR
    // CONTACT" -> ACC, "RESUME OWN NAVIGATION" -> RES. Other words pass through.
    [[nodiscard]] static std::vector<std::string> Phraseology(
        const std::vector<std::string>& words);

   private:
    static std::optional<CommandType> ParseVerb(const std::string& upperToken);
    static bool TakesArgument(CommandType verb);  // all but HND, RES, ACC and TWR
};

struct Completion
{
    std::string line;                  // the input with its last word completed
    std::vector<std::string> options;  // the candidates, when more than one fits
};

// Tab completion for the last word of a command: the verb after the aircraft, a fix after
// DCT, a runway after ILS. One match completes the word and adds a space; several extend
// it to their common start and are listed; none leave the line as it is.
[[nodiscard]] Completion CompleteCommand(std::string_view line,
                                         const std::vector<std::string>& fixes,
                                         const std::vector<std::string>& runways);

// A one-line hint for what can come next in `line`: the verbs, what a verb's value looks
// like, or the fixes / runways that fit. Empty when nothing useful can be said.
[[nodiscard]] std::string CommandHint(std::string_view line, const std::vector<std::string>& fixes,
                                      const std::vector<std::string>& runways);
