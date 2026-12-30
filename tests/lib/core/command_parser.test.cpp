#include <gtest/gtest.h>
#include "core/command_parser.hpp"

TEST(CommandParser, ValidHeadingCommand)
{
    auto r = CommandParser::Parse("1234 HDG 090");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Heading);
    EXPECT_FLOAT_EQ(r.command->value, 90.f);
    EXPECT_EQ(r.command->target.GetString(), "1234");
    EXPECT_TRUE(r.error.empty());
}

TEST(CommandParser, ValidSpeedCommand)
{
    auto r = CommandParser::Parse("5670 SPD 120");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Speed);
    EXPECT_FLOAT_EQ(r.command->value, 120.f);
}

TEST(CommandParser, ValidFlightLevelCommand)
{
    auto r = CommandParser::Parse("0000 FL 50");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::FlightLevel);
    EXPECT_FLOAT_EQ(r.command->value, 50.f);
}

TEST(CommandParser, CaseInsensitiveVerb)
{
    EXPECT_TRUE(CommandParser::Parse("1234 hdg 090").command.has_value());
    EXPECT_TRUE(CommandParser::Parse("1234 Hdg 090").command.has_value());
    EXPECT_TRUE(CommandParser::Parse("1234 spd 100").command.has_value());
    EXPECT_TRUE(CommandParser::Parse("1234 fl 30").command.has_value());
}

TEST(CommandParser, InvalidSquawkDigit)
{
    auto r = CommandParser::Parse("1289 HDG 090");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, InvalidSquawkLength)
{
    auto r = CommandParser::Parse("12 HDG 090");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, UnknownVerb)
{
    auto r = CommandParser::Parse("1234 ALT 100");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, NonNumericValue)
{
    auto r = CommandParser::Parse("1234 HDG abc");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, EmptyInput)
{
    auto r = CommandParser::Parse("");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, MissingValue)
{
    auto r = CommandParser::Parse("1234 HDG");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, MissingVerbAndValue)
{
    auto r = CommandParser::Parse("1234");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, HeadingOutOfRange)
{
    auto r = CommandParser::Parse("1234 HDG 361");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, HeadingNorthIs360)
{
    auto r = CommandParser::Parse("1234 TL 360");
    ASSERT_TRUE(r.command.has_value()) << r.error;
    EXPECT_FLOAT_EQ(r.command->value, 360.f);
}

TEST(CommandParser, NegativeHeading)
{
    auto r = CommandParser::Parse("1234 HDG -10");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, NegativeSpeed)
{
    auto r = CommandParser::Parse("1234 SPD -5");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

TEST(CommandParser, ZeroHeadingIsValid)
{
    auto r = CommandParser::Parse("1234 HDG 0");
    EXPECT_TRUE(r.command.has_value());
    EXPECT_FLOAT_EQ(r.command->value, 0.f);
}

TEST(CommandParser, ZeroSpeedIsValid)
{
    auto r = CommandParser::Parse("1234 SPD 0");
    EXPECT_TRUE(r.command.has_value());
    EXPECT_FLOAT_EQ(r.command->value, 0.f);
}

// ── DCT (direct-to waypoint) ─────────────────────────────────────────────────

TEST(CommandParser, DctValidWaypoint)
{
    auto r = CommandParser::Parse("1234 DCT ALPHA");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Dct);
    EXPECT_EQ(r.command->strValue, "ALPHA");
    EXPECT_FLOAT_EQ(r.command->value, 0.f);
    EXPECT_TRUE(r.error.empty());
}

TEST(CommandParser, DctCaseInsensitive)
{
    auto r = CommandParser::Parse("1234 dct bravo");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Dct);
    EXPECT_EQ(r.command->strValue, "BRAVO");
}

TEST(CommandParser, DctAllKnownWaypoints)
{
    for (const char* wp : {"ALPHA", "BRAVO", "CHARLIE", "DELTA", "ECHO"})
    {
        std::string cmd = std::string("1234 DCT ") + wp;
        auto r = CommandParser::Parse(cmd);
        EXPECT_TRUE(r.command.has_value()) << "Failed for waypoint: " << wp;
        if (r.command) EXPECT_EQ(r.command->strValue, std::string(wp));
    }
}

TEST(CommandParser, DctNameCheckedLater)
{
    // The parser doesn't know the airspace; Simulation::Execute rejects unknown fixes
    auto r = CommandParser::Parse("1234 DCT FOXTROT");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->strValue, "FOXTROT");
}

