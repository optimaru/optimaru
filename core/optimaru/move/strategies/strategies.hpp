// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_STRATEGIES_HPP
#define OPTIMARU_MOVE_STRATEGIES_STRATEGIES_HPP

#include <cstddef>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/move/strategies/descent.hpp"
#include "optimaru/move/strategies/ejection_chain.hpp"
#include "optimaru/move/strategies/granular_local_search.hpp"
#include "optimaru/move/strategies/iterated_local_search.hpp"
#include "optimaru/move/strategies/route_elimination.hpp"
#include "optimaru/move/move_table.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_move.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// The built-in strategies of one solve (StrategySettings): route elimination, the ejection chain,
// the iterated local search, descent, and ruin & recreate as a move. Each is a MoveOperator in this
// directory and an entry of the step's move table, with its weight as its share of steps.
template <typename Solution>
class BuiltinStrategies {
    using Traits = SolutionTraits<Solution>;

public:
    BuiltinStrategies(const Settings& config, const Neighborhoods& nearby,
                      ElementIndex<Solution>& index, RepairPool<Solution>& repairs,
                      RuinPool<Solution>& ruins)
        : route_elimination_(index, repairs.greedy(), config.strategies.route_elimination_max_size),
          descent_(index, nearby, config.strategies.descent_max_sweeps,
                   config.selection.entity_hint, config.strategies.granular_descent,
                   config.strategies.granular_descent_max_segment,
                   config.strategies.granular_descent_candidate_routes, config.unassigned_list),
          ruin_recreate_move_(index, repairs, ruins.operators(), ruins.selector(),
                              config.strategies.ruin_recreate_max_ruin),
          ejection_chain_(index, nearby, config.unassigned_list,
                          config.strategies.ejection_chain_max_steps,
                          config.strategies.ejection_chain_candidate_lists,
                          config.strategies.ejection_chain_max_evaluations),
          granular_local_search_(index, nearby,
                                 config.strategies.iterated_local_search_max_segment),
          ils_ruin_selector_(
                  make_operator_selection_scheme(config.ruin_recreate, ruins.operators().size())),
          iterated_local_search_(
                  index, repairs, granular_local_search_, ruins.operators(), *ils_ruin_selector_,
                  config.strategies.iterated_local_search_min_ruin,
                  config.strategies.iterated_local_search_max_ruin, config.unassigned_list,
                  config.strategies.iterated_local_search_max_evaluations) {
        const StrategySettings& st = config.strategies;
        granular_local_search_.set_mark_near(st.iterated_local_search_near);
        // Sequence only: route elimination declines on assignment solutions and would waste its
        // steps there.
        if constexpr (Traits::shape == Shape::Sequence) {
            if (st.route_elimination_weight > 0.0) {
                shares_.add(st.route_elimination_weight, &route_elimination_);
            }
            if (st.ejection_chain_weight > 0.0) {
                shares_.add(st.ejection_chain_weight, &ejection_chain_);
            }
            if (st.iterated_local_search_weight > 0.0) {
                shares_.add(st.iterated_local_search_weight, &iterated_local_search_);
            }
        }
        if (st.descent_weight > 0.0) {
            shares_.add(st.descent_weight, &descent_);
        }
        if (st.ruin_recreate_weight > 0.0) {
            shares_.add(st.ruin_recreate_weight, &ruin_recreate_move_);
        }
    }

    // The shares point at the members.
    BuiltinStrategies(const BuiltinStrategies&) = delete;
    BuiltinStrategies& operator=(const BuiltinStrategies&) = delete;

    // GranularLocalSearch::set_hard_price.
    void set_hard_price(const HardPrice* price) { granular_local_search_.set_hard_price(price); }

    // How many strategies this solve draws among.
    std::size_t size() const { return shares_.size(); }

    // The strategies and their shares of steps, for the step's move table.
    const StrategyShares<Solution>& shares() const { return shares_; }

private:
    RouteElimination<Solution> route_elimination_;
    Descent<Solution> descent_;
    RuinRecreateMove<Solution> ruin_recreate_move_;
    EjectionChain<Solution> ejection_chain_;
    GranularLocalSearch<Solution> granular_local_search_;
    // Its own ruin weights: its outcomes are measured after the descent.
    std::unique_ptr<OperatorSelectionScheme> ils_ruin_selector_;
    IteratedLocalSearchMove<Solution> iterated_local_search_;
    StrategyShares<Solution> shares_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_STRATEGIES_HPP
