// A move library for the knapsack: docs/move-libraries.md walks through it.
//
//     from optimaru import knapsack, moves
//
//     config = knapsack.SolverConfig()
//     config.custom_moves.libraries = [moves.build("knapsack_moves.cpp")]
//     solution = knapsack.solve(problem, config=config)

// [tutorial:knapsack]
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "ks/model/domain.hpp"

// Puts an item in together with all it requires, and takes others out until that fits.
class PutInBundle final : public optimaru::BatchMove<ks::KnapsackProblem> {
public:
    const char* name() const override { return "put_in_bundle"; }

    bool propose(const ks::KnapsackProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int count = problem.itemCount();
        std::vector<int> bundle;
        std::vector<bool> in_bundle(count);
        const auto add = [&](int item) {
            if (!in_bundle[item]) bundle.push_back(item);
            in_bundle[item] = true;
        };
        add(optimaru::random_index(rng, count));
        for (std::size_t i = 0; i < bundle.size(); ++i) {  // grows as it goes
            for (int required : problem.items[bundle[i]].requiredItems) add(required);
        }

        std::int64_t weight = problem.totalWeight();
        for (int item : bundle) {
            if (problem.items[item].isSelected()) continue;
            changes.push_back({item, ks::kSelected});
            weight += problem.items[item].weight;
        }
        if (changes.empty()) return false;  // nothing to do this time

        const int first = optimaru::random_index(rng, count);
        for (int i = 0; i < count && weight > problem.capacity; ++i) {
            const int item = (first + i) % count;
            if (in_bundle[item] || !problem.items[item].isSelected()) continue;
            changes.push_back({item, ks::kNotSelected});
            weight -= problem.items[item].weight;
        }
        return true;
    }
};

OPTIMARU_MOVE_LIBRARY(ks::KnapsackProblem, moves, problem) {
    moves.add_move_operator(std::make_unique<PutInBundle>());
}
// [/tutorial:knapsack]
