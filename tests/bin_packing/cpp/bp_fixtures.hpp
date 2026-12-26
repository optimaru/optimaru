// Helpers shared by bp_test and bp_plugin_test.
#ifndef BP_TEST_FIXTURES_HPP
#define BP_TEST_FIXTURES_HPP

#include <cstddef>
#include <iterator>
#include <vector>

#include "bp/constraints.hpp"
#include "bp/score/calculation/score_calculator.hpp"

namespace bp_fixtures {

// The default constraints, in catalog order: the order of rawTotals() and
// asList().
inline const char* const kConstraintNames[] = {"binCapacityCost", "colorConflictCost",
                                               "itemConflictCost", "loadBalanceCost",
                                               "usedBinsCost"};
inline constexpr std::size_t kConstraintCount = std::size(kConstraintNames);

// Each component's unit costs summed, in assembly (catalog) order: the full
// recompute's RawCosts in list form.
inline std::vector<double> rawTotals(const bp::DecomposedCalculator& calculator) {
    std::vector<double> totals;
    for (const auto& entry : calculator.constraint_costs()) {
        double sum = 0.0;
        for (double cost : entry.unit_costs) sum += cost;
        totals.push_back(sum);
    }
    return totals;
}

// The full recompute's five raw totals, in catalog order.
inline std::vector<double> asList(const bp::RawCosts& raw) {
    return {static_cast<double>(raw.binCapacity), static_cast<double>(raw.colorConflict),
            static_cast<double>(raw.itemConflict), static_cast<double>(raw.loadBalance),
            static_cast<double>(raw.usedBins)};
}

}  // namespace bp_fixtures

#endif  // BP_TEST_FIXTURES_HPP
