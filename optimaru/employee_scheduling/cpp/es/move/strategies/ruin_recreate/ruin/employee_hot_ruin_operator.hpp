#ifndef ES_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_EMPLOYEE_HOT_RUIN_OPERATOR_HPP
#define ES_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_EMPLOYEE_HOT_RUIN_OPERATOR_HPP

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

class EmployeeHotRuinOperator final : public optimaru::RuinOperator<EmployeeSchedule> {
public:
    EmployeeHotRuinOperator(int maxDays, PenalizedGetter penalized, ShiftsOfGetter shiftsOf)
        : maxDays_(std::max(1, maxDays)),
          penalized_(std::move(penalized)),
          shiftsOf_(std::move(shiftsOf)) {}

    const char* name() const override { return "employeeHotRuin"; }

    std::vector<int> select_ruin_set(optimaru::OperatorContext<EmployeeSchedule>& ctx,
                                     int ruinCount, std::mt19937_64& rng) override {
        const EmployeeSchedule& schedule = ctx.editor.solution();
        const int shiftCount = static_cast<int>(schedule.shifts.size());
        const int employeeCount = static_cast<int>(schedule.employees.size());
        if (shiftCount == 0 || ruinCount <= 0) return {};

        std::vector<int> ruined;
        ruined.reserve(std::min(ruinCount, shiftCount));
        std::vector<char> used(shiftCount, 0);
        auto add = [&](int shift) {
            if (shift < 0 || shift >= shiftCount || used[shift] ||
                static_cast<int>(ruined.size()) >= ruinCount) {
                return;
            }
            used[shift] = 1;
            ruined.push_back(shift);
        };

        int employee = -1;
        const std::vector<int>& hot = penalized_();
        if (!hot.empty()) {
            employee = hot[rng() % hot.size()];
        } else if (employeeCount > 0) {
            for (int attempt = 0; attempt < employeeCount * 2; ++attempt) {
                int candidate = static_cast<int>(rng() % static_cast<std::uint64_t>(employeeCount));
                if (!shiftsOf_(candidate).empty()) {
                    employee = candidate;
                    break;
                }
            }
        }

        if (employee >= 0) {
            const std::vector<int>& assigned = shiftsOf_(employee);
            if (!assigned.empty()) {
                const int seedShift = assigned[rng() % assigned.size()];
                const int windowLength =
                        1 + static_cast<int>(rng() % static_cast<std::uint64_t>(maxDays_));
                const int seedDay = schedule.shifts[seedShift].startDay;
                const int startDay =
                        seedDay -
                        static_cast<int>(rng() % static_cast<std::uint64_t>(windowLength));
                const int endDay = startDay + windowLength;

                for (int shift : assigned) {
                    const int day = schedule.shifts[shift].startDay;
                    if (day >= startDay && day < endDay) add(shift);
                }
                for (int shift = 0; shift < shiftCount; ++shift) {
                    const int day = schedule.shifts[shift].startDay;
                    if (day >= startDay && day < endDay) add(shift);
                }
                for (int shift : assigned) add(shift);
            }
        }

        while (static_cast<int>(ruined.size()) < ruinCount &&
               static_cast<int>(ruined.size()) < shiftCount) {
            add(static_cast<int>(rng() % static_cast<std::uint64_t>(shiftCount)));
        }
        return ruined;
    }

private:
    int maxDays_;
    PenalizedGetter penalized_;
    ShiftsOfGetter shiftsOf_;
};

}  // namespace es

#endif  // ES_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_EMPLOYEE_HOT_RUIN_OPERATOR_HPP
