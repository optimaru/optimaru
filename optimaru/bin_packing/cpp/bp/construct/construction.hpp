#ifndef BP_CONSTRUCTION_HPP
#define BP_CONSTRUCTION_HPP

#include <random>
#include <vector>

#include "bp/model/domain.hpp"

namespace bp {

// The construction the Solver runs before the engine: best fit, where the engine's own takes the
// first bin of equal score.

// Item indices by descending weight, then index: the order of the first start.
std::vector<int> descendingOrder(const BinPackingProblem& problem);

// The same with the items of equal weight shuffled among themselves: the order of the parallel
// starts i > 0.
std::vector<int> tieShuffledOrder(const BinPackingProblem& problem, std::mt19937_64& rng);

// Best-fit decreasing around the items that already have a bin, which stay. Each other item of
// `order` goes to the bin with the least room left after it among bins 0..max bin in use (a seed's
// empty gaps too), ties to the lowest index. When it fits nowhere, a new bin is opened after the
// highest one, or the lowest empty one once that would be bin n.
void constructBins(BinPackingProblem& problem, const std::vector<int>& order);

// Relabels the bins 0..k-1 by first appearance in item order. Only a constraint that compares bin
// numbers (disruption_cost) can score that differently. Unassigned items stay -1.
void compactBins(BinPackingProblem& problem);

}  // namespace bp

#endif  // BP_CONSTRUCTION_HPP