TEST(CommandParser, HoldAtAFix)
{
    auto r = CommandParser::Parse("1234 hold alpar");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Hold);
    EXPECT_EQ(r.command->strValue, "ALPAR");
    EXPECT_FALSE(CommandParser::Parse("1234 HOLD").command.has_value());
}

TEST(CommandParser, AcceptAndTowerTakeNoArgument)
{
    auto all = CommandParser::ParseAll("1234 ACC FL 80");
    ASSERT_EQ(all.commands.size(), 2u);
    EXPECT_EQ(all.commands[0].type, CommandType::Accept);
    EXPECT_EQ(all.commands[1].type, CommandType::FlightLevel);
    auto r = CommandParser::Parse("1234 twr");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Tower);
}

TEST(CommandParser, DctMissingWaypointName)
{
    auto r = CommandParser::Parse("1234 DCT");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

// ── ILS (instrument landing system) ─────────────────────────────────────────

TEST(CommandParser, IlsValid)
{
    auto r = CommandParser::Parse("1234 ILS 27");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Ils);
    EXPECT_EQ(r.command->strValue, "27");
    EXPECT_TRUE(r.error.empty());
}

TEST(CommandParser, IlsCaseInsensitive)
{
    auto r = CommandParser::Parse("1234 ils 09");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Ils);
    EXPECT_EQ(r.command->strValue, "09");
}

TEST(CommandParser, IlsMissingRunwayId)
{
    auto r = CommandParser::Parse("1234 ILS");
    EXPECT_FALSE(r.command.has_value());
    EXPECT_FALSE(r.error.empty());
}

// ── HND (handoff) ─────────────────────────────────────────────────────────────

TEST(CommandParser, HandoffValid)
{
    auto r = CommandParser::Parse("1234 HND");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Handoff);
    EXPECT_TRUE(r.error.empty());
}

TEST(CommandParser, HandoffCaseInsensitive)
{
    auto r = CommandParser::Parse("1234 hnd");
    ASSERT_TRUE(r.command.has_value());
    EXPECT_EQ(r.command->type, CommandType::Handoff);
}

TEST(CommandCompletion, CompletesVerbsFixesAndRunways)
{
    const std::vector<std::string> fixes{"ALPHA", "ALPINE", "BRAVO"};
    const std::vector<std::string> runways{"27L", "27R"};

    EXPECT_EQ(CompleteCommand("1234 hd", fixes, runways).line, "1234 HDG ");
    EXPECT_EQ(CompleteCommand("1234 DCT b", fixes, runways).line, "1234 DCT BRAVO ");

    // Several matches: their common start, and the list
    const auto alp = CompleteCommand("1234 DCT A", fixes, runways);
    EXPECT_EQ(alp.line, "1234 DCT ALP");
    EXPECT_EQ(alp.options, (std::vector<std::string>{"ALPHA", "ALPINE"}));
    const auto rwy = CompleteCommand("1234 ILS ", fixes, runways);
    EXPECT_EQ(rwy.line, "1234 ILS 27");
    EXPECT_EQ(rwy.options.size(), 2u);

    // Nothing to complete: unchanged
    EXPECT_EQ(CompleteCommand("1234 DCT X", fixes, runways).line, "1234 DCT X");
    EXPECT_EQ(CompleteCommand("12", fixes, runways).line, "12");
    EXPECT_EQ(CompleteCommand("1234 HDG 2", fixes, runways).line, "1234 HDG 2");
    EXPECT_EQ(CompleteCommand("", fixes, runways).line, "");
}

TEST(CommandCompletion, CompletesLaterClauses)
{
    const std::vector<std::string> fixes{"ALPHA", "BRAVO"};
    const std::vector<std::string> runways{"27L"};
    EXPECT_EQ(CompleteCommand("1234 FL 40 dc", fixes, runways).line, "1234 FL 40 DCT ");
    EXPECT_EQ(CompleteCommand("1234 RES DCT b", fixes, runways).line, "1234 RES DCT BRAVO ");
}

