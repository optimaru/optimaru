// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP
#define OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace optimaru {

// How many members cover each cell of a row: beds x nights, rooms x time
// grains, crews x days. A member covers a run of cells [first, end) of one
// row, and two members in one row form one pair per cell both cover, so
// "overlap summed over every pair" is kept move by move: a member joining a
// row adds the counts it finds over its run before it counts itself, and a
// member leaving removes the counts left after it took itself out. The two
// are mirror images, so a pair total kept from them is exactly reversible.
//
// Rows and cells are dense indexes the caller chooses. A row must be in
// [0, rows) and a single cell in [0, cells), unchecked; a run is clipped to
// [0, cells), so a run wholly outside covers nothing. Each call is one pass
// over the run, so a join or leave costs the member's length, not the number
// of other members.
class OccupancyGrid {
public:
    // `rows` x `cells`, every count 0.
    void reset(int rows, int cells) {
        rows_ = rows < 0 ? 0 : rows;
        cells_ = cells < 0 ? 0 : cells;
        counts_.assign(static_cast<std::size_t>(rows_) * static_cast<std::size_t>(cells_), 0);
    }
    int rows() const { return rows_; }
    int cells() const { return cells_; }

    // The members counted in (row, cell).
    int count(int row, int cell) const { return rowAt(row)[cell]; }

    // The counts summed over [first, end) of `row`: the pairs a member with
    // that run forms with the members counted there.
    std::int64_t sum(int row, int first, int end) const {
        clip(first, end);
        const int* cells = rowAt(row);
        std::int64_t total = 0;
        for (int cell = first; cell < end; ++cell) total += cells[cell];
        return total;
    }

    // Counts one member over [first, end) of `row` and returns the pairs it
    // forms with the members already there.
    std::int64_t join(int row, int first, int end) {
        clip(first, end);
        int* cells = rowAt(row);
        std::int64_t total = 0;
        for (int cell = first; cell < end; ++cell) total += cells[cell];
        for (int cell = first; cell < end; ++cell) ++cells[cell];
        return total;
    }

    // Takes one member out of [first, end) of `row` and returns the pairs it
    // formed with the members left there.
    std::int64_t leave(int row, int first, int end) {
        clip(first, end);
        int* cells = rowAt(row);
        std::int64_t total = 0;
        for (int cell = first; cell < end; ++cell) total += cells[cell];
        for (int cell = first; cell < end; ++cell) --cells[cell];
        return total - (end - first);
    }

private:
    void clip(int& first, int& end) const {
        if (first < 0) first = 0;
        if (end > cells_) end = cells_;
        if (end < first) end = first;
    }
    int* rowAt(int row) {
        return counts_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(cells_);
    }
    const int* rowAt(int row) const {
        return counts_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(cells_);
    }

    int rows_ = 0;
    int cells_ = 0;
    std::vector<int> counts_;  // row x cell
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP
