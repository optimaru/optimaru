#ifndef CL_DOMAIN_HPP
#define CL_DOMAIN_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace cl {

// ---------------------------------------------------------------------------
// Score
// ---------------------------------------------------------------------------
// Two levels. hard = items that found no place, weight above a container's
// limit, weight resting on an item above what it carries, items standing on
// each other against a stacking rule or above a layer limit, items that block
// one that leaves earlier, and a load's centre of gravity beyond its limit.
// soft = the cost of the containers in use and
// the groups spread over more than one container (plus the opt-in loading
// length, load balance and shipping cost). The engine's optimaru::Score(int64 hard, double
// soft).
using Score = optimaru::Score;

// Lengths and weights are whole numbers in the caller's unit (the guide's
// examples use mm and g). The bounds keep one item's or one container's
// volume inside an int64 (and so the volume of what a container holds, which
// cannot exceed its own), and a hard cost far below the engine's limit for one
// contribution. Sums over a whole list (unplaced items included) or a group
// are taken in double where the moves and the construction compare them.
constexpr int kMaxLength = 1'000'000;
constexpr std::int64_t kMaxWeight = 1'000'000'000;
// The largest axle load, tare or empty load (a weight limit's bound, kept so
// that a sum over the items stays far inside an int64).
constexpr std::int64_t kMaxLimit = 1'000'000'000'000'000;
// The largest Item::maxStackLayers (the JSON model's bound).
constexpr int kMaxLayers = 1'000'000'000;
// The largest Item::priority: an unplaced item's cost stays far below the
// engine's limit for one contribution however many there are.
constexpr int kMaxPriority = 1'000'000;
// The largest rate-table break and the largest dimDivisor (a billed weight is
// a weight plus a tare, or a volume divided: it stays inside an int64).
constexpr std::int64_t kMaxBreak = std::int64_t{1} << 62;

// Which of an item's orientations the decoder may use.
//   All      the six axis-parallel orientations
//   Upright  the height stays vertical: as given, or turned by 90 degrees
//   Fixed    as given
enum class Rotation { All = 0, Upright = 1, Fixed = 2 };

// One orientation of an item: its size along x (the container's length), y
// (its width) and z (up).
struct Orientation {
    int length = 0;
    int width = 0;
    int height = 0;
};

// ---------------------------------------------------------------------------
// Item  (the list element)
// ---------------------------------------------------------------------------
// One box. The Solver puts every item at a position of one container's
// loading order; where it then stands is derived from that order by the
// decoder (cl/score/calculation/packing.hpp).
struct Item {
    std::string id;
    int length = 0;  // as given: along x, y and z before any rotation
    int width = 0;
    int height = 0;
    std::int64_t weight = 0;
    Rotation rotations = Rotation::All;
    // Weight this item can carry on top of it; 0 = nothing. Unset = no limit.
    std::optional<std::int64_t> maxLoadOnTop;
    // Lower leaves first (a route's stop number). Unset = no order.
    std::optional<int> unloadOrder;
    // Items of one group belong in one container (the items of an order).
    std::optional<std::string> group;
    // Only on the floor (z = 0); other items may stand on it.
    bool bottomOnly = false;
    // At most this many items in a column through this item, itself included:
    // the items under it down to the floor and those on top of it. Unset = no
    // limit.
    std::optional<int> maxStackLayers;
    // The group the stacking rules name (ContainerLoadingProblem::stackingRules).
    std::optional<std::string> stackGroup;
    // What leaving it out costs: unplacedItemCost (optionalItemCost for an
    // optional item) counts an unplaced item `priority` times. 1 to 1'000'000.
    int priority = 1;
    // Loaded where there is room, left out freely: an unplaced optional item
    // is not an unplacedItemCost but an optionalItemCost (soft), and its
    // weight does not count against its container's maxWeight. The decoder
    // also leaves it out where its weight would put the items placed so far
    // above that limit.
    bool optional = false;
    // The containers it may be loaded in, by id or by one of their tags;
    // empty = any. In another container's list it finds no place.
    std::vector<std::string> allowedContainers;
    // The class the segregation rules name (ContainerLoadingProblem::segregationRules).
    std::optional<std::string> segregationClass;
    // Light enough to be lifted off by hand: standing on an item that leaves
    // earlier, it is not counted in that item's way (unloadingOrderCost).
    bool manualUnload = false;

