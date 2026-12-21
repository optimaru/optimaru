#ifndef PDP_SEARCH_MOVES_PAIR_INTACT_HPP
#define PDP_SEARCH_MOVES_PAIR_INTACT_HPP

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "pdp/model/domain.hpp"

namespace pdp {

// Whether a request's coupling constraints currently hold, read from the engine's
// live element index (O(1), no scoring).
inline bool pairIntact(const PdpRoutePlan& plan, const optimaru::OperatorContext<PdpRoutePlan>& ctx,
                       const Delivery& delivery) {
    const int pool = optimaru::SolutionTraits<PdpRoutePlan>::unassigned_list(plan);
    const int pickupList = ctx.element_list[delivery.pickupNodeIndex];
    const int dropoffList = ctx.element_list[delivery.dropoffNodeIndex];
    if (pickupList != dropoffList) return false;
    if (pickupList == pool)
        return true;  // both parked: a dropped request is coupled, just
                      // unrouted
    return ctx.element_position[delivery.pickupNodeIndex] <
           ctx.element_position[delivery.dropoffNodeIndex];
}

}  // namespace pdp

#endif  // PDP_SEARCH_MOVES_PAIR_INTACT_HPP
