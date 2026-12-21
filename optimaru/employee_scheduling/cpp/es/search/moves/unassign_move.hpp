#ifndef ES_SEARCH_MOVES_UNASSIGN_MOVE_HPP
#define ES_SEARCH_MOVES_UNASSIGN_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "es/model/domain.hpp"
#include "es/search/moves/window_swap.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

// Sets a shift to unassigned (employeeIndex = -1). The generic change/swap
// moves only ever pick a real employee (the value range is the employee list),
// so without this the search can never empty a slot. Late Acceptance keeps an
// unassignment only if it improves the score.
//
// Targeted selection: among a random sample of assigned shifts (whose coverage
// group still has >= 2 assigned, so emptying keeps at least one), prefer the
// most worthwhile to empty — first any shift falling on the assignee's
// undesired day (removing a preference penalty), then the most over-staffed
// coverage group (day + location). Beats blind random unassignment: it aims
// straight at the slots whose emptying tends to improve the score.
class UnassignMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    explicit UnassignMove(const EmployeeSchedule& schedule) {
        std::map<std::pair<int, std::string>, int> gidx;
        groupOf_.assign(schedule.shifts.size(), -1);
        for (std::size_t i = 0; i < schedule.shifts.size(); ++i) {
            std::pair<int, std::string> key(schedule.shifts[i].startDay,
                                            schedule.shifts[i].location);
            auto it = gidx.find(key);
            int g;
            if (it == gidx.end()) {
                g = static_cast<int>(groups_.size());
                gidx.emplace(key, g);
                groups_.emplace_back();
            } else {
                g = it->second;
            }
            groupOf_[i] = g;
            groups_[g].push_back(static_cast<int>(i));
        }
    }

    const char* name() const override { return "employeeUnassign"; }

    bool apply(optimaru::OperatorContext<EmployeeSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        EmployeeSchedule& schedule = ctx.editor.solution();
        const int n = static_cast<int>(schedule.shifts.size());
        if (n == 0) return false;
        int best = -1;
        long bestWorth = -1;
        for (int attempt = 0; attempt < 24; ++attempt) {
            const int shift = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
            if (schedule.shifts[shift].pinned) continue;  // never unassign a pinned shift
            const int emp = schedule.shifts[shift].employeeIndex;
            if (emp < 0) continue;
            const std::vector<int>& group = groups_[groupOf_[shift]];
            int occ = 0;
            for (int g : group)
                if (schedule.shifts[g].employeeIndex >= 0) ++occ;
            if (occ < 2) continue;  // keep at least one assigned in the group
            const bool undesired = schedule.employees[emp].undesiredDates.count(
                                           schedule.shifts[shift].startDay) > 0;
            const long worth = (undesired ? 1000 : 0) + occ;
            if (worth > bestWorth) {
                bestWorth = worth;
                best = shift;
            }
        }
        if (best < 0) return false;
        lastShift_ = best;
        lastOldEmployee_ = schedule.shifts[best].employeeIndex;
        ctx.editor.assign(best, -1);
        entities.push_back(best);
        return true;
    }

    void undo_last(optimaru::OperatorContext<EmployeeSchedule>& ctx) override {
        ctx.editor.assign(lastShift_, lastOldEmployee_);
    }

private:
    std::vector<std::vector<int>> groups_;  // coverage group -> shift indices
    std::vector<int> groupOf_;              // shift -> group
    int lastShift_ = -1;
    int lastOldEmployee_ = -1;
};

}  // namespace es

#endif  // ES_SEARCH_MOVES_UNASSIGN_MOVE_HPP