    // --- derived by ScoreCalculator::updateDerived (calculate_score, solve) ---
    int container = -1;  // index into containers; -1 = not placed
    int sequence = -1;   // 0-based place among the container's placed items
    int x = 0;
    int y = 0;
    int z = 0;
    int placedLength = 0;  // size along x, y, z after rotation
    int placedWidth = 0;
    int placedHeight = 0;

    bool isPlaced() const { return container >= 0; }
    std::int64_t volume() const {
        return static_cast<std::int64_t>(length) * width * static_cast<std::int64_t>(height);
    }
};

// One axle group of a vehicle: where it is, measured along x from the
// container's closed end (0; ahead of it is negative: a tractor's or a cab's
// axle), what it may carry, and what it carries when the vehicle is empty.
struct AxleGroup {
    std::string id;
    int position = 0;
    std::int64_t maxLoad = 0;
    std::optional<std::int64_t> emptyLoad;
};

// The axle loads of a container at one stage of its route: at departure
// (afterStop unset) and after each stop's items are unloaded. One load per
// axle group, in the order of Container::axleGroups.
struct AxleStage {
    std::optional<int> afterStop;
    std::vector<double> loads;
};

// ---------------------------------------------------------------------------
// Container  (the list owner)
// ---------------------------------------------------------------------------
// One physical space: a pallet, a rack bay, a cargo space, one carton. x runs
// along `length` from the closed end (0) to the door (`length`), y along
// `width`, z up. `items` is the decision: the item indices in loading order.
struct Container {
    std::string id;
    int length = 0;
    int width = 0;
    int height = 0;
    std::optional<std::int64_t> maxWeight;
    double cost = 1.0;  // what using this container costs
    // How high the load may reach (a hand's height), below `height`. Unset =
    // up to `height`.
    std::optional<int> maxStackHeight;
    // How far the placed items' centre of gravity may lie from the
    // container's centre, as a share of half the length (along x) and of half
    // the width (along y). Unset = no limit.
    std::optional<double> maxOffsetLength;
    std::optional<double> maxOffsetWidth;
    // What items' allowedContainers may name besides the id (a reefer, a
    // vehicle type).
    std::vector<std::string> tags;
    // The vehicle's empty weight, taken at the middle of the cargo space; not
    // with the axle groups' emptyLoad (both groups or neither). Unset = 0.
    std::optional<std::int64_t> tareWeight;
    // Two axle groups (front, rear) or none: the load each carries follows
    // from the lever rule (axleLoadCost).
    std::vector<AxleGroup> axleGroups;
    // Shipping by billed weight (shippingCost): a used container bills at
    // least ceil(volume / dimDivisor) (unset = its weight alone), priced by
    // the rate table of its zone (unset = the table without a zone).
    std::optional<std::int64_t> dimDivisor;
    std::optional<std::string> zone;
    std::vector<int> items;  // loading order (indices into ContainerLoadingProblem::items)

    // --- derived by ScoreCalculator::updateDerived (calculate_score, solve) ---
    std::vector<int> placedItems;      // the items of the list that found a place, in order
    std::vector<int> unplacedItems;    // the items of the list that found none
    std::int64_t loadedWeight = 0;     // weight of the placed items
    std::int64_t loadedVolume = 0;     // volume of the placed items
    int usedLength = 0;                // largest x + placed length; 0 when empty
    std::vector<AxleStage> axleLoads;  // with axle groups: per stage, the load on each
    // The unloading pairs left, as unloadingOrderCost counts them: `item`
    // (leaves later) stands in the way of `blocks` (leaves earlier), between
    // it and the door (top = false) or on top of it (top = true).
    struct UnloadingViolation {
        int item = -1;
        int blocks = -1;
        bool top = false;
    };
    std::vector<UnloadingViolation> unloadingViolations;
    // With a placed item: max(loadedWeight + tareWeight, dimWeight); else 0.
    std::int64_t billedWeight = 0;
    // With rate tables and a placed item: the price of billedWeight; else 0.
    double shippingCost = 0.0;

