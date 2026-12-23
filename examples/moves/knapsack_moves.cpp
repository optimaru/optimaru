// A move library for the knapsack: docs/move-libraries.md walks through it.
//
//     from optimaru import knapsack, moves
//
//     config = knapsack.SolverConfig()
//     config.custom_moves.libraries = [moves.build("knapsack_moves.cpp")]
//     solution = knapsack.solve(problem, config=config)

// [tutorial:knapsack]
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "ks/model/domain.hpp"

// Takes one item out of the knapsack and puts in as many others as then fit.
class Trade final : public optimaru::BatchMove<ks::KnapsackProblem> {
public:
    const char* name() const override { return "trade"; }

    bool propose(const ks::KnapsackProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int count = problem.itemCount();
        const int out = optimaru::random_index(rng, count);
        if (!problem.items[out].isSelected()) return false;  // nothing to do this time
        changes.push_back({out, ks::kNotSelected});

        std::int64_t room = problem.capacity - problem.totalWeight() + problem.items[out].weight;
        const int first = optimaru::random_index(rng, count);
        for (int i = 0; i < count; ++i) {
            const int in = (first + i) % count;
            const ks::Item& item = problem.items[in];
            if (in == out || item.isSelected() || item.weight > room) continue;
            changes.push_back({in, ks::kSelected});
            room -= item.weight;
        }
        return changes.size() > 1;
    }
};

OPTIMARU_MOVE_LIBRARY(ks::KnapsackProblem, moves, problem) {
    moves.add_move_operator(std::make_unique<Trade>());
}
// [/tutorial:knapsack]
