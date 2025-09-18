#pragma once
#include <map>
#include <memory>
#include <vector>

#include "aircraft.hpp"

struct ConflictPair
{
    SquawkCode a;
    SquawkCode b;
    float horizSep;       // Euclidean distance between centers (screen units)
    unsigned int vertSep; // |FL_a - FL_b|
};

struct SeparationMinima
{
    // 3 nm horizontal at 15 px/nm display scale = 45 px (ICAO TRACON standard)
    float horizontal = 45.f;
    // 1000 ft vertical = 10 FL (ICAO standard below FL290)
    unsigned int vertical = 10U;
};

class ConflictDetector
{
    SeparationMinima mMinima;

   public:
    explicit ConflictDetector(SeparationMinima minima = {});

    [[nodiscard]] std::vector<ConflictPair> Detect(
        const std::map<SquawkCode, std::shared_ptr<Aircraft>>& entities) const;

   private:
    static float HorizontalDistance(const Aircraft& a, const Aircraft& b);
};