TEST(CommandHint, SaysWhatCanComeNext)
{
    const std::vector<std::string> fixes{"ALPHA", "BRAVO"};
    const std::vector<std::string> runways{"27L"};
    EXPECT_EQ(CommandHint("", fixes, runways), "");
    EXPECT_NE(CommandHint("TLN825 ", fixes, runways).find("HDG SPD FL"), std::string::npos);
    EXPECT_NE(CommandHint("TLN825 ", fixes, runways).find("DESCEND 4000"), std::string::npos);
    EXPECT_EQ(CommandHint("TLN825 H", fixes, runways), "HDG HOLD HND");
    EXPECT_NE(CommandHint("TLN825 HDG ", fixes, runways).find("0-360"), std::string::npos);
    EXPECT_EQ(CommandHint("TLN825 DCT ", fixes, runways), "ALPHA BRAVO");
    EXPECT_EQ(CommandHint("TLN825 ILS ", fixes, runways), "27L");
    EXPECT_EQ(CommandHint("TLN825 FL 40 ", fixes, runways).rfind("Enter sends", 0), 0u);
    EXPECT_EQ(CommandHint("TLN825 DESCEND ", fixes, runways), "");
}

TEST(CommandParser, ParseAllReadsSeveralInstructions)
{
    const auto r = CommandParser::ParseAll("1234 fl 40 HDG 120 ils 27r hnd");
    ASSERT_TRUE(r.error.empty()) << r.error;
    ASSERT_EQ(r.commands.size(), 4U);
    EXPECT_EQ(r.commands[0].type, CommandType::FlightLevel);
    EXPECT_FLOAT_EQ(r.commands[0].value, 40.f);
    EXPECT_EQ(r.commands[1].type, CommandType::Heading);
    EXPECT_EQ(r.commands[2].type, CommandType::Ils);
    EXPECT_EQ(r.commands[2].strValue, "27R");
    EXPECT_EQ(r.commands[3].type, CommandType::Handoff);
}

TEST(CommandParser, ParseAllStopsAtTheFirstError)
{
    EXPECT_EQ(CommandParser::ParseAll("1234 FL 40 HDG").error, "Missing value");
    EXPECT_NE(CommandParser::ParseAll("1234 FL 40 XYZ 1").error.find("Unknown command"),
              std::string::npos);
    EXPECT_FALSE(CommandParser::ParseAll("1234").error.empty());
    EXPECT_TRUE(CommandParser::ParseAll("1234 FL 40 XYZ 1").commands.empty());
}

// ── Phraseology ──────────────────────────────────────────────────────────────

namespace
{
std::string Canonical(const std::string& said)
{
    const auto all = CommandParser::ParseAll("1234 " + said);
    if (all.commands.empty()) return "error: " + all.error;
    std::string out;
    for (const auto& c : all.commands)
    {
        static const char* kNames[] = {"HDG", "SPD", "FL",   "DCT", "ILS",
                                       "HND", "RES", "HOLD", "ACC", "TWR"};
        out += (out.empty() ? "" : " ") + std::string(kNames[static_cast<int>(c.type)]);
        if (!c.strValue.empty()) out += " " + c.strValue;
        if (c.value != 0.f) out += " " + std::to_string(static_cast<int>(c.value));
    }
    return out;
}
}  // namespace

TEST(Phraseology, SaidAsAControllerWould)
{
    EXPECT_EQ(Canonical("descend 4000"), "FL 40");
    EXPECT_EQ(Canonical("DESCEND AND MAINTAIN 3000 FT"), "FL 30");
    EXPECT_EQ(Canonical("climb FL120"), "FL 120");
    EXPECT_EQ(Canonical("climb to flight level 90"), "FL 90");
    EXPECT_EQ(Canonical("turn left heading 250"), "HDG L 250");
    EXPECT_EQ(Canonical("TURN RIGHT 090"), "HDG R 90");
    EXPECT_EQ(Canonical("fly heading 180"), "HDG 180");
    EXPECT_EQ(Canonical("reduce speed to 180 knots"), "SPD 180");
    EXPECT_EQ(Canonical("increase 220"), "SPD 220");
    EXPECT_EQ(Canonical("proceed direct to alpha"), "DCT ALPHA");
    EXPECT_EQ(Canonical("hold at LAMAR"), "HOLD LAMAR");
    EXPECT_EQ(Canonical("cleared ILS approach runway 27R"), "ILS 27R");
    EXPECT_EQ(Canonical("contact tower"), "TWR");
    EXPECT_EQ(Canonical("contact center"), "HND");
    EXPECT_EQ(Canonical("radar contact"), "ACC");
    EXPECT_EQ(Canonical("resume own navigation"), "RES");
}

TEST(Phraseology, MixesWithTheShortFormsInOneMessage)
{
    EXPECT_EQ(Canonical("descend 4000, turn left heading 250 and reduce 180"),
              "FL 40 HDG L 250 SPD 180");
    EXPECT_EQ(Canonical("FL 40 TR 120 cleared ILS 27"), "FL 40 HDG R 120 ILS 27");
}
