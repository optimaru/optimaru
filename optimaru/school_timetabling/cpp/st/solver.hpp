#ifndef ST_SOLVER_HPP
#define ST_SOLVER_HPP

#include <utility>

#include "st/model/domain.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace st {

// Solves the quickstart model with optimaru::Solver on the constraints of constraints.hpp, with
// swap partners of the same class first.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * lesson count, 400,
    // 3200), tuned on the benchmark: 3200 is worse for the small school and best for the large one.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Weight of ruin and recreate as an ordinary move, judged by the acceptance rule; one costs
        // ruinCount * slotRoomCount evaluations. Negative = automatic: 0.2 / slotRoomCount for 900
        // to 1300 cells, else off: on the benchmark it scored 6 % better at 1000 cells, 3 % better
        // at 1200 and 5 % worse at 1480, with no clear gain below 900. 0 = off.
        double ruin_recreate_as_move_weight = -1.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Weight of the best-improvement descent over a nearby lesson pair; ~2 * slotRoomCount
        // evaluations each. 0 = off: weaker here than the move above, because change and swap
        // already sample the same neighbourhood.
        double descent_weight = 0.0;
        int descent_max_sweeps = 4;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // Lessons of one student group are nearby: swaps stay inside the group and the related ruin
        // takes out one group's lessons. A swap that scores several partners and takes the best was
        // worse: it costs too many evaluations.
        bool same_group_nearby = true;
        double same_group_nearby_probability = 0.5;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes the lessons' slotRoom and table.score. Pinned lessons keep their
    // place.
    void solve(Timetable& table);

private:
    Config config_;
};

}  // namespace st

#endif  // ST_SOLVER_HPP
