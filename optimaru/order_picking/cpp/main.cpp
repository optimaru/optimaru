// Demo: 5 trolleys of 4 buckets (60x40x20 cm) and 8 orders over the catalog of 37 products, solved
// for a few seconds. Prints the trolley paths; fails unless the plan is feasible and complete.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "op/constraints.hpp"
#include "op/model/demo_data.hpp"
#include "op/model/domain.hpp"
#include "op/solver.hpp"

using namespace op;

int main() {
    OrderPickingSolution solution = buildDemoData();

    std::printf("Order picking demo\n");
    std::printf("  trolleys: %d (buckets %d x %d cm3 each)\n",
                static_cast<int>(solution.trolleys.size()), solution.trolleys[0].bucketCount,
                solution.trolleys[0].bucketCapacity);
    std::printf("  orders:   %d, pick tasks: %d\n\n", static_cast<int>(solution.orders.size()),
                static_cast<int>(solution.pickTasks.size()));

    Solver::Config config;
    config.time_limit = std::chrono::seconds(10);
    config.seed = 0;
    config.on_new_best = [](std::int64_t step, const Score& score) {
        std::printf("  new best at step %6lld: %s\n", static_cast<long long>(step),
                    score.str().c_str());
    };
    Solver(config).solve(solution);

    std::printf("\nFinal score: %s\n", solution.score.str().c_str());
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(solution);
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals())
        std::printf("  %-45s %.0f %s\n", total.name.c_str(), total.cost,
                    total.is_hard ? "hard" : "soft");
    std::printf("\n");

    for (const Trolley& trolley : solution.trolleys) {
        std::printf("Trolley %s  (distance %3lld m, %d picks): ", trolley.id.c_str(),
                    static_cast<long long>(calculateDistanceToTravel(solution, trolley)),
                    static_cast<int>(trolley.pickTaskIndices.size()));
        std::printf("%s", trolley.location.shelvingId().c_str());
        for (int pickIndex : trolley.pickTaskIndices) {
            const PickTask& task = solution.pickTasks[pickIndex];
            std::printf(" -> %s@%s", task.id.c_str(), task.location.shelvingId().c_str());
        }
        std::printf(" -> %s\n", trolley.location.shelvingId().c_str());
    }

    // Every pick task must be assigned.
    std::size_t assigned = 0;
    for (const Trolley& trolley : solution.trolleys) assigned += trolley.pickTaskIndices.size();
    if (!solution.score.feasible() || assigned != solution.pickTasks.size()) {
        std::printf(
                "\nFAILED: expected a feasible, fully assigned plan "
                "(got %s, %d/%d assigned)\n",
                solution.score.str().c_str(), static_cast<int>(assigned),
                static_cast<int>(solution.pickTasks.size()));
        return EXIT_FAILURE;
    }
    std::printf("\nFeasible plan: every pick assigned, no bucket shortage.\n");
    return EXIT_SUCCESS;
}
