#ifndef BA_MOVE_CUSTOM_KEMPE_CHAIN_HPP
#define BA_MOVE_CUSTOM_KEMPE_CHAIN_HPP

#include <vector>

#include "ba/model/domain.hpp"
#include "optimaru/move/small/kempe_chain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ba {

// Two stays clash in a bed when they share a night. A long stay that wants another bed meets
// several short ones there, and a swap of one for one would double-book. The Kempe chain
// (core/optimaru/move/small/kempe_chain.hpp) trades all of them at once. Nobody clashes on "no
// bed", and no chain sends its first stay there. A stay without a bed can take one; those it
// clashes with then go without.
struct SharedNight : optimaru::KempeRelation<BedPlan> {
    const optimaru::DecomposedObjective<BedPlan>* calculator;

    explicit SharedNight(const optimaru::DecomposedObjective<BedPlan>& objective)
        : calculator(&objective) {}

    void neighbours(const BedPlan& plan, int entity, int bed, std::vector<int>& out) const {
        if (bed == plan.noBedValue()) return;
        for (int other : calculator->members_of(bed)) {
            if (plan.stays[entity].sameNightCount(plan.stays[other]) > 0) out.push_back(other);
        }
    }

    bool exchangeable(const BedPlan& plan, int, int other) const {
        return other != plan.noBedValue();
    }
};

using KempeChainMove = optimaru::KempeChainMove<BedPlan, SharedNight>;

}  // namespace ba

#endif  // BA_MOVE_CUSTOM_KEMPE_CHAIN_HPP
