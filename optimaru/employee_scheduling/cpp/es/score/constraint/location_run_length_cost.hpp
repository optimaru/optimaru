#ifndef ES_SCORE_CONSTRAINT_LOCATION_RUN_LENGTH_COST_HPP
#define ES_SCORE_CONSTRAINT_LOCATION_RUN_LENGTH_COST_HPP

#include "es/score/constraint/location_presence_base.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// Per run of consecutive days at the location (empty = any work), the days missing to `minRun` or
// beyond `maxRun` (< 0 = no cap). The defaults never cost.
struct LocationRunLengthCost final : LocationPresenceBase, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<LocationRunLengthCost> from(const Params& params) {
        return std::make_unique<LocationRunLengthCost>(
                kDefaultWeight, params.get("location", std::string()), params.get("min_run", 0),
                params.get("max_run", -1), params.get("waive_min_at_end", true));
    }

    explicit LocationRunLengthCost(double weight = kDefaultWeight, std::string location = {},
                                   int minRun = 0, int maxRun = -1, bool waiveMinAtEnd = true)
        : LocationPresenceBase("locationRunLengthCost", weight, kDefaultLevel, std::move(location)),
          min_(minRun),
          max_(maxRun),
          waiveMinAtEnd_(waiveMinAtEnd) {
        label = "Location run[" + (loc_.empty() ? std::string("work") : loc_) + " " +
                std::to_string(min_) + ".." +
                (max_ < 0 ? std::string("inf") : std::to_string(max_)) + "]";  // display only
    }
    double cost(const EmployeeSchedule& s, int, const std::vector<int>& members) const override {
        for (int i : members)
            if (match_[i]) {
                present_[day_[i]] = 1;
                if (s.shifts[i].pinned) pin_[day_[i]] = 1;
            }
        double c = 0;
        std::int32_t run = 0;
        bool allPinned = true;
        for (std::int32_t d = 0; d < horizon_; ++d) {
            if (present_[d]) {
                ++run;
                if (!pin_[d]) allPinned = false;
            } else if (run > 0) {
                if (!allPinned) c += runCost(run, /*touchesEnd=*/false);
                run = 0;
                allPinned = true;
            }
        }
        if (run > 0 && !allPinned) c += runCost(run, /*touchesEnd=*/true);
        for (int i : members)
            if (match_[i]) {
                present_[day_[i]] = 0;
                pin_[day_[i]] = 0;
            }
        return c;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        rules.runs.push_back({loc_, min_, max_ < 0 ? RowRules::kNoMax : max_, waiveMinAtEnd_});
    }

private:
    // A run that reaches the last day may continue after it, so with waiveMinAtEnd_ it is not
    // charged for being short. Without it, the last day closes the run. The caller skips runs of
    // pinned days.
    double runCost(std::int32_t len, bool touchesEnd) const {
        double c = 0;
        if (!(touchesEnd && waiveMinAtEnd_) && len < min_) c += min_ - len;
        if (max_ >= 0 && len > max_) c += len - max_;
        return c;
    }
    int min_, max_;
    bool waiveMinAtEnd_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_LOCATION_RUN_LENGTH_COST_HPP
