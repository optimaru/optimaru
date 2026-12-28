#ifndef OP_DOMAIN_HPP
#define OP_DOMAIN_HPP

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace op {

// The engine's own score, without a medium level.
using Score = optimaru::Score;

// A warehouse is one of two kinds of layout.
//
// A grid of shelvings (the default): columnCount columns (A, B, ...) x shelvingRowCount rows (1, 2,
// ...), each shelving shelvingWidth wide and shelvingHeight tall, with shelvingPadding meters of
// corridor between neighbors. Products are on the LEFT or RIGHT side of a shelving, at a row
// (0..shelvingHeight) measured from its top edge:
//
//  ------------------------------------------------------------------> x
//  |    |--------|   |--------|   |--------|   |--------|   |--------|
//  |    | (A,1)  |   | (B,1)  |   | (C,1)  |   | (D,1)  |   | (E,1)  |
//  |    |--------|   |--------|   |--------|   |--------|   |--------|
//  |    |--------|   |--------|   |--------|   |--------|   |--------|
//  |    | (A,2)  |   | (B,2)  |   | (C,2)  |   | (D,2)  |   | (E,2)  |
//  |    |--------|   |--------|   |--------|   |--------|   |--------|
//  |    ...
//  y
//
// Named locations with a walking-distance table (`locations` set): a list of location ids and the
// meters from each to each. A location is then an index into that list (WarehouseLocation::node),
// and the grid numbers are not read.

// Side of a shelving.
enum class Side { LEFT = 0, RIGHT = 1 };

// Whole meters from every location to every other one, row-major. `ids` names the locations of a
// named layout; it is empty in the table a solve builds over a grid (Warehouse::active).
struct DistanceTable {
    int size = 0;
    std::vector<int> meters;                       // size * size; meters[from * size + to]
    std::vector<std::string> ids;                  // named layout: one per location
    std::unordered_map<std::string, int> indexOf;  // named layout: id -> index
    // Named layout: a number, from 1, that no other table of this process has. A location names its
    // warehouse by it (WarehouseLocation::tag).
    int tag = 0;

    int at(int from, int to) const { return meters[static_cast<std::size_t>(from) * size + to]; }
    bool holds(int node) const { return node >= 0 && node < size; }
};

struct Warehouse {
    // The default grid and the largest one. The limits keep every distance, and the sum of a walk,
    // inside the integer types.
    static constexpr int DEFAULT_COLUMN_COUNT = 5;        // columns A..E
    static constexpr int DEFAULT_SHELVING_ROW_COUNT = 3;  // rows 1..3
    static constexpr int DEFAULT_SHELVING_WIDTH = 2;
    static constexpr int DEFAULT_SHELVING_HEIGHT = 10;
    static constexpr int DEFAULT_SHELVING_PADDING = 3;
    static constexpr int MAX_COLUMN_COUNT = 18278;  // A..ZZZ
    static constexpr int MAX_SHELVING_ROW_COUNT = 10000;
    static constexpr int MAX_SHELVING_SIZE = 1000;  // width, height and padding, meters
    // Named locations: the longest distance in meters, and the most locations (4096 x 4096
    // distances are 64 MB).
    static constexpr int MAX_DISTANCE = 1000000;
    static constexpr int MAX_LOCATIONS = 4096;

    int columnCount = DEFAULT_COLUMN_COUNT;
    int shelvingRowCount = DEFAULT_SHELVING_ROW_COUNT;

    // Meters. A shelving side has the rows 0..shelvingHeight.
    int shelvingWidth = DEFAULT_SHELVING_WIDTH;
    int shelvingHeight = DEFAULT_SHELVING_HEIGHT;
    int shelvingPadding = DEFAULT_SHELVING_PADDING;

    // Set for named locations (makeNamedWarehouse in op/model/layout.hpp), null for a grid. Shared,
    // so that a copied solution does not copy the table.
    std::shared_ptr<const DistanceTable> locations;

    // The table a running solve reads its distances from, set and removed by Solver::solve
    // (ActiveDistances in op/model/layout.hpp): `locations` for a named layout, else a table over
    // the grid locations in use. While it is set every location has a valid `node`, and
    // calculateDistance reads it unchecked. Another thread must not read, score or copy the
    // solution then. Null outside a solve.
    std::shared_ptr<const DistanceTable> active;

    bool isGrid() const { return locations == nullptr; }

    // Top-left corner of a shelving.
    int shelvingX(int column) const { return column * (shelvingWidth + shelvingPadding); }
    int shelvingY(int shelvingRow) const {
        return shelvingRow * (shelvingHeight + shelvingPadding);
    }
};

// Up to three legs are added as int (cheapest insertion).
static_assert(3LL * Warehouse::MAX_DISTANCE < std::numeric_limits<int>::max(),
              "three table distances must fit an int");
static_assert(3LL * (static_cast<long long>(Warehouse::MAX_COLUMN_COUNT) * 2 *
                             Warehouse::MAX_SHELVING_SIZE +
                     static_cast<long long>(Warehouse::MAX_SHELVING_ROW_COUNT) * 2 *
                             Warehouse::MAX_SHELVING_SIZE +
                     2LL * Warehouse::MAX_SHELVING_SIZE) <
                      std::numeric_limits<int>::max(),
              "three grid distances must fit an int");

// Column letters as spreadsheets write them: 0 = "A", 25 = "Z", 26 = "AA".
inline std::string columnLetters(int column) {
    std::string letters;
    for (int rest = column; rest >= 0; rest = rest / 26 - 1)
        letters.insert(letters.begin(), static_cast<char>('A' + rest % 26));
    return letters;
}

// Where a product is stored or a trolley parks. On a grid: the shelving, its side and the row on
// it. In a layout of named locations only `node` counts.
struct WarehouseLocation {
    int column = 0;       // 0 == column A
    int shelvingRow = 0;  // 0 == row 1
    Side side = Side::LEFT;
    int row = 0;  // row within the shelving side, 0..shelvingHeight

    // Named layout: the index of the location. Grid: -1; a running solve numbers the locations in
    // use here (Warehouse::active) and puts -1 back.
    int node = -1;

    // Named layout: the DistanceTable::tag of the warehouse the location was made for. Another
    // warehouse refuses it (checkLocation). 0 = none: the index is read in whatever warehouse it is
    // used in.
    int tag = 0;

    // A named location by its index in Warehouse::locations; with `warehouse` it gets that one's
    // tag.
    static WarehouseLocation named(int index, const Warehouse* warehouse = nullptr) {
        WarehouseLocation location;
        location.node = index;
        if (warehouse != nullptr && warehouse->locations != nullptr)
            location.tag = warehouse->locations->tag;
        return location;
    }

    // The shelving id of a grid location, e.g. "(A,1)".
    std::string shelvingId() const {
        return "(" + columnLetters(column) + "," + std::to_string(shelvingRow + 1) + ")";
    }
};

// The id of a named location, or the shelving id of a grid one.
inline std::string locationLabel(const Warehouse& warehouse, const WarehouseLocation& location) {
    if (warehouse.isGrid()) return location.shelvingId();
    return warehouse.locations->holds(location.node) ? warehouse.locations->ids[location.node]
                                                     : std::string("?");
}

// Meters between two locations of a grid, along the corridors.
inline int gridDistance(const Warehouse& warehouse, const WarehouseLocation& start,
                        const WarehouseLocation& end) {
    const int width = warehouse.shelvingWidth;
    const int height = warehouse.shelvingHeight;
    const int padding = warehouse.shelvingPadding;
    const auto distance = [](int a, int b) { return a < b ? b - a : a - b; };
    // The shortest vertical walk to the other side of a shelving, around its top or its bottom.
    const auto bestYDistanceInShelvingRow = [height](int startY, int endY) {
        const int northDirectionDistance = startY + endY;
        const int southDirectionDistance = (height - startY) + (height - endY);
        return northDirectionDistance < southDirectionDistance ? northDirectionDistance
                                                               : southDirectionDistance;
    };

    const int startX = warehouse.shelvingX(start.column) + (start.side == Side::LEFT ? 0 : width);
    const int startY = warehouse.shelvingY(start.shelvingRow) + start.row;
    const int endX = warehouse.shelvingX(end.column) + (end.side == Side::LEFT ? 0 : width);
    const int endY = warehouse.shelvingY(end.shelvingRow) + end.row;

    int deltaX = 0;
    int deltaY = 0;
    if (start.column == end.column && start.shelvingRow == end.shelvingRow) {
        // The same shelving.
        if (start.side == end.side) {
            deltaY = distance(startY, endY);
        } else {
            // The other side: the shorter way around.
            deltaX = width;
            deltaY = bestYDistanceInShelvingRow(start.row, end.row);
        }
    } else if (start.shelvingRow == end.shelvingRow) {
        // Another shelving of the same row.
        if (distance(startX, endX) == padding) {
            // Sides that face each other across a corridor.
            deltaX = padding;
            deltaY = distance(startY, endY);
        } else {
            // Any other pair of sides.
            deltaX = distance(startX, endX);
            deltaY = bestYDistanceInShelvingRow(start.row, end.row);
        }
    } else {
        // Another shelving row.
        deltaX = distance(startX, endX);
        deltaY = distance(startY, endY);
    }
    return deltaX + deltaY;
}

// Meters between two locations of `warehouse`: from the solve's table while one is active, from a
// named layout's table otherwise (std::invalid_argument for a location that is not in it), computed
// on a grid.
inline int calculateDistance(const Warehouse& warehouse, const WarehouseLocation& start,
                             const WarehouseLocation& end) {
    if (const DistanceTable* table = warehouse.active.get()) {
        assert(table->holds(start.node) && table->holds(end.node));
        return table->at(start.node, end.node);
    }
    if (const DistanceTable* table = warehouse.locations.get()) {
        if (!table->holds(start.node) || !table->holds(end.node))
            throw std::invalid_argument("a location is not one of the warehouse's named locations");
        return table->at(start.node, end.node);
    }
    return gridDistance(warehouse, start, end);
}

// The same on the default grid.
inline int calculateDistance(const WarehouseLocation& start, const WarehouseLocation& end) {
    return gridDistance(Warehouse{}, start, end);
}

// A customer order. Its items are the PickTasks that refer to it by index.
struct Order {
    std::string id;
};

// One order item to pick, an element of a trolley's pick list. The derived fields are its trolley
// and its neighbours in that list, as indices (-1 = none). ScoreCalculator::updateShadowVariables
// sets them from the lists; score() and Solver::solve leave them up to date.
struct PickTask {
    std::string id;
    int orderIndex = -1;         // index into OrderPickingSolution::orders
    std::string productName;     // informational
    int volume = 0;              // the order item's (== product's) volume, cm3
    WarehouseLocation location;  // product location

    // Derived fields.
    int trolleyIndex = -1;
    int previousPickTask = -1;
    int nextPickTask = -1;

    bool isLast() const { return nextPickTask == -1; }
};

// A trolley, a list owner. `pickTaskIndices` is the decision: the pick tasks in picking order. The
// path starts and ends at `location`.
struct Trolley {
    std::string id;
    int bucketCount = 0;
    int bucketCapacity = 0;
    WarehouseLocation location;
    std::vector<int> pickTaskIndices;  // ordered pick list
};

// The problem and its solution.
struct OrderPickingSolution {
    Warehouse warehouse;  // the layout the locations below are in
    std::vector<Order> orders;
    std::vector<Trolley> trolleys;
    std::vector<PickTask> pickTasks;

    Score score;
};

// Meters of a trolley's round trip.
inline std::int64_t calculateDistanceToTravel(const OrderPickingSolution& solution,
                                              const Trolley& trolley) {
    const Warehouse& warehouse = solution.warehouse;
    std::int64_t distance = 0;
    const WarehouseLocation* previousLocation = &trolley.location;
    for (int pickIndex : trolley.pickTaskIndices) {
        const WarehouseLocation& location = solution.pickTasks[pickIndex].location;
        distance += calculateDistance(warehouse, *previousLocation, location);
        previousLocation = &location;
    }
    distance += calculateDistance(warehouse, *previousLocation, trolley.location);
    return distance;
}

}  // namespace op

