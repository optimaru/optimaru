#ifndef OP_LAYOUT_HPP
#define OP_LAYOUT_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "op/model/domain.hpp"

namespace op {

// A grid of the given size. Throws std::invalid_argument outside 1..Warehouse::MAX_COLUMN_COUNT
// columns, 1..MAX_SHELVING_ROW_COUNT rows, and 1..MAX_SHELVING_SIZE meters of width, height and
// padding.
Warehouse makeGridWarehouse(int columnCount = Warehouse::DEFAULT_COLUMN_COUNT,
                            int shelvingRowCount = Warehouse::DEFAULT_SHELVING_ROW_COUNT,
                            int shelvingWidth = Warehouse::DEFAULT_SHELVING_WIDTH,
                            int shelvingHeight = Warehouse::DEFAULT_SHELVING_HEIGHT,
                            int shelvingPadding = Warehouse::DEFAULT_SHELVING_PADDING);

// A layout of named locations: 1..Warehouse::MAX_LOCATIONS unique `ids` and the whole meters
// meters[from][to]; the table may be asymmetric. Throws std::invalid_argument for a table that is
// not square over the ids, a repeated id, a distance outside 0..Warehouse::MAX_DISTANCE, or a
// location that is not 0 meters from itself.
Warehouse makeNamedWarehouse(std::vector<std::string> ids,
                             const std::vector<std::vector<std::int64_t>>& meters);

// Throws std::invalid_argument, starting with `owner`, when `location` is not in `warehouse`:
// outside the grid, not one of the named locations, or made for another warehouse.
void checkLocation(const Warehouse& warehouse, const WarehouseLocation& location,
                   const std::string& owner);

// Throws std::invalid_argument naming the first trolley or pick task that is not in the solution's
// warehouse, and for a grid whose numbers are out of range. Solver::solve calls it, and so does
// every Python entry point that measures distances.
void checkLayout(const OrderPickingSolution& solution);

// The distance table of a solve (Warehouse::active), set while this object lives. For a named
// layout it is the layout's own table; for a grid, the distances between the distinct locations in
// use, each of which gets its node. A grid with more than kMaxGridNodes such locations gets no
// table and keeps computing.
//
// Copies of the solution made meanwhile share the table. On a copy that already has one (a parallel
// start) this object does nothing.
class ActiveDistances {
public:
    // 16 MB of distances. Up to this size the table was measured faster than the grid arithmetic.
    static constexpr int kMaxGridNodes = 2048;

    explicit ActiveDistances(OrderPickingSolution& solution);
    ~ActiveDistances();
    ActiveDistances(const ActiveDistances&) = delete;
    ActiveDistances& operator=(const ActiveDistances&) = delete;

private:
    OrderPickingSolution& solution_;
    bool owner_ = true;  // false: the table was there already, and stays
};

}  // namespace op

#endif  // OP_LAYOUT_HPP
