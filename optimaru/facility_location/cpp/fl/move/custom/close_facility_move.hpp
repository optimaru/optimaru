#ifndef FL_MOVE_CUSTOM_CLOSE_FACILITY_MOVE_HPP
#define FL_MOVE_CUSTOM_CLOSE_FACILITY_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/move/custom/facility_plan.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/utils/random.hpp"

namespace fl {

// Empties one used facility in a single move. facilitySetupCost falls only when the last consumer
// of a facility leaves, so no change of one consumer gets there.
//
// The consumers go to open facilities near them (no new setup cost), or, with the migrate
// probability, all together to one other site. O(consumers + facilities) per move, about 10 times a
// change move.
class CloseFacilityMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    static constexpr const char* kSetting = "close_facility";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription = "empty one used facility in a single step.";

    // nullptr without a list of other facilities (close_facility_keep = 0).
    template <typename Context>
    static std::unique_ptr<CloseFacilityMove> from(const Context& context) {
        if (context.keep <= 0) return nullptr;
        return std::make_unique<CloseFacilityMove>(
                context.nearest.facilities(context.keep), context.keep,
                context.config.close_facility_migrate_probability);
    }

    // `preference`: the `keep` nearest facilities per consumer (buildFacilityPreference).
    CloseFacilityMove(std::shared_ptr<std::vector<int>> preference, int keep,
                      double migrateProbability)
        : preference_(std::move(preference)),
          keep_(keep),
          migrateProbability_(migrateProbability) {}

    const char* name() const override { return "closeFacility"; }

    bool propose(const FacilityLocationProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int facilityCount = problem.facilityCount();
        const int consumerCount = problem.consumerCount();

        // Per facility: consumers, load and a chain of its consumers. Backwards, so that a chain is
        // in ascending order.
        count_.assign(facilityCount, 0);
        load_.assign(facilityCount, 0);
        first_.assign(facilityCount, -1);
        next_.resize(consumerCount);
        const Consumer* const consumers = problem.consumers.data();
        int *const count = count_.data(), *const first = first_.data(), *const next = next_.data();
        std::int64_t* const load = load_.data();
        for (int c = consumerCount - 1; c >= 0; --c) {
            const int facility = consumers[c].facility;
            if (facility < 0) continue;
            ++count[facility];
            load[facility] += consumers[c].demand;
            next[c] = first[facility];
            first[facility] = c;
        }
        used_.clear();
        for (int f = 0; f < facilityCount; ++f) {
            if (count_[f] > 0) used_.push_back(f);
        }
        if (used_.size() < 2) return false;  // nowhere to move the consumers to

        const int victim = used_[rng() % used_.size()];
        members_.clear();
        for (int c = first_[victim]; c >= 0; c = next_[c]) members_.push_back(c);

        const bool migrate = optimaru::random_unit(rng) < migrateProbability_;

        // The victim is never a target.
        count_[victim] = 0;
        load_[victim] = 0;

        int migrationTarget = -1;
        if (migrate) {
            migrationTarget = pickMigrationTarget(problem, victim, rng);
            if (migrationTarget < 0) return false;
        }

        for (int c : members_) {
            const int target = migrate ? migrationTarget : pickTarget(problem, c, victim);
            changes.push_back({c, target});
            ++count_[target];
            load_[target] += problem.consumers[c].demand;
        }
        return true;
    }

private:
    bool fits(const FacilityLocationProblem& problem, int facility, std::int64_t demand) const {
        return load_[facility] + demand <= problem.facilities[facility].capacity;
    }

    // The closest open facility with room, else the closest closed one with room, else the closest
    // one.
    int pickTarget(const FacilityLocationProblem& problem, int consumerIndex, int victim) const {
        const std::int64_t demand = problem.consumers[consumerIndex].demand;
        const int* order = preference_->data() + static_cast<std::size_t>(consumerIndex) * keep_;
        int roomAnywhere = -1;
        for (int rank = 0; rank < keep_; ++rank) {
            const int f = order[rank];
            if (f == victim) continue;
            if (!fits(problem, f, demand)) continue;
            if (count_[f] > 0) return f;  // already open: the cheapest kind of target
            if (roomAnywhere < 0) roomAnywhere = f;
        }
        if (roomAnywhere >= 0) return roomAnywhere;
        return order[0] == victim ? order[1 % keep_] : order[0];
    }

    // The closest other facility with room for the victim's whole load, seen from one of its
    // consumers.
    int pickMigrationTarget(const FacilityLocationProblem& problem, int victim,
                            std::mt19937_64& rng) const {
        std::int64_t demand = 0;
        for (int c : members_) demand += problem.consumers[c].demand;
        const int seed = members_[rng() % members_.size()];
        const int* order = preference_->data() + static_cast<std::size_t>(seed) * keep_;
        for (int rank = 0; rank < keep_; ++rank) {
            const int f = order[rank];
            if (f != victim && fits(problem, f, demand)) return f;
        }
        return -1;
    }

    std::shared_ptr<std::vector<int>> preference_;
    int keep_;
    double migrateProbability_;

    // Scratch, reused across moves.
    std::vector<int> count_;
    std::vector<std::int64_t> load_;
    std::vector<int> first_;  // facility -> its first consumer, or -1
    std::vector<int> next_;   // consumer -> the next one at its facility, or -1
    std::vector<int> used_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_CLOSE_FACILITY_MOVE_HPP
