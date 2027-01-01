#include "bp/score/calculation/score_calculator.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "bp/constraints.hpp"

namespace bp {

void ScoreCalculator::requireBinsInRange(const BinPackingProblem& problem) {
    const int binCount = problem.binCount();
    for (const Item& item : problem.items) {
        if (item.bin < -1 || item.bin >= binCount) {
            throw std::invalid_argument("item '" + item.id + "' has bin " +
                                        std::to_string(item.bin) + ", outside -1.." +
                                        std::to_string(binCount - 1));
        }
    }
}

void ScoreCalculator::prepare(BinPackingProblem& problem) {
    // Checked on every call: binCapacity can be changed later, and `prepared` does not cover it.
    if (problem.binCapacity <= 0) throw std::invalid_argument("bin_capacity must be positive");
    requireBinsInRange(problem);
    if (problem.prepared) return;

    const int n = problem.itemCount();
    std::unordered_map<std::string, int> byId;
    byId.reserve(static_cast<std::size_t>(n));
    constexpr std::int64_t kMaxTotalWeight = std::int64_t{1} << 53;
    std::int64_t totalWeight = 0;
    for (int i = 0; i < n; ++i) {
        const Item& item = problem.items[i];
        if (item.weight <= 0) throw std::invalid_argument("item weights must be positive");
        // At most 2^53, so that every bin load stays exact in an int64 and a double.
        if (item.weight > kMaxTotalWeight - totalWeight) {
            throw std::invalid_argument(
                    "the item weights add up to more than 2^53; use coarser units");
        }
        totalWeight += item.weight;
        if (!byId.emplace(item.id, i).second)
            throw std::invalid_argument("item ids must be unique");
    }

    // Only a colour of two or more items can conflict.
    std::unordered_map<std::string, int> colorCount;
    for (const Item& item : problem.items) {
        if (item.color) ++colorCount[*item.color];
    }
    std::unordered_map<std::string, int> classOf;
    problem.colorClass.assign(static_cast<std::size_t>(n), -1);
    for (int i = 0; i < n; ++i) {
        const Item& item = problem.items[i];
        if (!item.color || colorCount[*item.color] < 2) continue;
        const auto inserted = classOf.emplace(*item.color, static_cast<int>(classOf.size()));
        problem.colorClass[i] = inserted.first->second;
    }
    problem.colorClassCount = static_cast<int>(classOf.size());

    problem.conflictPairs.clear();
    problem.conflictPairs.reserve(problem.conflicts.size());
    problem.conflictPartners.assign(static_cast<std::size_t>(n), {});
    for (const auto& [first, second] : problem.conflicts) {
        const auto left = byId.find(first);
        const auto right = byId.find(second);
        if (left == byId.end() || right == byId.end() || first == second) {
            throw std::invalid_argument("conflict endpoints must be two different item ids (got '" +
                                        first + "', '" + second + "')");
        }
        problem.conflictPairs.emplace_back(left->second, right->second);
        problem.conflictPartners[left->second].push_back(right->second);
        problem.conflictPartners[right->second].push_back(left->second);
    }

    problem.prepared = true;
}

Score ScoreCalculator::score(BinPackingProblem& problem) {
    prepare(problem);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(problem);
    problem.score = calculator.score();
    return problem.score;
}

}  // namespace bp
