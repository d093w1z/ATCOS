#pragma once
#include <istream>
#include <map>
#include <ostream>
#include <string>

// Best score per airport, kept in a small text file: one "<airport> <score>" per line
using BestScores = std::map<std::string, int>;

// Unreadable lines are skipped
[[nodiscard]] BestScores ReadBestScores(std::istream& in);
void WriteBestScores(std::ostream& out, const BestScores& scores);
