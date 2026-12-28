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

// The engine's own score, without a medium level.
using Score = optimaru::Score;

// Lengths and weights are whole numbers in the caller's unit. The bounds keep the volume of an
// item, a container and a load inside an int64, and a hard cost far below the engine's limit for
// one contribution. A list's items may add up to more than its container: such sums are taken in
// double.
constexpr int kMaxLength = 1'000'000;
constexpr std::int64_t kMaxWeight = 1'000'000'000;
// The largest axle load, tare or empty load: a sum over the items stays far inside an int64.
constexpr std::int64_t kMaxLimit = 1'000'000'000'000'000;
// The largest Item::maxStackLayers.
constexpr int kMaxLayers = 1'000'000'000;
// The largest Item::priority.
constexpr int kMaxPriority = 1'000'000;
// The largest rate-table break and dimDivisor.
constexpr std::int64_t kMaxBreak = std::int64_t{1} << 62;

// Which of an item's orientations the decoder may use.
//   All      the six axis-parallel orientations
//   Upright  the height stays vertical: as given, or turned by 90 degrees
//   Fixed    as given
enum class Rotation { All = 0, Upright = 1, Fixed = 2 };

// One orientation of an item: its size along x (the container's length), y (its width) and z (up).
struct Orientation {
    int length = 0;
    int width = 0;
    int height = 0;
};

// One box. The Solver puts it at a position of one container's loading order; the decoder derives
// where it stands (cl/score/calculation/packing.hpp).
struct Item {
    std::string id;
    int length = 0;  // as given: along x, y and z before any rotation
    int width = 0;
    int height = 0;
    std::int64_t weight = 0;
    Rotation rotations = Rotation::All;
    // Weight this item can carry; 0 = nothing. Unset = no limit.
    std::optional<std::int64_t> maxLoadOnTop;
    // Lower leaves first (a route's stop number). Unset = no order.
    std::optional<int> unloadOrder;
    // Items of one group belong in one container (the items of an order).
    std::optional<std::string> group;
    // Only on the floor (z = 0); other items may stand on it.
    bool bottomOnly = false;
    // At most this many items in a column through this one, itself included. Unset = no limit.
    std::optional<int> maxStackLayers;
    std::optional<std::string> stackGroup;
    // What leaving it out costs, 1 to 1'000'000.
    int priority = 1;
    // Loaded where there is room. Left out, it counts in optionalItemCost (soft) instead of
    // unplacedItemCost, and not against maxWeight. The decoder leaves it out where it would put the
    // placed weight above maxWeight.
    bool optional = false;
    // The containers it may go in, by id or tag; empty = any. In another container it finds no
    // place.
    std::vector<std::string> allowedContainers;
    std::optional<std::string> segregationClass;
    // Lifted off by hand: on top of an item that leaves earlier, it is not in that item's way.
    bool manualUnload = false;

    // Derived by ScoreCalculator::updateDerived.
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

// One axle group of a vehicle: where it is along x from the container's closed end (negative =
// ahead of it), what it may carry, and what it carries when the vehicle is empty.
struct AxleGroup {
    std::string id;
    int position = 0;
    std::int64_t maxLoad = 0;
    std::optional<std::int64_t> emptyLoad;
};

// The axle loads at one stage of the route: at departure (afterStop unset) or after that stop is
// unloaded. One load per axle group, in the order of Container::axleGroups.
struct AxleStage {
    std::optional<int> afterStop;
    std::vector<double> loads;
};

// One physical space: a pallet, a rack bay, a cargo space, a carton. x runs along `length` from the
// closed end (0) to the door, y along `width`, z up. `items` is the decision: the item indices in
// loading order.
struct Container {
    std::string id;
    int length = 0;
    int width = 0;
    int height = 0;
    std::optional<std::int64_t> maxWeight;
    double cost = 1.0;  // what using this container costs
    // How high the load may reach, if less than `height`. Unset = up to `height`.
    std::optional<int> maxStackHeight;
    // How far the load's centre of gravity may be from the container's centre, as a share of half
    // the length (x) and half the width (y). Unset = no limit.
    std::optional<double> maxOffsetLength;
    std::optional<double> maxOffsetWidth;
    // What allowedContainers may name besides the id (a reefer, a vehicle type).
    std::vector<std::string> tags;
    // The vehicle's empty weight, taken at the middle of the cargo space; not together with the
    // axle groups' emptyLoad. Unset = 0.
    std::optional<std::int64_t> tareWeight;
    // Two axle groups, front then rear, or none (axleLoadCost).
    std::vector<AxleGroup> axleGroups;
    // For shippingCost: a container in use bills at least ceil(volume / dimDivisor) (unset = its
    // weight alone), at the rate table of its zone (unset = the table without a zone).
    std::optional<std::int64_t> dimDivisor;
    std::optional<std::string> zone;
    std::vector<int> items;  // loading order (indices into ContainerLoadingProblem::items)

