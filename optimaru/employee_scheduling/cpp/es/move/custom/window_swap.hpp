#ifndef ES_MOVE_CUSTOM_WINDOW_SWAP_HPP
#define ES_MOVE_CUSTOM_WINDOW_SWAP_HPP

// The window swap move, in a header so that a build's own moves (docs/build-extensions.md) can
// register it with other options, beside the one of solver.cpp.
//
// The solver passes getters for the employees with a hard violation and for their shifts. A build
// that does not see the calculator uses noPenalizedEmployees() and noShiftsOf(): every seed shift
// is then a uniform draw. A getter returns a reference, so the list must outlive the call: a lambda
// that returns a vector by value compiles, but the move then reads a destroyed temporary.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "es/model/domain.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

// The employees with a hard violation, and the shifts of one employee.
using PenalizedGetter = std::function<const std::vector<int>&()>;
using ShiftsOfGetter = std::function<const std::vector<int>&(int)>;

// Getters for a move registered without the calculator.
inline PenalizedGetter noPenalizedEmployees() {
    return []() -> const std::vector<int>& {
        static const std::vector<int> none;
        return none;
    };
}
inline ShiftsOfGetter noShiftsOf() {
    return [](int) -> const std::vector<int>& {
        static const std::vector<int> none;
        return none;
    };
}

// Moves never pick a pinned shift.
inline bool pinnedShift(const EmployeeSchedule& schedule, int i) {
    return i >= 0 && schedule.shifts[i].pinned;
}

// A movable shift: with `probability` one of a random employee with a hard violation, if there is
// one, else a uniform draw. -1 when every shift is pinned.
inline int randomShiftFromHotEmployee(const EmployeeSchedule& schedule,
                                      const PenalizedGetter& penalized,
                                      const ShiftsOfGetter& shiftsOf, std::mt19937_64& rng,
                                      double probability) {
    if (schedule.shifts.empty()) return -1;
    const std::vector<int>& hot = penalized();
    if (!hot.empty() && optimaru::random_unit(rng) < probability) {
        const std::vector<int>& list = shiftsOf(hot[rng() % hot.size()]);
        if (!list.empty()) {
            const int s = list[rng() % list.size()];
            if (!pinnedShift(schedule, s)) return s;
        }
    }
    const int n = static_cast<int>(schedule.shifts.size());
    for (int t = 0; t < 8; ++t) {
        const int s = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
        if (!pinnedShift(schedule, s)) return s;
    }
    for (int s = 0; s < n; ++s)
        if (!pinnedShift(schedule, s)) return s;
    return -1;  // every shift is pinned
}

// Two employees swap all their movable shifts in a window of days around a seed shift, which mostly
// belongs to an employee with a hard violation. One batch.
//
// The partner is a uniform draw among the others. Two options change that:
//   - partnerCount > 1 tries the swap with that many distinct partners and
//     proposes the best one (one score evaluation per partner whose swap
//     changes at least two shifts; a single such partner is not scored);
//   - eligible draws the partners from those who can work the seed shift; a
//     seed shift without one is drawn again. The other shifts of the window
//     are not checked, the score counts their violations.
class EmployeeWindowSwapMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    // `eligible` is buildEligibleEmployees of the schedule, or nullptr for partners from everyone.
    // `schedule` has the same shifts as the one the editor works on (the move keeps them by day),
    // and the getters return valid indices of it.
    EmployeeWindowSwapMove(const EmployeeSchedule& schedule, int maxDays, int partnerCount,
                           std::shared_ptr<const std::vector<std::vector<int>>> eligible,
                           PenalizedGetter penalized, ShiftsOfGetter shiftsOf)
        : maxDays_(std::max(1, maxDays)),
          partnerCount_(std::max(1, partnerCount)),
          eligible_(std::move(eligible)),
          penalized_(std::move(penalized)),
          shiftsOf_(std::move(shiftsOf)) {
        int horizon = 0;
        for (const Shift& shift : schedule.shifts) horizon = std::max(horizon, shift.startDay + 1);
        shiftsByDay_.resize(horizon);
        for (int i = 0; i < static_cast<int>(schedule.shifts.size()); ++i) {
            const int day = schedule.shifts[i].startDay;
            if (day >= 0) shiftsByDay_[day].push_back(i);
        }
    }

    const char* name() const override { return "employeeWindowSwap"; }

    bool apply(optimaru::OperatorContext<EmployeeSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        EmployeeSchedule& schedule = ctx.editor.solution();
        const int employeeCount = static_cast<int>(schedule.employees.size());
        const int shiftCount = static_cast<int>(schedule.shifts.size());
        if (shiftCount == 0 || employeeCount < 2) return false;

        lastChanged_.clear();
        for (int attempt = 0; attempt < 16; ++attempt) {
            const int seedShift =
                    randomShiftFromHotEmployee(schedule, penalized_, shiftsOf_, rng, 0.60);
            if (seedShift < 0) return false;
            const int employeeA = schedule.shifts[seedShift].employeeIndex;
            if (employeeA < 0) continue;
            drawPartners(seedShift, employeeA, employeeCount, rng);
            if (partners_.empty()) continue;

            const int windowLength =
                    1 + static_cast<int>(rng() % static_cast<std::uint64_t>(maxDays_));
            const int seedDay = schedule.shifts[seedShift].startDay;
            const int startDay =
                    seedDay - static_cast<int>(rng() % static_cast<std::uint64_t>(windowLength));
            const int endDay = startDay + windowLength;
            const int firstDay = std::max(0, startDay);
            const int lastDay = std::min(endDay, static_cast<int>(shiftsByDay_.size()));

            // A single partner whose swap changes at least two shifts is proposed unscored.
            bool found = false;
            int swaps = 0;
            Score bestScore{};
            int bestPartner = -1;
            for (int employeeB : partners_) {
                collectWindow(schedule, employeeA, employeeB, firstDay, lastDay, candidate_);
                if (candidate_.size() < 2) continue;
                ++swaps;
                if (!found) {
                    found = true;
                    lastChanged_.swap(candidate_);
                    bestPartner = employeeB;
                    continue;
                }
                if (swaps == 2) {  // score the first one too, now there is a choice
                    bestScore = scoreSwap(ctx, lastChanged_, employeeA, bestPartner);
                }
                const Score score = scoreSwap(ctx, candidate_, employeeA, employeeB);
                if (score > bestScore) {
                    bestScore = score;
                    bestPartner = employeeB;
                    lastChanged_.swap(candidate_);
                }
            }
            if (found) {
                swapWindow(ctx, lastChanged_, employeeA, bestPartner);
                for (const std::pair<int, int>& change : lastChanged_)
                    entities.push_back(change.first);
                return true;
            }
            lastChanged_.clear();
        }
        return false;
    }

    void undo_last(optimaru::OperatorContext<EmployeeSchedule>& ctx) override {
        ctx.editor.begin_batch();
        for (auto it = lastChanged_.rbegin(); it != lastChanged_.rend(); ++it) {
            ctx.editor.assign(it->first, it->second);
        }
        ctx.editor.end_batch();
    }

