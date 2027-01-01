// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_POOL_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_POOL_HPP

#include <memory>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/random.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/related.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/route.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/sisr.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/worst.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/settings.hpp"

namespace optimaru {

// The ruin operators of one solve, built-in ones first, and the adaptive selection over them. The
// stagnation kick and the ruin & recreate move draw through selector() and report their outcomes to
// it.
template <typename Solution>
class RuinPool {
    using Traits = SolutionTraits<Solution>;

public:
    RuinPool(const RuinRecreateSettings& settings,
             const std::vector<std::unique_ptr<RuinOperator<Solution>>>& custom)
        : sisr_(settings.sisr_max_string_removals, settings.sisr_max_string_size),
          operators_{&random_, &related_, &worst_} {
        // Sequence shape only: on assignment both fall back to the random ruin, which would triple
        // its selection weight.
        if constexpr (Traits::shape == Shape::Sequence) {
            if (settings.sisr_ruin) operators_.push_back(&sisr_);
            if (settings.route_ruin) operators_.push_back(&route_);
        }
        for (const auto& op : custom) operators_.push_back(op.get());
        selector_ = make_operator_selection_scheme(settings, operators_.size());
    }

    // operators_ points at the members.
    RuinPool(const RuinPool&) = delete;
    RuinPool& operator=(const RuinPool&) = delete;

    const std::vector<RuinOperator<Solution>*>& operators() const { return operators_; }
    OperatorSelectionScheme& selector() { return *selector_; }

private:
    RandomRuin<Solution> random_;
    RelatedRuin<Solution> related_;
    WorstRuin<Solution> worst_;
    SisrRuin<Solution> sisr_;
    RouteRuin<Solution> route_;
    std::vector<RuinOperator<Solution>*> operators_;
    std::unique_ptr<OperatorSelectionScheme> selector_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_POOL_HPP