// The trolleys are the list owners, the pick tasks the elements. A pick task is in at most one
// list; one in none is unassigned, which happens only before the construction has placed it.
template <>
struct optimaru::SolutionTraits<op::OrderPickingSolution> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const op::OrderPickingSolution& s) {
        return static_cast<int>(s.trolleys.size());
    }
    static int element_count(const op::OrderPickingSolution& s) {
        return static_cast<int>(s.pickTasks.size());
    }
    static int list_size(const op::OrderPickingSolution& s, int listIndex) {
        return static_cast<int>(s.trolleys[listIndex].pickTaskIndices.size());
    }
    static int element_at(const op::OrderPickingSolution& s, int listIndex, int position) {
        return s.trolleys[listIndex].pickTaskIndices[position];
    }
    static void insert_element(op::OrderPickingSolution& s, int listIndex, int position,
                               int element) {
        auto& list = s.trolleys[listIndex].pickTaskIndices;
        list.insert(list.begin() + position, element);
    }
    static int remove_element(op::OrderPickingSolution& s, int listIndex, int position) {
        auto& list = s.trolleys[listIndex].pickTaskIndices;
        const int element = list[position];
        list.erase(list.begin() + position);
        return element;
    }
    static void reverse_segment(op::OrderPickingSolution& s, int listIndex, int first, int last) {
        auto& list = s.trolleys[listIndex].pickTaskIndices;
        std::reverse(list.begin() + first, list.begin() + last + 1);
    }
};

#endif  // OP_DOMAIN_HPP
