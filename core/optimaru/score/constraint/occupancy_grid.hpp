// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP
#define OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace optimaru {

// How many members cover each cell of a row: beds x nights, rooms x time grains, crews x days. A
// member covers the cells [first, end) of one row, and two members in one row form a pair per cell
// both cover. join() and leave() return the pairs gained or lost, so a total overlap can be kept
// move by move, exactly reversible.
//
// A row must be in [0, rows) and a single cell in [0, cells), unchecked; a run is clipped to [0,
// cells). A call costs the member's length, not the number of members.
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
    int count(int row, int cell) const { return row_at(row)[cell]; }

    // The pairs that a member with this run would form with those counted in `row`.
    std::int64_t sum(int row, int first, int end) const {
        clip(first, end);
        const int* cells = row_at(row);
        std::int64_t total = 0;
        for (int cell = first; cell < end; ++cell) total += cells[cell];
        return total;
    }

    // Counts a member over [first, end) of `row`; returns the pairs it forms with those already
    // there.
    std::int64_t join(int row, int first, int end) {
        clip(first, end);
        int* cells = row_at(row);
        std::int64_t total = 0;
        for (int cell = first; cell < end; ++cell) total += cells[cell];
        for (int cell = first; cell < end; ++cell) ++cells[cell];
        return total;
    }

    // Takes a member out of [first, end) of `row`; returns the pairs it formed with those left.
    std::int64_t leave(int row, int first, int end) {
        clip(first, end);
        int* cells = row_at(row);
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
    int* row_at(int row) {
        return counts_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(cells_);
    }
    const int* row_at(int row) const {
        return counts_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(cells_);
    }

    int rows_ = 0;
    int cells_ = 0;
    std::vector<int> counts_;  // row x cell
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_OCCUPANCY_GRID_HPP