    // Derived by ScoreCalculator::updateDerived.
    std::vector<int> placedItems;      // the items of the list that found a place, in order
    std::vector<int> unplacedItems;    // the items of the list that found none
    std::int64_t loadedWeight = 0;     // weight of the placed items
    std::int64_t loadedVolume = 0;     // volume of the placed items
    int usedLength = 0;                // largest x + placed length; 0 when empty
    std::vector<AxleStage> axleLoads;  // with axle groups: per stage, the load on each
    // A pair unloadingOrderCost counts: `item` leaves later and is in the way of `blocks`, on top
    // of it (top) or between it and the door.
    struct UnloadingViolation {
        int item = -1;
        int blocks = -1;
        bool top = false;
    };
    std::vector<UnloadingViolation> unloadingViolations;
    // max(loadedWeight + tareWeight, dimWeight); 0 without a placed item.
    std::int64_t billedWeight = 0;
    // The price of billedWeight; 0 without rate tables or a placed item.
    double shippingCost = 0.0;

    // Derived by ScoreCalculator::prepare.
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

// How a group's items are loaded: all or none (incompleteGroupCost), and in one container
// (singleContainerCost).
struct GroupRule {
    std::string id;
    bool allOrNone = false;
    bool singleContainer = false;
};

// Items of classes `a` and `b` (which may be the same) go in different containers (minDistance
// unset) or at least minDistance apart in the floor plane.
struct SegregationRule {
    std::string a;
    std::string b;
    std::optional<int> minDistance;
};

// Items whose stackGroup is `top` may not stand on items whose stackGroup is `bottom`. Everything
// else is allowed.
struct StackingRule {
    std::string top;
    std::string bottom;
};

// One stop's zone along a container's length: the items with this unloadOrder belong in a band
// `length` long. The first zone listed ends at the door, each next one where the one before it
// starts, and the last reaches back to the closed end (stopZoneCost).
struct StopZone {
    int unloadOrder = 0;
    int length = 0;
};

// A shipment billed at most maxWeight costs price.
struct RateBreak {
    std::int64_t maxWeight = 0;
    double price = 0.0;
};

// What one used container costs to ship: the price of the first break whose maxWeight is at least
// the billed weight. One table per zone; the one without a zone prices the containers without one.
struct RateTable {
    std::optional<std::string> zone;
    std::vector<RateBreak> breaks;  // at least one, maxWeight strictly ascending

    // Above the last break: the last price. prepare() refuses a container that can bill that much
    // within its maxWeight, so only an overloaded one gets there.
    double priceOf(std::int64_t billed) const {
        for (const RateBreak& rateBreak : breaks) {
            if (billed <= rateBreak.maxWeight) return rateBreak.price;
        }
        return breaks.empty() ? 0.0 : breaks.back().price;
    }
};

// How the moves and the construction weigh a container's cost against its shipping price: the soft
// weights of usedContainerCost and shippingCost in this solve.
struct ContainerPricing {
    double used = 1.0;
    double shipping = 0.0;
};

// What the decoder weighs when every place left for an item breaks something
// (cl/score/calculation/packing.hpp): per kind of violation, its weight at each level (hard,
// medium, soft). The solver sets them from its constraints (breakWeightsOf); these are the default
// constraints' weights. Leaving an item out counts its priority times.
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
    // The share of an item's base that must rest on the floor or on other items, in (0, 1].
    double minSupportRatio = 0.8;
    std::vector<StackingRule> stackingRules;
    std::vector<GroupRule> groupRules;
    std::vector<SegregationRule> segregationRules;
    // 0 = strict. Above 0, an item that leaves later is not in the way when it is wholly within
    // this distance of the earlier item's door-side face (unloadingOrderCost).
    int reachLength = 0;
    // One zone per stop, door side first (stopZoneCost); empty = none.
    std::vector<StopZone> stopZones;
    // Shipping prices by billed weight, one table per zone (shippingCost); empty = none.
    std::vector<RateTable> rateTables;
    BreakWeights breakWeights;
    ContainerPricing pricing;

