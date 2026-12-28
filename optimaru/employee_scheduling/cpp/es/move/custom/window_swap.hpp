#ifndef ES_MOVE_CUSTOM_WINDOW_SWAP_HPP
#define ES_MOVE_CUSTOM_WINDOW_SWAP_HPP

// The window swap move of employee scheduling (EmployeeWindowSwapMove), in a
// header so that a move of a build's own (docs/build-extensions.md, "A build's own
// moves") can register it with options of its own, beside the one the solver
// registers from Solver::Config (solver.cpp, registerMoves) and without
// touching the ruin window that shares employee_window_max_days there.
//
// The solver hands the move the calculator's employees with a hard violation
// and their shifts (PenalizedGetter, ShiftsOfGetter). A build's MoveExtension
// does not see the calculator: noPenalizedEmployees() and noShiftsOf() return
// an empty list, which makes every seed shift a uniform draw among the movable
// ones. A getter returns a reference, so one of a build's own must return a
// list that outlives the call: a lambda that returns a std::vector by value
// still compiles and leaves the move reading a destroyed temporary.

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

// The employees with a hard violation now, and the shifts of one employee.
using PenalizedGetter = std::function<const std::vector<int>&()>;
using ShiftsOfGetter = std::function<const std::vector<int>&(int)>;

// Getters for a move registered without the calculator: no employee has a
// hard violation, and nobody has shifts (read only when one has).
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

// A pinned shift keeps its assignment fixed — moves must never pick one.
inline bool pinnedShift(const EmployeeSchedule& schedule, int i) {
    return i >= 0 && schedule.shifts[i].pinned;
}

// A movable shift: with probability `probability`, one of a random employee
// with a hard violation (when there is one), else a uniform draw among the
// shifts; -1 when every shift is pinned.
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

// Swaps two employees' assignments over a window of days around a seed shift
// (drawn mostly from an employee with a hard violation): every movable shift
// of A in the window goes to B and every one of B's to A, in one batch.
//
// The partner B is drawn uniformly among the other employees. Two opt-in
// options (Solver::Config) change that, both off at their defaults, which
// draw the same numbers and propose the same swap as without them:
//   - partnerCount (employee_window_partners) > 1: draw that many distinct
//     partners, try the swap with each through the editor and propose the
//     best scoring one (one score evaluation per partner whose swap changes
//     at least two shifts; a single such partner is proposed unscored);
//   - eligible (employee_window_eligible_partners): draw the partners from
//     those eligible for the seed shift (buildEligibleEmployees: its skill,
//     not on leave on it) instead of from everybody; a seed shift without
//     such a partner is drawn again. Only the seed shift is checked: the
//     window's other shifts of A may still go to a partner who lacks their
//     skill or is on leave on them, which the score then counts.
class EmployeeWindowSwapMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    // `eligible`: buildEligibleEmployees of the schedule when partners are
    // drawn from those eligible for the seed shift, nullptr otherwise.
    // `schedule` is the one the editor works on (or one with the same shifts:
    // the move keeps its shifts by day), `eligible` is built from it, and the
    // getters return valid employee and shift indices of it.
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

            // The swap with each partner; with one partner that changes at
            // least two shifts it is proposed as it is, unscored.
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
    // Up to partnerCount_ distinct partners for employee A into partners_,
    // none when there is nobody to draw. Drawn uniformly among the other
    // employees (one draw each, until partnerCount_ distinct ones or
    // 4 x partnerCount_ draws), or, with eligible_, among the other employees
    // eligible for the seed shift (all of them, without a draw, when there
    // are no more than partnerCount_).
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

    // The movable shifts of A and B starting on [firstDay, lastDay), with
    // their employee now, sorted by shift.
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

    // The score of the schedule with the swap made, which is then undone.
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
