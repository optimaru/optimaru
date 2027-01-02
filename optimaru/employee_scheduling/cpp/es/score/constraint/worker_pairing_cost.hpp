#ifndef ES_SCORE_CONSTRAINT_WORKER_PAIRING_COST_HPP
#define ES_SCORE_CONSTRAINT_WORKER_PAIRING_COST_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// Two employees who should, or should not, work together, over given (day, location) pairs; the
// caller passes only pairs both could work. penalty = false: 1 per pair where exactly one of them
// works. penalty = true: 1 per pair where both work. Never a reward. anchor and paired are employee
// indices; the default -1 never costs.
struct WorkerPairingCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<WorkerPairingCost> from(const Params& params) {
        return std::make_unique<WorkerPairingCost>(
                kDefaultWeight, params.get("anchor", -1), params.get("paired", -1),
                params.get("bucket_days", std::vector<int>{}),
                params.get("bucket_locations", std::vector<std::string>{}),
                params.get("penalty", false));
    }

    explicit WorkerPairingCost(double weight = kDefaultWeight, int anchor = -1, int paired = -1,
                               std::vector<int> bucketDays = {},
                               std::vector<std::string> bucketLocations = {}, bool penalty = false)
        : EsGlobalConstraint("workerPairingCost", weight, kDefaultLevel),
          anchor_(anchor),
          paired_(paired),
          penalty_(penalty) {
        label = "Worker pairing[" + std::to_string(anchor_) + (penalty_ ? "!=" : "==") +
                std::to_string(paired_) + "]";  // display only
        const std::size_t n = std::min(bucketDays.size(), bucketLocations.size());
        for (std::size_t i = 0; i < n; ++i)
            targets_.emplace(bucketDays[i], std::move(bucketLocations[i]));
    }
    void reset(const EmployeeSchedule& s,
               const std::vector<std::vector<int>>& members_per_unit) override {
        day_.resize(s.shifts.size());
        loc_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            day_[i] = static_cast<int>(s.shifts[i].startDay);
            loc_[i] = s.shifts[i].location;
        }
        const int units = static_cast<int>(members_per_unit.size());
        aMembers_ =
                (anchor_ >= 0 && anchor_ < units) ? members_per_unit[anchor_] : std::vector<int>{};
        bMembers_ =
                (paired_ >= 0 && paired_ < units) ? members_per_unit[paired_] : std::vector<int>{};
        recompute();
    }
    void on_unit_changed(const EmployeeSchedule&, int unit,
                         const std::vector<int>& members) override {
        if (unit != anchor_ && unit != paired_) return;
        // Both may be the same employee.
        if (unit == anchor_) aMembers_ = members;
        if (unit == paired_) bMembers_ = members;
        recompute();
    }
    double cost() const override { return cost_; }

private:
    void recompute() {
        std::set<std::pair<int, std::string>> aWorks, bWorks;
        for (int i : aMembers_) aWorks.emplace(day_[i], loc_[i]);
        for (int i : bMembers_) bWorks.emplace(day_[i], loc_[i]);
        double c = 0;
        for (const auto& t : targets_) {
            const bool a = aWorks.count(t) > 0;
            const bool b = bWorks.count(t) > 0;
            if (penalty_ ? (a && b) : (a != b)) c += 1;
        }
        cost_ = c;
    }
    int anchor_, paired_;
    bool penalty_;
    std::set<std::pair<int, std::string>>
            targets_;  // (day, location) buckets both are eligible for
    std::vector<int> aMembers_, bMembers_;
    std::vector<int> day_;
    std::vector<std::string> loc_;
    double cost_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_WORKER_PAIRING_COST_HPP
