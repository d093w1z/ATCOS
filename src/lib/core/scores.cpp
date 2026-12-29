#include "scores.hpp"

#include <sstream>

BestScores ReadBestScores(std::istream& in)
{
    BestScores scores;
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream fields(line);
        std::string airport;
        int score = 0;
        if (fields >> airport >> score) scores[airport] = score;
    }
    return scores;
}

void WriteBestScores(std::ostream& out, const BestScores& scores)
{
    for (const auto& [airport, score] : scores) out << airport << ' ' << score << '\n';
}
