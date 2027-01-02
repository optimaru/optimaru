#ifndef ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP
#define ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP

#include "st/model/bit_ops.hpp"
#include <cstdint>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"

namespace st::canon {

struct ObjectiveWeights;  // st/score/calculation/objective_weights.hpp

// The score of a timetable: the default assembly (st/canonical_constraints.hpp), built from
// nothing.
class ScoreCalculator {
public:
    // The score of the default constraints, the soft ones at `weights` (default: their default
    // weights), also stored in table.score.
    static Score score(Timetable& table);
    static Score score(Timetable& table, const ObjectiveWeights& weights);

    // Checks the table, fills in the defaults and builds the derived lookups. Does nothing on a
    // table already prepared. Throws std::invalid_argument on invalid input. Scoring and solving
    // call it.
    static void prepare(Timetable& table);

    // Shared with the constraint components.

    // C(n, 2).
    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

    static std::int64_t max0(std::int64_t v) { return v > 0 ? v : 0; }

    // The gaps of one day's busy periods: last - first + 1 - count, 0 for an empty mask.
    static int gapOf(unsigned mask) {
        if (mask == 0) return 0;
        const int hi = 31 - st::bits::clz(mask);
        const int lo = st::bits::ctz(mask);
        return hi - lo + 1 - st::bits::popcount(mask);
    }

    // Over the runs of busy periods of one day: the sum of max(0, length - limit).
    static std::int64_t runExcessOf(unsigned mask, int limit) {
        std::int64_t excess = 0;
        while (mask != 0) {
            mask >>= st::bits::ctz(mask);          // skip to the next run
            const int run = st::bits::ctz(~mask);  // its length
            if (run > limit) excess += run - limit;
            mask >>= run;
        }
        return excess;
    }

    // The cost of one block with k of its groupSize lessons assigned, at `dayPeriods` (sorted in
    // place): (k - 1) minus the pairs of consecutive periods on one day, plus one per missing
    // lesson. Without that charge a single placed lesson of a block would cost nothing. 0 when no
    // lesson is assigned: unassignedLessonsCost charges for those.
    static std::int64_t blockViolation(std::vector<std::pair<int, int>>& dayPeriods,
                                       std::size_t groupSize);
};

}  // namespace st::canon

#endif  // ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP
