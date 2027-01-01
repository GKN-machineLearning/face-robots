// Seeded random number generator. Same recurrence as util/maths.js:
//   seed = (seed * 9301 + 49297) % 233280
#pragma once
#include <cmath>

namespace fr {

struct Rng {
    double seed = 0.0;

    double seededRandomDouble(double mn, double mx) {
        if (mn == mx) return mn;
        seed = std::fmod(seed * 9301.0 + 49297.0, 233280.0);
        double rnd = seed / 233280.0;
        return mn + rnd * (mx - mn);
    }

    // Math.seededRandom: double result rounded to an integer.
    long long seededRandom(double mn, double mx) {
        return (long long)std::floor(seededRandomDouble(mn, mx) + 0.5);
    }

    // Math.maybeSeededRandom (randsSeeded is always true in the original).
    double maybe(double mn, double mx) { return seededRandomDouble(mn, mx); }
    long long maybeRound(double mn, double mx) { return seededRandom(mn, mx); }
};

} // namespace fr
