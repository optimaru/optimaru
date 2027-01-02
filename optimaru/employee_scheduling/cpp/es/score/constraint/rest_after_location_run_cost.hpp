#ifndef ES_SCORE_CONSTRAINT_REST_AFTER_LOCATION_RUN_COST_HPP
#define ES_SCORE_CONSTRAINT_REST_AFTER_LOCATION_RUN_COST_HPP

#include "es/score/constraint/location_presence_base.hpp"

namespace es {

// The worked days among the `restDays` days after each run of days at the location (empty = any
// work), which must be free of any work.
struct RestAfterLocationRunCost final : LocationPresenceBase {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<RestAfterLocationRunCost> from(const Params& params) {
        return std::make_unique<RestAfterLocationRunCost>(
                kDefaultWeight, params.get("location", std::string()), params.get("rest_days", 1));
    }

    explicit RestAfterLocationRunCost(double weight = kDefaultWeight, std::string location = {},
                                      int restDays = 1)
        : LocationPresenceBase("restAfterLocationRunCost", weight, kDefaultLevel,
                               std::move(location)),
          rest_(restDays) {
        label = "Rest after location run[" + (loc_.empty() ? std::string("work") : loc_) + " " +
                std::to_string(rest_) + "]";  // display only
    }
    double cost(const EmployeeSchedule&, int, const std::vector<int>& members) const override {
        for (int i : members) {
            work_[day_[i]] = 1;
            if (match_[i]) present_[day_[i]] = 1;
        }
        double c = 0;
        for (std::int32_t d = 0; d < horizon_; ++d) {
            const bool runEnds = present_[d] && (d + 1 >= horizon_ || !present_[d + 1]);
            if (runEnds) {
                for (std::int32_t k = 1; k <= rest_ && d + k < horizon_; ++k)
                    if (work_[d + k]) c += 1;  // a day that should be off but is worked
            }
        }
        for (int i : members) {
            work_[day_[i]] = 0;
            if (match_[i]) present_[day_[i]] = 0;
        }
        return c;
    }

private:
    int rest_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_REST_AFTER_LOCATION_RUN_COST_HPP
