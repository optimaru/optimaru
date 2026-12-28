#ifndef PDP_MOVE_CUSTOM_PAIR_INTACT_HPP
#define PDP_MOVE_CUSTOM_PAIR_INTACT_HPP

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "pdp/model/domain.hpp"

namespace pdp {

// Whether both stops of a request are unassigned, or on one route with the pickup first. O(1), read
// from the engine's element index.
inline bool pairIntact(const PdpRoutePlan& plan, const optimaru::OperatorContext<PdpRoutePlan>& ctx,
                       const Delivery& delivery) {
    const int pool = optimaru::SolutionTraits<PdpRoutePlan>::unassigned_list(plan);
    const int pickupList = ctx.element_list[delivery.pickupNodeIndex];
    const int dropoffList = ctx.element_list[delivery.dropoffNodeIndex];
    if (pickupList != dropoffList) return false;
    if (pickupList == pool)
        return true;  // both parked: a dropped request is coupled, just
                      // both unassigned
    return ctx.element_position[delivery.pickupNodeIndex] <
           ctx.element_position[delivery.dropoffNodeIndex];
}

}  // namespace pdp

#endif  // PDP_MOVE_CUSTOM_PAIR_INTACT_HPP
