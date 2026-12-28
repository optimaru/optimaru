#ifndef CL_SCORE_CALCULATION_PACKING_HPP
#define CL_SCORE_CALCULATION_PACKING_HPP

#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "cl/model/domain.hpp"

namespace cl {

// The decoder: from a container's loading order to the places of its items, one item after the
// other, by the extreme-point rule (Crainic, Perboli and Tadei).
//
//   - It keeps the corners an item may be put at ("points"). An empty
//     container has one, its origin.
//   - An item goes to the first point, in (x, z, y) order, where an allowed
//     orientation is feasible: inside the container (up to fillHeight),
//     overlapping nothing, at least minSupportRatio of its base supported, and
//     on the floor when it is bottomOnly.
//   - Of the orientations feasible there, it takes the one with the most axes
//     along which the free room is a whole multiple of its size, so that equal
//     items line up. An item with an unloadOrder takes the shallowest along x
//     first. Ties: the order of ScoreCalculator::prepare.
//   - A placed item covers points and adds up to six: its three far corners,
//     each slid back along the two other axes to the next item or wall.
//   - An item without a point is unplaced. It stays in the list and changes
//     nothing for the items after it. The same goes for an item whose
//     allowedContainers leave this container out, and for an optional one
//     that would put the placed weight above maxWeight.
//
// A place can also break something: an unloading order or a stop zone (it "blocks"), or a load
// limit, a stacking rule, a layer limit or a segregation distance (it "overloads"). The item goes
// to the first point that breaks nothing. With an unloadOrder it prefers one within the depth its
// stop already reaches, so that a stop fills its cross-section first. When every place breaks
// something, the first that only blocks, the first that overloads and leaving the item out are
// weighed by problem.breakWeights and the cheapest is taken.
//
// The places depend only on the facts, the break weights, the container and its list, and item k's
// place only on items 0 .. k: a list that shares its first k items with a decoded one is decoded
// from k on.

struct Box {
    int item = -1;      // index into ContainerLoadingProblem::items
    int position = -1;  // its place in the list (unplaced items count)
    int x = 0;
    int y = 0;
    int z = 0;
    int length = 0;        // along x, after rotation
    int width = 0;         // along y
    int height = 0;        // along z
    int order = kNoOrder;  // the item's unloadOrder, kNoOrder = none
    bool byHand = false;   // the item's manualUnload
    static constexpr int kNoOrder = std::numeric_limits<int>::min();
};

// One candidate corner, with the list positions that made it and covered it.
struct Point {
    static constexpr int kOpen = std::numeric_limits<int>::max();
    int x = 0;
    int y = 0;
    int z = 0;
    int born = -1;     // position whose placement added it; -1 = the origin
    int died = kOpen;  // position whose placement covered it; kOpen = still free
    // How far the room reaches from a free point along x, y and z, to the first box its ray meets
    // or the wall. Measured when first needed (room[0] < 0 until then) and kept up as items are
    // placed.
    int room[3] = {-1, -1, -1};
};

// One container's list, decoded.
struct Packing {
    std::vector<int> members;       // the list
    std::vector<int> boxOf;         // per list position: its index in `boxes`, -1 = unplaced
    std::vector<Box> boxes;         // the placed items, in loading order
    std::vector<Point> points;      // sorted by (x, z, y); covered ones stay, marked
    std::int64_t loadedVolume = 0;  // volume of the placed items
    std::int64_t loadedWeight = 0;  // weight of the placed items
    int usedLength = 0;             // largest x + length of a placed item

    // cells[c]: the indices, increasing, of the boxes whose x-range meets [c * cellLength, (c + 1)
    // * cellLength). A box is checked only against the boxes of its own cells.
    int cellLength = 1;
    std::vector<std::vector<int>> cells;
    // Per cell, the lowest and highest unloadOrder of its boxes (INT_MAX / INT_MIN when none has
    // one).
    std::vector<int> cellLowOrder;
    std::vector<int> cellHighOrder;
    // (z + height, index into `boxes`), sorted: what an item at height z can stand on is one run.
    std::vector<std::pair<int, int>> tops;

    // With load limits only. Per box: the load on it (kept current on the boxes that carry a
    // limit), whether it carries a limit or stands, directly or not, on one that does, and what it
    // stands on: supportBox[supportStart[b] .. supportStart[b + 1]), with the share of its load by
    // contact area in supportShare.
    std::vector<double> carried;
    std::vector<char> bearsLimit;
    std::vector<int> supportStart;
    std::vector<int> supportBox;
    std::vector<double> supportShare;
    // With layer limits only. Per box: its layer (1 = on the floor) and the number of items in the
    // tallest column on it. The supports above are kept then too.
    std::vector<int> level;
    std::vector<int> above;

    int unplaced() const { return static_cast<int>(members.size() - boxes.size()); }