    // --- derived by ScoreCalculator::prepare ---
    int fillHeight = 0;  // what the decoder fills up to: maxStackHeight, at most height
    int rateTable = -1;  // index into ContainerLoadingProblem::rateTables; -1 without tables
    std::int64_t dimWeight = 0;  // ceil(volume / dimDivisor); 0 without a divisor

    std::int64_t volume() const {
        return static_cast<std::int64_t>(length) * width * static_cast<std::int64_t>(height);
    }
    double fillRatio() const {
        return static_cast<double>(loadedVolume) / static_cast<double>(volume());
    }
};

// How the items of one group (Item::group) are to be loaded: all of them or
// none (incompleteGroupCost), and all in one container (singleContainerCost).
struct GroupRule {
    std::string id;
    bool allOrNone = false;
    bool singleContainer = false;
};

// One segregation rule: items of classes `a` and `b` (the same class when
// a == b) may not share a container (minDistance unset), or must stand at
// least minDistance apart in the floor plane.
struct SegregationRule {
    std::string a;
    std::string b;
    std::optional<int> minDistance;
};

// One stacking rule: items whose stackGroup is `top` may not stand on items
// whose stackGroup is `bottom` (rest on them, base on top). Anything not
// forbidden is allowed.
struct StackingRule {
    std::string top;
    std::string bottom;
};

// One stop's zone along a container's length: the items whose unloadOrder is
// `unloadOrder` belong in a band `length` long. The zones are listed door
// side first: the first ends at the door, each next one where the one before
// it starts, and the last reaches back to the closed end whatever its length
// (stopZoneCost).
struct StopZone {
    int unloadOrder = 0;
    int length = 0;
};

// One weight break of a rate table: a shipment billed at most maxWeight
// costs price.
struct RateBreak {
    std::int64_t maxWeight = 0;
    double price = 0.0;
};

// What one shipment costs to ship, by its billed weight: the price of the
// first break whose maxWeight is at least the billed weight. One table per
// zone; the table without a zone prices the containers without one.
struct RateTable {
    std::optional<std::string> zone;
    std::vector<RateBreak> breaks;  // at least one, maxWeight strictly ascending

    // The price of a billed weight: the first break that covers it, the last
    // one above them all (prepare refuses a container whose billed weight can
    // pass the top break within its weight limit, so only a load above its
    // max_weight reads that).
    double priceOf(std::int64_t billed) const {
        for (const RateBreak& rateBreak : breaks) {
            if (billed <= rateBreak.maxWeight) return rateBreak.price;
        }
        return breaks.empty() ? 0.0 : breaks.back().price;
    }
};

// What the moves and the construction weigh when they compare containers
// (SwitchContainerMove, the construction's order of the empty containers):
// the soft weights of usedContainerCost and shippingCost the solve scores
// with. With shipping 0 (the default) or no rate tables they compare the
// containers' cost alone, as without shipping prices.
struct ContainerPricing {
    double used = 1.0;
    double shipping = 0.0;
};

// ---------------------------------------------------------------------------
// ContainerLoadingProblem
// ---------------------------------------------------------------------------
// What the decoder weighs when every place left for an item breaks an
// unloading order, a load limit or a stacking rule (cl/score/calculation/packing.hpp): per
// constraint, its weight at each level (hard, medium, soft), 0 where it is not
// counted. The solver sets them from the constraints it scores with
// (unplacedItemCost, unloadingOrderCost, stackingLoadCost, stackingRuleCost,
// optionalItemCost, segregationCost, stopZoneCost); the defaults are the default
// constraints'. Leaving an item out counts its priority times.
struct BreakWeights {
    double unplaced[3] = {1.0, 0.0, 0.0};     // per item left out
    double blocking[3] = {1.0, 0.0, 0.0};     // per unloading pair
    double overload[3] = {1.0, 0.0, 0.0};     // per unit of weight over a limit
    double stacking[3] = {1.0, 0.0, 0.0};     // per stacking rule or layer limit broken
    double optional[3] = {0.0, 0.0, 1.0};     // per optional item left out
    double segregation[3] = {1.0, 0.0, 0.0};  // per segregation distance broken
    double zone[3] = {1.0, 0.0, 0.0};         // per item outside its stop's zone
};