private:
    // Up to partnerCount_ distinct partners for employee A into partners_, or none. Uniform among
    // the others, with at most 4 * partnerCount_ draws; with eligible_ among those eligible for the
    // seed shift, all of them without a draw when they are no more than partnerCount_.
    void drawPartners(int seedShift, int employeeA, int employeeCount, std::mt19937_64& rng) {
        partners_.clear();
        const int wanted = std::min(partnerCount_, employeeCount - 1);
        const int maxDraws = 4 * wanted;
        if (!eligible_) {
            for (int draw = 0; draw < maxDraws && static_cast<int>(partners_.size()) < wanted;
                 ++draw) {
                int employeeB =
                        static_cast<int>(rng() % static_cast<std::uint64_t>(employeeCount - 1));
                if (employeeB >= employeeA) ++employeeB;
                addPartner(employeeB);
            }
            return;
        }
        const std::vector<int>& pool = (*eligible_)[seedShift];
        const int others = static_cast<int>(pool.size()) -
                           (std::find(pool.begin(), pool.end(), employeeA) != pool.end() ? 1 : 0);
        if (others <= wanted) {
            for (int employee : pool)
                if (employee != employeeA) partners_.push_back(employee);
            return;
        }
        for (int draw = 0; draw < maxDraws && static_cast<int>(partners_.size()) < wanted; ++draw) {
            const int employeeB = pool[rng() % pool.size()];
            if (employeeB != employeeA) addPartner(employeeB);
        }
    }

    void addPartner(int employee) {
        if (std::find(partners_.begin(), partners_.end(), employee) == partners_.end())
            partners_.push_back(employee);
    }

    // The movable shifts of A and B that start on [firstDay, lastDay), with their employee, sorted
    // by shift.
    void collectWindow(const EmployeeSchedule& schedule, int employeeA, int employeeB, int firstDay,
                       int lastDay, std::vector<std::pair<int, int>>& out) const {
        out.clear();
        for (int day = firstDay; day < lastDay; ++day) {
            for (int shift : shiftsByDay_[day]) {
                const Shift& s = schedule.shifts[shift];
                if (s.pinned) continue;  // never reassign a pinned shift
                const int employee = s.employeeIndex;
                if (employee == employeeA || employee == employeeB)
                    out.push_back({shift, employee});
            }
        }
        std::sort(out.begin(), out.end());
    }

    static void swapWindow(optimaru::OperatorContext<EmployeeSchedule>& ctx,
                           const std::vector<std::pair<int, int>>& changes, int employeeA,
                           int employeeB) {
        ctx.editor.begin_batch();
        for (auto [shift, employee] : changes) {
            ctx.editor.assign(shift, employee == employeeA ? employeeB : employeeA);
        }
        ctx.editor.end_batch();
    }

    // The score with the swap made; the swap is then undone.
    static Score scoreSwap(optimaru::OperatorContext<EmployeeSchedule>& ctx,
                           const std::vector<std::pair<int, int>>& changes, int employeeA,
                           int employeeB) {
        swapWindow(ctx, changes, employeeA, employeeB);
        const Score score = ctx.editor.score();
        ctx.editor.begin_batch();
        for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
            ctx.editor.assign(it->first, it->second);
        }
        ctx.editor.end_batch();
        return score;
    }

    int maxDays_;
    int partnerCount_;
    std::shared_ptr<const std::vector<std::vector<int>>> eligible_;  // per shift; null: anyone
    PenalizedGetter penalized_;
    ShiftsOfGetter shiftsOf_;
    std::vector<std::vector<int>> shiftsByDay_;
    std::vector<int> partners_;
    std::vector<std::pair<int, int>> candidate_;
    std::vector<std::pair<int, int>> lastChanged_;
};

}  // namespace es

#endif  // ES_MOVE_CUSTOM_WINDOW_SWAP_HPP
