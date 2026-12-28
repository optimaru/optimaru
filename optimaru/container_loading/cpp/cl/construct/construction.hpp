#ifndef CL_CONSTRUCT_CONSTRUCTION_HPP
#define CL_CONSTRUCT_CONSTRUCTION_HPP

#include <vector>

#include "cl/model/domain.hpp"

namespace cl {

// Where to insert `item` so that `list` stays in unloading order: before the first item that leaves
// earlier. At the end when there is none, or when the item has no unloadOrder.
int insertPosition(const ContainerLoadingProblem& problem, const std::vector<int>& list, int item);

// Whether `a` is loaded before `b` in a list built from scratch. In this order: what leaves last
// (items without an unloadOrder go with it), required before optional, higher priority, bottomOnly,
// items without a maxLoadOnTop, larger volume, larger base area.
bool loadsBefore(const ContainerLoadingProblem& problem, int a, int b);

// First fit decreasing, by decode. Puts every item that is in no list into a container and leaves
// the lists it finds as they are.
//
// The items go in the order of loadsBefore, but before the size comes the group: the group with the
// most volume first (an item without a group stands for itself). Each item goes into the first
// container that takes it: it is allowed there, the weight and volume hold, and the decode with the
// item has no more unplaced items, stacking excess, unloading pairs, stacking violations or
// segregation pairs than before. Balance, axle loads and stop zones are left to the search. The
// containers with an item of the same group are tried first, then the others in use, then the empty
// ones, cheapest per volume first (ContainerPricing).
//
// An item no container takes goes to the allowed one with the most free volume, without a place.
// Deterministic. The problem must be prepared (ScoreCalculator::prepare).
void constructLoading(ContainerLoadingProblem& problem);

}  // namespace cl

#endif  // CL_CONSTRUCT_CONSTRUCTION_HPP