struct ContainerLoadingProblem {
    std::vector<Container> containers;
    std::vector<Item> items;
    // The share of an item's base that must rest on the floor or on other
    // items, in (0, 1].
    double minSupportRatio = 0.8;
    std::vector<StackingRule> stackingRules;
    std::vector<GroupRule> groupRules;
    std::vector<SegregationRule> segregationRules;
    // How unloadingOrderCost reads "in the way" towards the door: 0 = any
    // item that leaves later between an item and the door (strict); > 0 = not
    // one that lies wholly within this distance of the item's door-side face,
    // which a worker reaches past (reach).
    int reachLength = 0;
    // One zone per stop along every container's length, door side first
    // (stopZoneCost); empty = none.
    std::vector<StopZone> stopZones;
    // What a used container costs to ship by its billed weight, one table per
    // zone (shippingCost); empty = no shipping prices.
    std::vector<RateTable> rateTables;
    BreakWeights breakWeights;
    ContainerPricing pricing;

    Score score;

    // --- derived by ScoreCalculator::prepare (every solve and every scoring call) ---
    // The orientations the decoder tries for item i, in the order it tries
    // them: orientations[orientationStart[i] .. orientationStart[i + 1]).
    std::vector<Orientation> orientations;
    std::vector<int> orientationStart;
    std::vector<int> smallestSide;  // per item: its shortest side
    std::vector<int> groupOf;       // per item: its group, numbered densely; -1 = none
    int groupCount = 0;
    bool anyLoadLimit = false;    // some item sets maxLoadOnTop
    bool anyUnloadOrder = false;  // some item sets unloadOrder
    bool anyLayerLimit = false;   // some item sets maxStackLayers
    // Per item: its stackGroup numbered densely among the groups the rules
    // name (-1 = none, or one no rule names), and whether items of group t may
    // stand on items of group b: forbidden[t * stackGroupCount + b].
    std::vector<int> stackGroupOf;
    int stackGroupCount = 0;
    std::vector<char> forbidden;
    bool anyStackRule = false;  // some rule names the groups of two items
    bool anyOptional = false;   // some item is optional
    bool anyPriority = false;   // some item has a priority other than 1
    // Per group (groupOf): whether its rule asks for all or none, and for one
    // container.
    std::vector<char> groupAllOrNone;
    std::vector<char> groupSingleContainer;
    bool anyAllOrNone = false;
    bool anySingleContainer = false;
    // Per item and container: whether the item may go in it,
    // allowedIn[item * containers + container]; empty when every item may go
    // anywhere.
    std::vector<char> allowedIn;
    // Per item: its segregation class numbered densely among the classes the
    // rules name (-1 = none); per pair of classes, the distance they must
    // keep: 0 = none, -1 = not in one container, else the distance:
    // apart[a * segregationClassCount + b].
    std::vector<int> segregationOf;
    int segregationClassCount = 0;
    std::vector<int> apart;
    bool anySegregation = false;      // some item has a class a rule names
    bool anyApartDistance = false;    // some rule keeps a distance
    std::vector<char> keepsDistance;  // per segregation class: some rule gives it a distance

    bool allowed(int item, int container) const {
        return allowedIn.empty() || allowedIn[static_cast<std::size_t>(item) * containers.size() +
                                              static_cast<std::size_t>(container)] != 0;
    }
    // What items a and b must keep: 0 nothing, -1 another container, d > 0 a
    // distance of d.
    int separation(int a, int b) const {
        const int ca = segregationOf[static_cast<std::size_t>(a)];
        const int cb = segregationOf[static_cast<std::size_t>(b)];
        if (ca < 0 || cb < 0) return 0;
        return apart[static_cast<std::size_t>(ca) *
                             static_cast<std::size_t>(segregationClassCount) +
                     static_cast<std::size_t>(cb)];
    }
    // Per item: the index of its stop's zone in stopZones, -1 = none.
    std::vector<int> zoneOf;
    bool anyStopZone = false;  // some item has a zone

