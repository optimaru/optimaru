#ifndef KS_CONSTRUCTION_HPP
#define KS_CONSTRUCTION_HPP

#include <vector>

#include "ks/model/domain.hpp"

namespace ks {

// The items by descending value / weight, equal ones in item order. The greedy takes them in this
// order, and CoreRepackMove cuts its windows from it.
std::vector<int> densityOrder(const KnapsackProblem& problem);

// The greedy construction: takes the items in densityOrder() while the selected weight fits the
// capacity, and looks at nothing else. The Python reference of the tests does the same.
//
// `fixed` has one entry per item: 0 or 1 is kept, -1 is decided here. Returns 0 or 1 per item.
// Needs ScoreCalculator::prepare(problem). Throws std::invalid_argument when `fixed` has another
// length or another value.
std::vector<int> greedySelection(const KnapsackProblem& problem, const std::vector<int>& fixed);

// Decides every item; with problem.warmStart only the undecided ones. Every item is 0 or 1
// afterwards.
void constructSelection(KnapsackProblem& problem);

}  // namespace ks

#endif  // KS_CONSTRUCTION_HPP