    // Costs that are not sums along the list, computed when first asked for (-1 = not yet).
    mutable std::int64_t stackingExcess = -1;
    mutable std::int64_t unloadingBlocks = -1;
    mutable int balancePerMille = -1;
    mutable std::int64_t stackingViolations = -1;
    mutable std::int64_t balanceExcess = -1;
    mutable std::int64_t segregationPairs = -1;
    mutable std::int64_t axleExcess = -1;
    // Only with optional items or priorities (-1 = not yet).
    mutable std::int64_t unplacedCost = -1;
    mutable std::int64_t optionalCost = 0;
    mutable std::int64_t optionalWeight = 0;
};

// Decodes `members` as the loading order of `container` into `out`. `out` already holds a decode of
// the first `keep` members for this container; with keep = 0 it may hold anything. The result does
// not depend on `keep`.
void decode(const ContainerLoadingProblem& problem, int container, const std::vector<int>& members,
            Packing& out, int keep = 0);

// For tests: the room from `point`, measured afresh (what Point::room caches).
void measureRoom(const ContainerLoadingProblem& problem, int container, const Packing& packing,
                 const Point& point, int room[3]);

// For tests: whether an item that leaves at `order` would block a placed box or be blocked by one,
// as the decoder checks it, and the number of such boxes, counted over every box.
bool wouldBlock(const ContainerLoadingProblem& problem, const Packing& packing, int order,
                bool byHand, const Point& point, const Orientation& o);
int pairsAdded(const ContainerLoadingProblem& problem, const Packing& packing, int order,
               bool byHand, const Point& point, const Orientation& o);

// The raw costs of one decoded container, shared by the constraint components and ScoreCalculator.

// unplacedItemCost: the priorities of the unplaced items that are not optional.
std::int64_t unplacedCost(const ContainerLoadingProblem& problem, const Packing& packing);

// optionalItemCost: the priorities of the unplaced optional items.
std::int64_t optionalCost(const ContainerLoadingProblem& problem, const Packing& packing);

// The weight containerWeightCost does not count.
std::int64_t unplacedOptionalWeight(const ContainerLoadingProblem& problem, const Packing& packing);

// segregationCost: the pairs of placed items whose classes may not share a container, or that are
// closer than their classes must keep.
std::int64_t segregationPairs(const ContainerLoadingProblem& problem, const Packing& packing);

// The axle loads of a container with two axle groups, at departure and after each stop in
// increasing order; empty without axle groups. A weight w with its middle at x puts w (rear - x) /
// (rear - front) on the front group and the rest on the rear. Each group's emptyLoad comes on top,
// or its share of tareWeight, taken at the middle of the cargo space.
void axleStages(const ContainerLoadingProblem& problem, int container, const Packing& packing,
                std::vector<AxleStage>& out);

// axleLoadCost: the largest sum, over the stages, of the two groups' loads above maxLoad, each
// rounded up to a whole weight unit. 0 without a placed item.
std::int64_t axleExcess(const ContainerLoadingProblem& problem, int container,
                        const Packing& packing);

// stackingLoadCost: the weight on each item above its maxLoadOnTop, rounded up. An item passes its
// own weight and what rests on it to the items it stands on, shared by contact area.
std::int64_t stackingExcess(const ContainerLoadingProblem& problem, const Packing& packing);

// stackingRuleCost: the pairs (a, b) where a stands directly on b and a rule forbids it, plus the
// layers of the tallest column through an item beyond its maxStackLayers.
std::int64_t stackingViolations(const ContainerLoadingProblem& problem, const Packing& packing);

// unloadingOrderCost: the pairs (a, b) with unloadOrder(a) < unloadOrder(b) where b is in a's way:
//   - between a and the door: at or beyond a's far end along x, overlapping
//     it in y and z, and not wholly within reachLength of that end
//   - above a: at or above its top, overlapping it in x and y, and not
//     manualUnload
std::int64_t unloadingBlocks(const ContainerLoadingProblem& problem, const Packing& packing);

// The pairs unloadingBlocks counts, one entry each.
void unloadingPairs(const ContainerLoadingProblem& problem, const Packing& packing,
                    std::vector<Container::UnloadingViolation>& out);

// stopZoneCost: the placed items that reach outside their stop's zone.
std::int64_t zoneCrossings(const ContainerLoadingProblem& problem, int container,
                           const Packing& packing);

// loadBalanceCost: how far the load's centre of gravity is from the centre of the floor, in
// thousandths of the half-diagonal (0 = centred, 1000 = in a corner), rounded to the nearest. 0 for
// a load without weight.
int balancePerMille(const ContainerLoadingProblem& problem, int container, const Packing& packing);

// balanceLimitCost: how far the load's centre of gravity is beyond maxOffsetLength and
// maxOffsetWidth, in percent of half the length and half the width, each rounded up. 0 without
// limits or for a load without weight.
std::int64_t balanceExcess(const ContainerLoadingProblem& problem, int container,
                           const Packing& packing);

}  // namespace cl

// Must stay below the declarations above: that header includes this one back and needs Packing and
// ContainerLoadingProblem complete.
#include "cl/score/calculation/packing_cache.hpp"

#endif  // CL_SCORE_CALCULATION_PACKING_HPP
