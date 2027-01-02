#ifndef ES_SCORE_CONSTRAINT_LOCATION_RUN_GAP_COST_HPP
#define ES_SCORE_CONSTRAINT_LOCATION_RUN_GAP_COST_HPP

#include "es/score/constraint/location_presence_base.hpp"

namespace es {

// minGap - gap for every two runs in a row at the location (empty = any work) that are fewer than
// `minGap` days apart. The default 0 never costs.
struct LocationRunGapCost final : LocationPresenceBase {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<LocationRunGapCost> from(const Params& params) {
        return std::make_unique<LocationRunGapCost>(
                kDefaultWeight, params.get("location", std::string()), params.get("min_gap", 0));
    }

    explicit LocationRunGapCost(double weight = kDefaultWeight, std::string location = {},
                                int minGap = 0)
        : LocationPresenceBase("locationRunGapCost", weight, kDefaultLevel, std::move(location)),
          minGap_(minGap) {
        label = "Location run gap[" + (loc_.empty() ? std::string("work") : loc_) + " " +
                std::to_string(minGap_) + "]";  // display only
    }
    double cost(const EmployeeSchedule&, int, const std::vector<int>& members) const override {
        for (int i : members)
            if (match_[i]) present_[day_[i]] = 1;
        double c = 0;
        std::int32_t lastEnd = -1;  // last day of the previous run (-1 = none yet)
        std::int32_t d = 0;
        while (d < horizon_) {
            if (present_[d]) {
                std::int32_t start = d;
                while (d < horizon_ && present_[d]) ++d;
                std::int32_t end = d - 1;
                if (lastEnd >= 0) {
                    const std::int32_t gap = start - lastEnd - 1;
                    if (gap < minGap_) c += minGap_ - gap;
                }
                lastEnd = end;
            } else {
                ++d;
            }
        }
        for (int i : members)
            if (match_[i]) present_[day_[i]] = 0;
        return c;
    }

private:
    int minGap_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_LOCATION_RUN_GAP_COST_HPP
