// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP

#include <cmath>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace optimaru {

// How unevenly a load is spread over `item_count` items, from running sums: sqrt(sum_of_squares -
// sum_of_loads^2 / item_count), the root of the summed squared deviations from the mean; 0 for no
// items. Rounded to 6 significant figures, HALF_EVEN, so that a running total and a full recompute
// report the same double.
inline double unfairness_from_aggregates(std::int64_t sum_of_loads, std::int64_t sum_of_squares,
                                         int item_count) {
    if (item_count == 0) return 0.0;
    double ssd =
            static_cast<double>(sum_of_squares) -
            (static_cast<double>(sum_of_loads) * sum_of_loads) / static_cast<double>(item_count);
    if (ssd < 0) ssd = 0;
    const double root = std::sqrt(ssd);
    if (root == 0.0) return 0.0;
    // Finds ceil(log10(root)) with comparisons, since log10()/pow() are too slow for every move.
    int digits_before_point = 0;
    double magnitude = 1.0;
    if (root > 1.0) {
        while (magnitude < root) {
            magnitude *= 10.0;
            ++digits_before_point;
        }
    } else {
        while (magnitude / 10.0 >= root) {
            magnitude /= 10.0;
            --digits_before_point;
        }
    }
    double factor = 1.0;
    const int exponent = 6 - digits_before_point;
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
    std::int64_t sum_of_squares = 0;
    for (const Load load : loads) {
        sum += static_cast<std::int64_t>(load);
        sum_of_squares += static_cast<std::int64_t>(load) * static_cast<std::int64_t>(load);
    }
    return unfairness_from_aggregates(sum, sum_of_squares, static_cast<int>(loads.size()));
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_FAIRNESS_HPP