    // Where the zone of item `item` lies along container `container`: [low,
    // high), the door at high. False when the item has none. The last zone,
    // and one that would start before the closed end, starts at 0.
    bool zoneRange(int container, int item, int& low, int& high) const {
        const int zone = zoneOf[static_cast<std::size_t>(item)];
        if (zone < 0) return false;
        high = containers[static_cast<std::size_t>(container)].length;
        for (int z = 0; z < zone; ++z) high -= stopZones[static_cast<std::size_t>(z)].length;
        high = std::max(high, 0);
        low = zone + 1 == static_cast<int>(stopZones.size())
                      ? 0
                      : std::max(high - stopZones[static_cast<std::size_t>(zone)].length, 0);
        return true;
    }

    // Whether item `top` standing on item `bottom` breaks a stacking rule.
    bool forbids(int top, int bottom) const {
        const int t = stackGroupOf[static_cast<std::size_t>(top)];
        const int b = stackGroupOf[static_cast<std::size_t>(bottom)];
        return t >= 0 && b >= 0 &&
               forbidden[static_cast<std::size_t>(t) * static_cast<std::size_t>(stackGroupCount) +
                         static_cast<std::size_t>(b)];
    }
    // Whether the decode keeps what every box stands on.
    bool trackSupports() const { return anyLoadLimit || anyLayerLimit; }

    // What container c bills for a load of `weight` placed in it: the weight
    // plus its tare, or its dimensional weight when that is more.
    std::int64_t billedWeight(int c, std::int64_t weight) const {
        const Container& container = containers[static_cast<std::size_t>(c)];
        return std::max(weight + container.tareWeight.value_or(0), container.dimWeight);
    }
    // What container c costs to ship with `weight` placed in it; 0 without
    // rate tables.
    double shippingPrice(int c, std::int64_t weight) const {
        const int table = containers[static_cast<std::size_t>(c)].rateTable;
        return table < 0 ? 0.0
                         : rateTables[static_cast<std::size_t>(table)].priceOf(
                                   billedWeight(c, weight));
    }
    // Whether the moves price the containers with their shipping (pricing).
    bool pricesShipping() const { return pricing.shipping > 0.0 && !rateTables.empty(); }
    // What the moves and the construction count container c as costing with
    // `weight` in it: its cost, or with shipping prices the weighted sum of
    // its cost and its shipping price.
    double containerPrice(int c, std::int64_t weight) const {
        const Container& container = containers[static_cast<std::size_t>(c)];
        if (!pricesShipping()) return container.cost;
        return pricing.used * container.cost + pricing.shipping * shippingPrice(c, weight);
    }

    int containersUsed() const {
        int used = 0;
        for (const Container& container : containers) used += container.placedItems.empty() ? 0 : 1;
        return used;
    }
};

}  // namespace cl

// ---------------------------------------------------------------------------
// SolutionTraits: the containers are the list owners, the items the elements.
// An item is in at most one container's list; one in no list is unassigned,
// which happens only while the solution is being constructed or a ruin is
// being rebuilt.
// ---------------------------------------------------------------------------
template <>
struct optimaru::SolutionTraits<cl::ContainerLoadingProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const cl::ContainerLoadingProblem& p) {
        return static_cast<int>(p.containers.size());
    }
    static int element_count(const cl::ContainerLoadingProblem& p) {
        return static_cast<int>(p.items.size());
    }
    static int list_size(const cl::ContainerLoadingProblem& p, int list) {
        return static_cast<int>(p.containers[list].items.size());
    }
    static int element_at(const cl::ContainerLoadingProblem& p, int list, int position) {
        return p.containers[list].items[position];
    }
    static void insert_element(cl::ContainerLoadingProblem& p, int list, int position,
                               int element) {
        auto& items = p.containers[list].items;
        items.insert(items.begin() + position, element);
    }
    static int remove_element(cl::ContainerLoadingProblem& p, int list, int position) {
        auto& items = p.containers[list].items;
        const int element = items[position];
        items.erase(items.begin() + position);
        return element;
    }
    static void reverse_segment(cl::ContainerLoadingProblem& p, int list, int first, int last) {
        auto& items = p.containers[list].items;
        std::reverse(items.begin() + first, items.begin() + last + 1);
    }
};

#endif  // CL_DOMAIN_HPP
