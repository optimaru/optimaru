#include "ks/score/calculation/score_calculator.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ks/constraints.hpp"

namespace ks {

namespace {

[[noreturn]] void invalid(const std::string& message) { throw std::invalid_argument(message); }

// The weights, the values and the usages of a resource each add up to at most 2^53, so that every
// total stays exact in an int64 and a double.
constexpr std::int64_t kMaxTotal = std::int64_t{1} << 53;

void addBounded(std::int64_t& total, std::int64_t amount, const std::string& what) {
    if (amount > kMaxTotal - total)
        invalid("the " + what + " add up to more than 2^53; use coarser units");
    total += amount;
}

void requireItem(const KnapsackProblem& problem, int index, const std::string& where) {
    if (index < 0 || index >= problem.itemCount()) {
        invalid(where + ": item index " + std::to_string(index) + " is out of range (0.." +
                std::to_string(problem.itemCount() - 1) + ")");
    }
}

}  // namespace

void ScoreCalculator::prepare(KnapsackProblem& problem) {
    const int n = problem.itemCount();
    if (problem.capacity < 0)
        invalid("capacity must be >= 0, not " + std::to_string(problem.capacity));

    std::unordered_map<std::string, int> resourceIndex;
    for (std::size_t r = 0; r < problem.resources.size(); ++r) {
        const Resource& resource = problem.resources[r];
        if (resource.capacity < 0) invalid("resource '" + resource.id + "': capacity must be >= 0");
        if (!resourceIndex.emplace(resource.id, static_cast<int>(r)).second)
            invalid("resource '" + resource.id + "' is declared more than once");
    }

    std::int64_t totalWeight = 0;
    std::int64_t totalValue = 0;
    std::unordered_map<std::string, std::int64_t> totalUsage;
    std::unordered_set<std::string> itemIds;
    problem.itemResources.assign(n, {});
    for (int i = 0; i < n; ++i) {
        const Item& item = problem.items[i];
        const std::string where = "item '" + item.id + "'";
        if (!itemIds.insert(item.id).second)
            invalid("item id '" + item.id + "' is used more than once");
        if (item.weight <= 0)
            invalid(where + ": weight must be > 0, not " + std::to_string(item.weight));
        if (item.value < 0)
            invalid(where + ": value must be >= 0, not " + std::to_string(item.value));
        if (item.selected < kUndecided || item.selected > kSelected) {
            invalid(where + ": selected must be -1, 0 or 1, not " + std::to_string(item.selected));
        }
        addBounded(totalWeight, item.weight, "item weights");
        addBounded(totalValue, item.value, "item values");
        for (const auto& [resource, amount] : item.resourceUsage) {
            if (amount < 0) invalid(where + ": usage of resource '" + resource + "' must be >= 0");
            addBounded(totalUsage[resource], amount, "usages of resource '" + resource + "'");
            const auto found = resourceIndex.find(resource);
            if (found != resourceIndex.end() && amount != 0)
                problem.itemResources[i].emplace_back(found->second, amount);
        }
        for (int required : item.requiredItems) requireItem(problem, required, where + " requires");
    }

    problem.mandatoryCount.assign(n, 0);
    for (int index : problem.mandatoryItems) {
        requireItem(problem, index, "mandatory items");
        ++problem.mandatoryCount[index];
    }
    problem.forbiddenCount.assign(n, 0);
    for (int index : problem.forbiddenItems) {
        requireItem(problem, index, "forbidden items");
        ++problem.forbiddenCount[index];
    }
    for (int i = 0; i < n; ++i) {
        if (problem.mandatoryCount[i] > 0 && problem.forbiddenCount[i] > 0)
            invalid("item '" + problem.items[i].id + "' cannot be both mandatory and forbidden");
    }

    problem.itemGroups.assign(n, {});
    for (std::size_t g = 0; g < problem.selectionGroups.size(); ++g) {
        const SelectionGroup& group = problem.selectionGroups[g];
        const std::string where = "selection group '" + group.id + "'";
        std::unordered_set<int> seen;
        for (int index : group.items) {
            requireItem(problem, index, where);
            if (!seen.insert(index).second) invalid(where + ": item ids must be unique");
            problem.itemGroups[index].push_back(static_cast<int>(g));
        }
        const int size = static_cast<int>(group.items.size());
        if (group.minSelected < 0 || (group.maxSelected && *group.maxSelected < 0))
            invalid(where + ": bounds must be >= 0");
        if (group.minSelected > group.effectiveMax() || group.effectiveMax() > size)
            invalid(where + ": bounds must fit the number of items");
    }

    problem.dependencies.clear();
    problem.dependenciesAsItem.assign(n, {});
    problem.dependenciesAsRequired.assign(n, {});
    for (int i = 0; i < n; ++i) {
        for (int required : problem.items[i].requiredItems) {
            const int d = static_cast<int>(problem.dependencies.size());
            problem.dependencies.push_back({i, required});
            if (required == i) continue;  // a self-dependency never counts
            problem.dependenciesAsItem[i].push_back(d);
            problem.dependenciesAsRequired[required].push_back(d);
        }
    }
    problem.prepared = true;
}

Score ScoreCalculator::score(KnapsackProblem& problem) {
    prepare(problem);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(problem);
    problem.score = calculator.score();
    return problem.score;
}

}  // namespace ks
