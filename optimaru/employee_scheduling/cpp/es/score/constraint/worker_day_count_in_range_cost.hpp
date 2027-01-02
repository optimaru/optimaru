#ifndef ES_SCORE_CONSTRAINT_WORKER_DAY_COUNT_IN_RANGE_COST_HPP
#define ES_SCORE_CONSTRAINT_WORKER_DAY_COUNT_IN_RANGE_COST_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"
#include "optimaru/utils/bits.hpp"

namespace es {

// The distinct days worked (at `location`; empty = any) from day lo to day hi: what is missing to
// min or beyond max (< 0 = no cap). The default range is empty and never costs. Usually for one
// employee, through worker_indices. At least K days off in a range is max = its length - K. Pinned
// days count too.
struct WorkerDayCountInRangeCost final : EsUnitConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<WorkerDayCountInRangeCost> from(const Params& params) {
        return std::make_unique<WorkerDayCountInRangeCost>(
                kDefaultWeight, params.get("lo", 0), params.get("hi", -1),
                params.get("min_count", 0), params.get("max_count", -1),
                params.get("location", std::string()));
    }

    explicit WorkerDayCountInRangeCost(double weight = kDefaultWeight, int lo = 0, int hi = -1,
                                       int minCount = 0, int maxCount = -1,
                                       std::string location = "")
        : EsUnitConstraint("workerDayCountInRangeCost", weight, kDefaultLevel),
          lo_(lo),
          hi_(hi),
          min_(minCount),
          max_(maxCount),
          loc_(std::move(location)) {
        label = "Worker day count[" + (loc_.empty() ? std::string("work") : loc_) + " " +
                std::to_string(lo_) + ".." + std::to_string(hi_) + " " + std::to_string(min_) +
                ".." + (max_ < 0 ? std::string("inf") : std::to_string(max_)) +
                "]";  // display only
        // hi - lo sizes the scratch table. hi = -1 is the empty default range.
        if (lo < 0 || lo > MAX_DAY || hi < -1 || hi > MAX_DAY) {
            throw std::invalid_argument(
                    "worker_day_count_in_range_cost: lo and hi must be days 0.." +
                    std::to_string(MAX_DAY) + ", got " + std::to_string(lo) + ".." +
                    std::to_string(hi));
        }
    }
    void on_reset(const EmployeeSchedule& s) override {
        day_.resize(s.shifts.size());
        match_.resize(s.shifts.size());
        dayBit_.resize(s.shifts.size());
        fastMask_ = hi_ >= lo_ && hi_ - lo_ + 1 <= 64;
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            day_[i] = static_cast<std::int32_t>(s.shifts[i].startDay);
            match_[i] = (loc_.empty() || s.shifts[i].location == loc_) ? 1 : 0;
            dayBit_[i] = fastMask_ && match_[i] && day_[i] >= lo_ && day_[i] <= hi_
                                 ? std::uint64_t{1} << static_cast<unsigned>(day_[i] - lo_)
                                 : 0;
        }
        seen_.assign(hi_ >= lo_ ? static_cast<std::size_t>(hi_ - lo_ + 1) : 0, 0);
    }
    double cost(const EmployeeSchedule& /*s*/, int /*unit*/,
                const std::vector<int>& members) const override {
        if (hi_ < lo_) return 0.0;
        int cnt = 0;
        if (fastMask_) {
            std::uint64_t seen = 0;
            for (int i : members) seen |= dayBit_[i];
            cnt = optimaru::bit_count(seen);
        } else {
            for (int i : members) {
                const std::int32_t d = day_[i];
                if (match_[i] && d >= lo_ && d <= hi_ &&
                    !seen_[static_cast<std::size_t>(d - lo_)]) {
                    seen_[static_cast<std::size_t>(d - lo_)] = 1;
                    ++cnt;
                }
            }
            for (int i : members) {  // restore the scratch
                const std::int32_t d = day_[i];
                if (match_[i] && d >= lo_ && d <= hi_) {
                    seen_[static_cast<std::size_t>(d - lo_)] = 0;
                }
            }
        }
        double c = 0;
        if (cnt < min_) c += min_ - cnt;
        if (max_ >= 0 && cnt > max_) c += cnt - max_;
        return c;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        if (hi_ >= lo_)
            rules.totals.push_back(
                    {lo_, hi_, loc_, false, min_, max_ < 0 ? RowRules::kNoMax : max_, {}});
    }

private:
    int lo_, hi_, min_, max_;
    std::string loc_;
    std::vector<std::int32_t> day_;
    std::vector<char> match_;
    std::vector<std::uint64_t> dayBit_;
    bool fastMask_ = false;
    mutable std::vector<char> seen_;  // scratch, zeroed after use
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_WORKER_DAY_COUNT_IN_RANGE_COST_HPP
