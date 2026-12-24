// A move library for vehicle routing, a use case whose solution is lists: docs/move-libraries.md
// walks through it.
//
//     from optimaru import moves, vehicle_routing
//
//     config = vehicle_routing.SolverConfig()
//     config.custom_moves.libraries = [moves.build("vehicle_routing_moves.cpp")]
//     solution = vehicle_routing.solve(problem, config=config)

// [tutorial:vehicle-routing]
#include <algorithm>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "vrp/model/domain.hpp"

using Plan = vrp::VehicleRoutePlan;

// A vehicle starts its round at another visit: what came last now comes first.
class StartElsewhere final : public optimaru::ListBatchMove<Plan> {
public:
    const char* name() const override { return "start_elsewhere"; }

    bool propose(const Plan& plan, std::mt19937_64& rng,
                 std::vector<optimaru::ListChange>& changes) override {
        const int vehicle = optimaru::random_index(rng, static_cast<int>(plan.vehicles.size()));
        std::vector<int> visits = plan.vehicles[vehicle].visitIndices;
        const int count = static_cast<int>(visits.size());
        if (count < 2) return false;  // nothing to do this time
        const int first = 1 + optimaru::random_index(rng, count - 1);
        std::rotate(visits.begin(), visits.begin() + first, visits.end());
        changes.push_back({vehicle, visits});
        return true;
    }
};

OPTIMARU_MOVE_LIBRARY(Plan, moves, plan) {
    moves.add_move_operator(std::make_unique<StartElsewhere>());
}
// [/tutorial:vehicle-routing]