    Score score;

    // Everything below is derived by ScoreCalculator::prepare.
    //
    // The orientations the decoder tries for item i, in order: orientations[orientationStart[i] ..
    // orientationStart[i + 1]).
    std::vector<Orientation> orientations;
    std::vector<int> orientationStart;
    std::vector<int> smallestSide;  // per item: its shortest side
    std::vector<int> groupOf;       // per item: its group, numbered densely; -1 = none
    int groupCount = 0;
    bool anyLoadLimit = false;    // some item sets maxLoadOnTop
    bool anyUnloadOrder = false;  // some item sets unloadOrder
    bool anyLayerLimit = false;   // some item sets maxStackLayers
    // Per item: its stackGroup, numbered among the groups the rules name (-1 = none). Items of
    // group t may not stand on items of group b when forbidden[t * stackGroupCount + b] is set.
    std::vector<int> stackGroupOf;
    int stackGroupCount = 0;
    std::vector<char> forbidden;
    bool anyStackRule = false;  // some rule names the groups of two items
    bool anyOptional = false;   // some item is optional
    bool anyPriority = false;   // some item has a priority other than 1
    std::vector<char> groupAllOrNone;
    std::vector<char> groupSingleContainer;
    bool anyAllOrNone = false;
    bool anySingleContainer = false;
    // allowedIn[item * containers + container]; empty when every item may go anywhere.
    std::vector<char> allowedIn;
    // Per item: its segregation class, numbered among the classes the rules name (-1 = none).
    // apart[a * segregationClassCount + b] is what classes a and b must keep, as separation()
    // returns it.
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
    // What items a and b must keep: 0 nothing, -1 another container, d > 0 a distance of d.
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

    // The zone of `item` along `container`: [low, high), the door at high. False when the item has
    // none. Clipped at the closed end.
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

    bool forbids(int top, int bottom) const {
        const int t = stackGroupOf[static_cast<std::size_t>(top)];
        const int b = stackGroupOf[static_cast<std::size_t>(bottom)];
        return t >= 0 && b >= 0 &&
               forbidden[static_cast<std::size_t>(t) * static_cast<std::size_t>(stackGroupCount) +
                         static_cast<std::size_t>(b)];
    }
    bool trackSupports() const { return anyLoadLimit || anyLayerLimit; }

    // What container c bills with a placed weight of `weight`: that plus its tare, or its
    // dimensional weight when that is more.
    std::int64_t billedWeight(int c, std::int64_t weight) const {
        const Container& container = containers[static_cast<std::size_t>(c)];
        return std::max(weight + container.tareWeight.value_or(0), container.dimWeight);
    }
    // What container c costs to ship with `weight` placed in it; 0 without rate tables.
    double shippingPrice(int c, std::int64_t weight) const {
        const int table = containers[static_cast<std::size_t>(c)].rateTable;
        return table < 0 ? 0.0
                         : rateTables[static_cast<std::size_t>(table)].priceOf(
                                   billedWeight(c, weight));
    }
    bool pricesShipping() const { return pricing.shipping > 0.0 && !rateTables.empty(); }
    // What container c costs with `weight` in it, for the moves and the construction: its cost, or
    // with shipping prices the weighted sum of its cost and its shipping price.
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

// The containers are the list owners, the items the elements. An item in no list is unassigned,
// which happens only during the construction and a ruin.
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
