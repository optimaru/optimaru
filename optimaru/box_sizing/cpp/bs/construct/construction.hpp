#ifndef BS_CONSTRUCTION_HPP
#define BS_CONSTRUCTION_HPP

#include "bs/model/domain.hpp"
#include "bs/model/pricing.hpp"

namespace bs {

// The construction the Solver runs before the engine. The engine's own places one parcel at a time
// and would open a size for nearly every parcel shape; this greedy decides the sizes first:
//
//   1. The required boxes and those a seed ships in are open. Seeded parcels stay put.
//   2. While no open size takes some parcel, open the size that takes the most
//      such parcels (ties: the cheaper size).
//   3. Then open the size with the largest saving, one at a time: what the
//      parcels that would move to it save, less Pricing::typeWeight. Savings only
//      shrink, so a size is evaluated again only at the top of the queue.
//   4. Every parcel still at -1 goes to the cheapest open size that takes it.
//
// Steps 2 and 3 stop at maxBoxTypes. If some parcel then has no open size, step 4 puts it in the
// cheapest size that takes it: the start is over the limit and CloseBoxMove repairs it. This can
// happen when the candidates do not nest (a tall box and a flat one), since step 2 is not exact, or
// with a seed. Requires ScoreCalculator::prepare. No random draws.
void constructGreedy(BoxSizingProblem& problem, const BoxRanking& ranking);

}  // namespace bs

#endif  // BS_CONSTRUCTION_HPP
