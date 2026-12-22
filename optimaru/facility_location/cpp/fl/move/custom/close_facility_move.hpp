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

// ---------------------------------------------------------------------------
// CloseFacilityMove — the domain's missing macro move
// ---------------------------------------------------------------------------
// facilitySetupCost is a step function of "does this facility serve anybody",
// and it is about half of the soft score. No built-in move can cross that
// step: a facility only stops costing its setup once its LAST consumer
// leaves, so every single-consumer change on the way there is strictly worse
// and the late-acceptance search rejects it. That is why the plain solver
// converges within a tenth of a second and then never improves again.
//
// This operator does the whole step in one move: pick a used facility and
// empty it, either by redistributing its consumers over the facilities that
// are already open (so the move pays no new setup cost at all) or by
// migrating them together to one alternative site. The acceptor then judges
// the complete trade — exactly one score evaluation, not a sequence of
// individually-worse ones.
//
// Cost is O(consumers + facilities) per move (one census plus a short walk
// down each moved consumer's distance-ordered facility list), roughly 10x a
// built-in change move; Config::custom_move_probability sets how often it is
// drawn.
class CloseFacilityMove final : public optimaru::BatchMove<FacilityLocationProblem> {
public:
    // `preference` holds, per consumer, the `keep` nearest facilities in
    // ascending distance (flattened consumerIndex * keep + rank).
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

        // Census: consumer count, used demand and chain of consumers per
        // facility, plus the list of currently used facilities. Backwards, so
        // that a chain lists its consumers in ascending order.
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

        // The victim is being emptied: its residual capacity is irrelevant
        // and it must never be picked as a target.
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

    // Where one evicted consumer goes: the closest already-open facility with
    // room (no new setup cost), else the closest facility with room at all,
    // else the closest facility, period.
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

    // Where the whole facility moves: the closest alternative site that can
    // absorb the victim's entire load, seen from one of its consumers.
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

    // Scratch, reused across moves (no per-move allocation).
    std::vector<int> count_;
    std::vector<std::int64_t> load_;
    std::vector<int> first_;  // facility -> its first consumer, or -1
    std::vector<int> next_;   // consumer -> the next one at its facility, or -1
    std::vector<int> used_;
    std::vector<int> members_;
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_CLOSE_FACILITY_MOVE_HPP
