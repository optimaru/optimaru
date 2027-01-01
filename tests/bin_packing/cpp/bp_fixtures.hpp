// Helpers shared by bp_test and bp_plugin_test.
#ifndef BP_TEST_FIXTURES_HPP
#define BP_TEST_FIXTURES_HPP

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "bp/constraints.hpp"
#include "bp/score/calculation/score_calculator.hpp"

namespace bp_fixtures {

// The constraint names, in catalog order.
inline const char* const kConstraintNames[] = {"binCapacityCost", "colorConflictCost",
                                               "itemConflictCost", "usedBinsCost"};
inline constexpr std::size_t kConstraintCount = std::size(kConstraintNames);

inline bp::Item makeItem(const std::string& id, std::int64_t weight, int bin = -1,
                         const char* color = nullptr) {
    bp::Item item;
    item.id = id;
    item.weight = weight;
    item.bin = bin;
    if (color != nullptr) item.color = std::string(color);
    return item;
}

// Each component's unit costs summed, in catalog order.
inline std::vector<double> rawTotals(const bp::DecomposedCalculator& calculator) {
    std::vector<double> totals;
    for (const auto& entry : calculator.constraint_costs()) {
        double sum = 0.0;
        for (double cost : entry.unit_costs) sum += cost;
        totals.push_back(sum);
    }
    return totals;
}

// The raw totals of the full recompute, in catalog order.
inline std::vector<double> asList(const bp::RawCosts& raw) {
    return {static_cast<double>(raw.binCapacity), static_cast<double>(raw.colorConflict),
            static_cast<double>(raw.itemConflict), static_cast<double>(raw.usedBins)};
}

}  // namespace bp_fixtures

#endif  // BP_TEST_FIXTURES_HPP
