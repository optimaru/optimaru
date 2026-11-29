// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SEARCH_MOVE_TABLE_HPP
#define OPTIMARU_SEARCH_MOVE_TABLE_HPP

#include <cmath>
#include <random>
#include <stdexcept>
#include <utility>
#include <string>
#include <vector>

#include "optimaru/search/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// MoveTable
// ---------------------------------------------------------------------------
// What one step moves with, chosen by ONE draw over one table:
//
//   each built-in strategy   its weight (StrategySettings::*_weight), a share
//                            of all steps;
//   the use case's moves     CustomMoveSettings::share of all steps: on these
//                            the adaptive selector picks one of the use case's
//                            moves or the move mix, by what each has found;
//   the move mix             every step left.
//
// The strategies carry fixed shares and the use case's moves an adaptive
// one because of how the two were measured (StrategySettings records why an
// adaptive weight loses for the strategies; the use case's moves were tuned
// against the move mix, which is why the mix stays a choice of the selector
// on their steps). An entry with share 0 is not in the table.
//
// Shares are of all steps. Strategies whose weights add up to 1 or more take
// every step, in proportion to their weights: the move mix and the use case's
// moves then get none (before this table, each strategy drew on its own and
// the mix kept the product of the misses). The use case's moves get at most
// what the strategies leave.
template <typename Solution>
class MoveTable {
public:
    // A strategy of the table and its share of steps.
    struct Strategy {
        double weight;
        MoveOperator<Solution>* op;
    };

    // What the draw picked: a strategy, the use case's moves, or (neither)
    // the move mix.
    struct Pick {
        MoveOperator<Solution>* strategy = nullptr;
        bool use_case_moves = false;
    };

    // A backstop for check_move_table, which refuses the same settings by
    // their Python names before a solve touches the problem: an infinite
    // weight, or weights whose sum is not finite, would take every entry
    // after them with them in one draw. (A NaN weight is skipped by the
    // callers' weight > 0 tests before it gets here.)
    void add_strategy(double weight, MoveOperator<Solution>* op) {
        if (!std::isfinite(weight)) {
            throw std::invalid_argument(std::string("the weight of the built-in strategy ") +
                                        op->name() + " must be a finite number");
        }
        if (!std::isfinite(strategy_total_ + weight)) {
            throw std::invalid_argument("the strategy weights must add up to a finite number");
        }
        if (weight <= 0.0) return;
        strategies_.push_back({weight, op});
        strategy_total_ += weight;
    }

    // How many strategies are in the table.
    std::size_t strategy_count() const { return strategies_.size(); }

    // One draw. `use_case_share` is this step's share of the use case's moves
    // (0 when it has none; it can change during a solve, see
    // AcceptanceSettings::later_stage_custom_move_share). A table with
    // nothing to choose between draws nothing, so a solve with no strategy
    // and either no use-case moves or all steps for them uses no random
    // number here.
    Pick draw(std::mt19937_64& rng, double use_case_share) const {
        Pick pick;
        if (!(use_case_share > 0.0)) use_case_share = 0.0;  // NaN too: no share
        if (strategies_.empty()) {
            if (use_case_share >= 1.0) pick.use_case_moves = true;
            if (use_case_share >= 1.0 || use_case_share <= 0.0) return pick;
        }
        double u = random_unit(rng);
        if (strategy_total_ > 1.0) u *= strategy_total_;
        for (const Strategy& s : strategies_) {
            if (u < s.weight) {
                pick.strategy = s.op;
                return pick;
            }
            u -= s.weight;
        }
        if (strategy_total_ >= 1.0) return pick;  // rounding left u past the last strategy
        pick.use_case_moves = u < use_case_share;
        return pick;
    }

private:
    std::vector<Strategy> strategies_;
    double strategy_total_ = 0.0;
};

// Refuses move-table settings a draw cannot use, by their Python names: a
// strategy weight, the use-case share or its later-stage factor that is not
// a finite number, or strategy weights whose sum is not. Every strategy
// weight is checked whatever the solution's shape, also the sequence-only
// ones an assignment solve does not register. Solver::solve and
// solve_multistart call it before anything is touched.
inline void check_move_table(const Settings& settings) {
    const StrategySettings& st = settings.strategies;
    const std::pair<const char*, double> weights[] = {
            {"strategies.route_elimination_weight", st.route_elimination_weight},
            {"strategies.ejection_chain_weight", st.ejection_chain_weight},
            {"strategies.iterated_local_search_weight", st.iterated_local_search_weight},
            {"strategies.descent_weight", st.descent_weight},
            {"strategies.ruin_recreate_weight", st.ruin_recreate_weight},
    };
    double total = 0.0;
    for (const auto& [name, weight] : weights) {
        if (!std::isfinite(weight)) {
            throw std::invalid_argument(std::string(name) + " must be a finite number");
        }
        if (weight > 0.0) total += weight;
    }
    if (!std::isfinite(total)) {
        throw std::invalid_argument(
                "the strategies.*_weight settings must add up to a finite number");
    }
    if (!std::isfinite(settings.custom_moves.share)) {
        throw std::invalid_argument("custom_moves.share must be a finite number");
    }
    if (!std::isfinite(settings.acceptance.later_stage_custom_move_share)) {
        throw std::invalid_argument(
                "acceptance.later_stage_custom_move_share must be a finite number");
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_SEARCH_MOVE_TABLE_HPP
