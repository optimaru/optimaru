#ifndef ES_MOVE_CUSTOM_SMART_CHANGE_MOVE_HPP
#define ES_MOVE_CUSTOM_SMART_CHANGE_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "es/model/domain.hpp"
#include "es/move/custom/penalized_employees.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

inline void addSmartChangeCandidate(std::vector<int>& candidates, int employee, int oldEmployee,
                                    int limit) {
    if (employee == oldEmployee || employee < 0 || static_cast<int>(candidates.size()) >= limit) {
        return;
    }
    if (std::find(candidates.begin(), candidates.end(), employee) == candidates.end()) {
        candidates.push_back(employee);
    }
}

class SmartChangeMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    static constexpr const char* kSetting = "smart_change";
    static constexpr bool kDefaultOn = false;
    static constexpr const char* kDescription =
            "Try several employees for one shift and propose the best. Needs custom_moves.guided.";

    template <typename Context>
    static std::unique_ptr<SmartChangeMove> from(const Context& context) {
        if (!context.config.guided_moves) return nullptr;
        return std::make_unique<SmartChangeMove>(*context.eligible,
                                                 context.config.smart_change_candidate_count,
                                                 context.penalized, context.shiftsOf);
    }

    SmartChangeMove(std::vector<std::vector<int>> eligible, int candidateCount,
                    PenalizedGetter penalized, ShiftsOfGetter shiftsOf)
        : eligible_(std::move(eligible)),
          candidateCount_(std::max(1, candidateCount)),
          penalized_(std::move(penalized)),
          shiftsOf_(std::move(shiftsOf)) {}

    const char* name() const override { return "employeeSmartChange"; }

    bool apply(optimaru::OperatorContext<EmployeeSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        EmployeeSchedule& schedule = ctx.editor.solution();
        const int employeeCount = static_cast<int>(schedule.employees.size());
        if (schedule.shifts.empty() || employeeCount < 2) return false;

        const int shift = randomShiftFromHotEmployee(schedule, penalized_, shiftsOf_, rng, 0.75);
        if (shift < 0) return false;
        const int oldEmployee = schedule.shifts[shift].employeeIndex;
        const int limit = std::min(candidateCount_, employeeCount - (oldEmployee >= 0 ? 1 : 0));
        if (limit <= 0) return false;

        candidates_.clear();
        if (shift < static_cast<int>(eligible_.size()) && !eligible_[shift].empty()) {
            const std::vector<int>& pool = eligible_[shift];
            if (static_cast<int>(pool.size()) <= limit) {
                for (int employee : pool)
                    addSmartChangeCandidate(candidates_, employee, oldEmployee, limit);
            } else {
                const int maxAttempts = std::max(12, limit * 6);
                for (int attempt = 0;
                     attempt < maxAttempts && static_cast<int>(candidates_.size()) < limit;
                     ++attempt) {
                    addSmartChangeCandidate(candidates_, pool[rng() % pool.size()], oldEmployee,
                                            limit);
                }
            }
        }
        for (int attempt = 0;
             static_cast<int>(candidates_.size()) < limit && attempt < employeeCount * 2;
             ++attempt) {
            addSmartChangeCandidate(
                    candidates_,
                    static_cast<int>(rng() % static_cast<std::uint64_t>(employeeCount)),
                    oldEmployee, limit);
        }
        if (candidates_.empty()) return false;

        bool initialized = false;
        Score bestScore{std::numeric_limits<std::int64_t>::min(),
                        -std::numeric_limits<double>::infinity()};
        int bestEmployee = candidates_.front();
        for (int employee : candidates_) {
            ctx.editor.assign(shift, employee);
            Score score = ctx.editor.score();
            ctx.editor.assign(shift, oldEmployee);
            if (!initialized || score > bestScore) {
                initialized = true;
                bestScore = score;
                bestEmployee = employee;
            }
        }

        lastShift_ = shift;
        lastOldEmployee_ = oldEmployee;
        ctx.editor.assign(shift, bestEmployee);
        entities.push_back(shift);
        return true;
    }

    void undo_last(optimaru::OperatorContext<EmployeeSchedule>& ctx) override {
        ctx.editor.assign(lastShift_, lastOldEmployee_);
    }

private:
    std::vector<std::vector<int>> eligible_;
    int candidateCount_;
    PenalizedGetter penalized_;
    ShiftsOfGetter shiftsOf_;
    std::vector<int> candidates_;
    int lastShift_ = -1;
    int lastOldEmployee_ = -1;
};

}  // namespace es

#endif  // ES_MOVE_CUSTOM_SMART_CHANGE_MOVE_HPP
