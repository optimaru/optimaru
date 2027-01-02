#ifndef FAB_SCORE_CALCULATION_SCORE_TERMS_HPP
#define FAB_SCORE_CALCULATION_SCORE_TERMS_HPP

#include <algorithm>
#include <cstdint>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

#include "fab/model/domain.hpp"

namespace fab {

// What a constraint prices one by one. Its component (fab/score/constraint/*_cost.hpp) has the raw
// cost of one as a static function, which the full recompute and the evaluator both call. `items`,
// unless null, gets what fab.constraint_items() lists: call terms::emit() for each entry.
enum class Per {
    // rowCost(schedule, row, p): one operation and its assignment (nullptr = none). One entry.
    Operation,
    // lotCost(schedule, lot, route, items): route[i] is the assignment of step i (nullptr = none).
    Lot,
    // machineCost(schedule, machine, rows, items): its assignments in machine order.
    Machine,
    // resourceCost(schedule, resource, users, items): its assignments, one per listing.
    Resource,
    // pinCost(schedule, pin, actual): the assignment of the pinned operation (nullptr = none). One
    // entry.
    Pin,
    // groupCost(loads, items): the loads (terms::loadOf) of the group's machines.
    MachineGroup,
    // scheduleCost(schedule, placements, items): every operation's assignment, by row.
    Schedule,
};

// The raw total of every constraint, by its place in the catalog (termOf); 0 = no violation.
using RawTotals = std::vector<std::int64_t>;
// The raw costs per item of every constraint, in the order of the Python reference.
using RawItems = std::vector<std::vector<std::int64_t>>;

// How minBatchSizeCost groups the assignments of a batch machine: by (family, key). The key is the
// batch id, or the start time when it is empty; the two never compare equal.
struct BatchKey {
    bool isId = false;
    std::int64_t first = 0;   // interned id, or the start
    std::int64_t second = 0;  // 0, or (decoded schedules) the end

    bool operator<(const BatchKey& o) const {
        return std::tie(isId, first, second) < std::tie(o.isId, o.first, o.second);
    }
    bool operator==(const BatchKey& o) const {
        return isId == o.isId && first == o.first && second == o.second;
    }
};

// One assignment as the terms read it.
struct ScorePlacement {
    int row = -1;
    int machine = -1;
    Time start = 0;
    Time end = 0;
    // Position in the assignment list, the last tie-break of the machine order.
    std::int64_t seq = 0;
    BatchKey batchKey;
};

// The assignments of one machine, in machine order (sortMachineRows); of one resource, one entry
// per listing, in list order; or of one lot, one per route step (nullptr = no assignment).
using PlacementList = std::vector<const ScorePlacement*>;

namespace terms {

inline Time overlap(Time startA, Time endA, Time startB, Time endB) {
    return std::max<Time>(0, checked::sub(std::min(endA, endB), std::max(startA, startB)));
}

// Appends one item and returns it (items null: totals only).
inline std::int64_t emit(std::vector<std::int64_t>* items, std::int64_t value) {
    if (items != nullptr) items->push_back(value);
    return value;
}

// The time-integrated excess over `capacity`: the sum over the gaps between events of max(0, active
// - capacity) * gap.
inline std::int64_t overloadArea(const PlacementList& placements, int capacity) {
    // Most lists have no two items at once: nothing to sweep.
    bool apart = capacity >= 1;
    Time latest = std::numeric_limits<Time>::min();
    for (std::size_t i = 0; apart && i < placements.size(); ++i) {
        apart = placements[i]->start >= latest && placements[i]->end >= placements[i]->start;
        latest = placements[i]->end;
    }
    if (apart) return 0;
    std::vector<std::pair<Time, int>> events;
    events.reserve(placements.size() * 2);
    for (const ScorePlacement* p : placements) {
        events.emplace_back(p->start, 1);
        events.emplace_back(p->end, -1);
    }
    std::sort(events.begin(), events.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    std::int64_t excess = 0;
    std::int64_t active = 0;
    bool hasPrevious = false;
    Time previous = 0;
    for (std::size_t i = 0; i < events.size();) {
        const Time moment = events[i].first;
        if (hasPrevious)
            excess = checked::add(excess, checked::mul(std::max<std::int64_t>(0, active - capacity),
                                                       checked::sub(moment, previous)));
        for (; i < events.size() && events[i].first == moment; ++i) active += events[i].second;
        previous = moment;
        hasPrevious = true;
    }
    return excess;
}

// The summed length of a machine's assignments.
inline std::int64_t loadOf(const PlacementList& rows) {
    std::int64_t load = 0;
    for (const ScorePlacement* p : rows) load = checked::add(load, checked::sub(p->end, p->start));
    return load;
}

inline int familyOf(const SemiconductorSchedule& schedule, const ScorePlacement* p) {
    return schedule.operationOfRow(p->row).familyIndex;
}

// The machine order of the terms: (start, end, lot id), stable on the list position.
inline void sortMachineRows(const SemiconductorSchedule& schedule, PlacementList& rows) {
    std::sort(rows.begin(), rows.end(), [&](const ScorePlacement* a, const ScorePlacement* b) {
        const int lotA = schedule.lotOfRow(a->row).idOrder;
        const int lotB = schedule.lotOfRow(b->row).idOrder;
        return std::tie(a->start, a->end, lotA, a->seq) < std::tie(b->start, b->end, lotB, b->seq);
    });
}

}  // namespace terms

// The raw costs of an assignment list, with the per-item lists when `items` is given.
RawTotals rawCostsOf(const SemiconductorSchedule& schedule,
                     const std::vector<Assignment>& assignments, RawItems* items = nullptr);

}  // namespace fab

#endif  // FAB_SCORE_CALCULATION_SCORE_TERMS_HPP
