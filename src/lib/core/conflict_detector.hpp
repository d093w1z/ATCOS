#pragma once
#include <map>
#include <vector>

#include "aircraft.hpp"

struct ConflictPair
{
    SquawkCode a;
    SquawkCode b;
    float horizSep;       // horizontal distance (NM)
    unsigned int vertSep; // |FL_a - FL_b|
};

struct SeparationMinima
{
    // 3 NM horizontal (terminal radar standard)
    float horizontal = 3.f;
    // 1000 ft vertical = 10 FL (ICAO standard below FL290)
    unsigned int vertical = 10U;
};

class ConflictDetector
{
    SeparationMinima mMinima;

   public:
    explicit ConflictDetector(SeparationMinima minima = {});


    [[nodiscard]] std::vector<ConflictPair> Detect(
        const std::map<SquawkCode, Aircraft>& entities) const;

    [[nodiscard]] const SeparationMinima& GetMinima() const { return mMinima; }
};
