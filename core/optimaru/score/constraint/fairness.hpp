// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP

#include <cmath>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace optimaru {

// How unevenly a load (shifts, games, meetings of two teams) is spread over
// `itemCount` items, from the running sums a constraint keeps as members join
// and leave: sqrt(sumOfSquares - sumOfLoads^2 / itemCount), the root of the
// sum of squared deviations from the mean; 0 when itemCount == 0. Rounded to
// 6 significant figures, HALF_EVEN, so a calculator that reaches the same sums
// by another path (a running total, a full recompute) reports the same double.
inline double unfairnessFromAggregates(std::int64_t sumOfLoads, std::int64_t sumOfSquares,
                                       int itemCount) {
    if (itemCount == 0) return 0.0;
    // ssd = sum(load^2) - sum(load)^2 / n (identical to the n==1 special
    // case, where it is always 0).
    double ssd = static_cast<double>(sumOfSquares) -
                 (static_cast<double>(sumOfLoads) * sumOfLoads) / static_cast<double>(itemCount);
    if (ssd < 0) ssd = 0;
    const double root = std::sqrt(ssd);
    if (root == 0.0) return 0.0;
    // Round to 6 significant figures, HALF_EVEN. Avoid log10()/pow() and
    // floating-point environment changes in the per-move hot path: the loop
    // finds ceil(log10(root)) with comparisons.
    int digitsBeforePoint = 0;
    double magnitude = 1.0;
    if (root > 1.0) {
        while (magnitude < root) {
            magnitude *= 10.0;
            ++digitsBeforePoint;
        }
    } else {
        while (magnitude / 10.0 >= root) {
            magnitude /= 10.0;
            --digitsBeforePoint;
        }
    }
    double factor = 1.0;
    const int exponent = 6 - digitsBeforePoint;
    if (exponent >= 0) {
        for (int i = 0; i < exponent; ++i) factor *= 10.0;
    } else {
        for (int i = 0; i > exponent; --i) factor /= 10.0;
    }
    const double scaled = root * factor;
    const double lower = std::floor(scaled);
    const double fraction = scaled - lower;
    const double rounded = fraction > 0.5 || (fraction == 0.5 && std::fmod(lower, 2.0) != 0.0)
                                   ? lower + 1.0
                                   : lower;
    return rounded / factor;
}

// The same over a list of loads.
template <typename Load>
double unfairness(const std::vector<Load>& loads) {
    static_assert(std::is_integral<Load>::value, "loads are whole counts");
    std::int64_t sum = 0;
    std::int64_t sumOfSquares = 0;
    for (const Load load : loads) {
        sum += static_cast<std::int64_t>(load);
        sumOfSquares += static_cast<std::int64_t>(load) * static_cast<std::int64_t>(load);
    }
    return unfairnessFromAggregates(sum, sumOfSquares, static_cast<int>(loads.size()));
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP
