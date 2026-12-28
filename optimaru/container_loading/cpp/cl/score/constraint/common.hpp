#ifndef CL_SCORE_CONSTRAINT_COMMON_HPP
#define CL_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "cl/model/domain.hpp"
#include "cl/score/calculation/packing.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace cl {

// What the constraint components share. A unit is a container, its members the items in loading
// order. groupSplitCost, incompleteGroupCost and singleContainerCost span containers and are
// global.
//
// Where the items stand is not in the solution: the decoder derives it from the list
// (cl/score/calculation/packing.hpp). The components share one decode per container and list
// through PackingContext.
//
// Every component needs ScoreCalculator::prepare(...) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<ContainerLoadingProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ContainerLoadingProblem>;
using ClUnitConstraint = optimaru::UnitConstraint<ContainerLoadingProblem>;
using ClGlobalConstraint = optimaru::GlobalConstraint<ContainerLoadingProblem>;

// The decodes the constraints of one calculator share. When a list has changed, its decode is kept:
// the next candidates start from it.
struct PackingContext final : optimaru::SharedConstraintContext {
    // Called by every constraint's on_reset(); the first call of a reset does the work.
    void reset(const ContainerLoadingProblem& problem) {
        if (problem_ == &problem && seen_ == generation) return;
        problem_ = &problem;
        seen_ = generation;
        cache.reset(problem);
    }

    void on_list_changed(int list) override {
        if (problem_ == nullptr) return;
        cache.pin(list, problem_->containers[static_cast<std::size_t>(list)].items);
    }

    PackingCache cache;

private:
    // The solution of the last reset, which is the one being edited (see
    // SharedConstraintContext::on_list_changed). Only pinning reads it.
    const ContainerLoadingProblem* problem_ = nullptr;
    std::uint64_t seen_ = 0;
};

namespace detail {

// A unit constraint that costs where the items of a container stand.
struct PackedConstraint : ClUnitConstraint {
    using ClUnitConstraint::ClUnitConstraint;

    const char* shared_context_key() const final { return "cl.packing"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const final {
        return std::make_unique<PackingContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) final {
        context_ = static_cast<PackingContext*>(&context);
    }
    // An override must call this first.
    void on_reset(const ContainerLoadingProblem& problem) override { context_->reset(problem); }

protected:
    // The decode of `members` as the loading order of container `unit`.
    const Packing& packing(const ContainerLoadingProblem& problem, int unit,
                           const std::vector<int>& members) const {
        return context_->cache.packing(problem, unit, members);
    }

private:
    PackingContext* context_ = nullptr;
};

// A global constraint on the placed items of the groups with a rule. Keeps, per container and
// flagged group, how many of its items the list holds and how many found a place; the raw cost is
// the sum of groupCost over the flagged groups. It reads the shared decodes, so a preview decodes
// nothing anew.
struct GroupTally {
    int group = -1;
    int listed = 0;  // items of the group in the container's list
    int placed = 0;  // of those, the ones that found a place
};

struct PlacedGroupConstraint : ClGlobalConstraint {
    using ClGlobalConstraint::ClGlobalConstraint;

    const char* shared_context_key() const final { return "cl.packing"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const final {
        return std::make_unique<PackingContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) final {
        context_ = static_cast<PackingContext*>(&context);
    }

    // Whether the group counts, and its cost from the items listed, the items placed and the
    // containers with a placed one.
    virtual bool flagged(const ContainerLoadingProblem& problem, int group) const = 0;
    virtual std::int64_t groupCost(int listed, int placed, int holders) const = 0;

    void tally(const ContainerLoadingProblem& problem, const std::vector<int>& members,
               const Packing& packing, std::vector<GroupTally>& out) const {
        out.clear();
        for (std::size_t position = 0; position < members.size(); ++position) {
            const int group = problem.groupOf[static_cast<std::size_t>(members[position])];
            if (group < 0 || !flagged_[static_cast<std::size_t>(group)]) continue;
            int& at = slot_[static_cast<std::size_t>(group)];
            if (at < 0) {
                at = static_cast<int>(out.size());
                out.push_back({group, 0, 0});
            }
            GroupTally& found = out[static_cast<std::size_t>(at)];
            ++found.listed;
            if (packing.boxOf[position] >= 0) ++found.placed;
        }
        for (const GroupTally& entry : out) slot_[static_cast<std::size_t>(entry.group)] = -1;
    }

    void reset(const ContainerLoadingProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        context_->reset(problem);
        const auto groups = static_cast<std::size_t>(problem.groupCount);
        flagged_.assign(groups, 0);
        slot_.assign(groups, -1);
        deltaSlot_.assign(groups, -1);
        active_ = false;
        for (std::size_t g = 0; g < groups; ++g) {
            flagged_[g] = flagged(problem, static_cast<int>(g)) ? 1 : 0;
            active_ = active_ || flagged_[g];
        }
        tallies_.assign(members_per_unit.size(), {});
        listed_.assign(groups, 0);
        placed_.assign(groups, 0);
        holders_.assign(groups, 0);
        total_ = 0;
        if (!active_) return;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            const std::vector<int>& members = members_per_unit[unit];
            if (members.empty()) continue;
            tally(problem, members,
                  context_->cache.packing(problem, static_cast<int>(unit), members),
                  tallies_[unit]);
            for (const GroupTally& entry : tallies_[unit]) apply(entry, +1);
        }
        for (std::size_t g = 0; g < groups; ++g) {
            if (flagged_[g]) total_ += groupCost(listed_[g], placed_[g], holders_[g]);
        }
    }

    void on_unit_changed(const ContainerLoadingProblem& problem, int unit,
                         const std::vector<int>& members) override {
        if (!active_) return;
        std::vector<GroupTally>& held = tallies_[static_cast<std::size_t>(unit)];
        scratch_.clear();
        if (!members.empty())
            tally(problem, members, context_->cache.packing(problem, unit, members), scratch_);
        touched_.clear();
        for (const GroupTally& entry : held) touched_.push_back(entry.group);
        for (const GroupTally& entry : scratch_) touched_.push_back(entry.group);
        std::sort(touched_.begin(), touched_.end());
        touched_.erase(std::unique(touched_.begin(), touched_.end()), touched_.end());
        for (int group : touched_) total_ -= costOf(group);
        for (const GroupTally& entry : held) apply(entry, -1);
        for (const GroupTally& entry : scratch_) apply(entry, +1);
        for (int group : touched_) total_ += costOf(group);
        held.swap(scratch_);
    }

    double cost() const override { return static_cast<double>(total_); }

    // Only cost() reads the tallies, and reset() rebuilds them.
    bool idle_at_weight_zero() const override { return true; }

    bool supports_preview() const override { return true; }
    double preview_cost(const ContainerLoadingProblem& problem,
                        const optimaru::PreviewedUnit* changes, int count) const override {
        if (!active_) return 0.0;
        // Swaps the tallies of the changed units, on copies of the totals.
        delta_.clear();
        for (int i = 0; i < count; ++i) {
            const int unit = changes[i].unit;
            for (const GroupTally& entry : tallies_[static_cast<std::size_t>(unit)])
                shift(entry, -1);
            const std::vector<int>& members = *changes[i].members;
            if (members.empty()) continue;
            tally(problem, members, context_->cache.packing(problem, unit, members), scratch_);
            for (const GroupTally& entry : scratch_) shift(entry, +1);
        }
        for (const Shift& change : delta_) deltaSlot_[static_cast<std::size_t>(change.group)] = -1;
        std::int64_t total = total_;
        for (const Shift& change : delta_) {
            const auto g = static_cast<std::size_t>(change.group);
            total += groupCost(listed_[g] + change.listed, placed_[g] + change.placed,
                               holders_[g] + change.holders) -
                     groupCost(listed_[g], placed_[g], holders_[g]);
        }
        return static_cast<double>(total);
    }
    // Without a flagged group the cost is 0 whatever the lists are.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const ContainerLoadingProblem& /*problem*/,
                                const optimaru::PreviewedUnit* /*changes*/, int /*count*/,
                                double& out) const override {
        if (active_) return false;
        out = 0.0;
        return true;
    }

private:
    struct Shift {
        int group;
        int listed;
        int placed;
        int holders;
    };

    std::int64_t costOf(int group) const {
        const auto g = static_cast<std::size_t>(group);
        return groupCost(listed_[g], placed_[g], holders_[g]);
    }
    void apply(const GroupTally& entry, int sign) {
        const auto g = static_cast<std::size_t>(entry.group);
        listed_[g] += sign * entry.listed;
        placed_[g] += sign * entry.placed;
        holders_[g] += sign * (entry.placed > 0 ? 1 : 0);
    }
    void shift(const GroupTally& entry, int sign) const {
        int& at = deltaSlot_[static_cast<std::size_t>(entry.group)];
        if (at < 0) {
            at = static_cast<int>(delta_.size());
            delta_.push_back({entry.group, 0, 0, 0});
        }
        Shift& found = delta_[static_cast<std::size_t>(at)];
        found.listed += sign * entry.listed;
        found.placed += sign * entry.placed;
        found.holders += sign * (entry.placed > 0 ? 1 : 0);
    }

    PackingContext* context_ = nullptr;
    std::vector<char> flagged_;
    bool active_ = false;
    std::vector<std::vector<GroupTally>> tallies_;  // per container, as last reported
    std::vector<int> listed_;
    std::vector<int> placed_;
    std::vector<int> holders_;
    std::int64_t total_ = 0;
    std::vector<int> touched_;
    mutable std::vector<GroupTally> scratch_;
    mutable std::vector<Shift> delta_;
    // Per group: its entry in the tally being built, and in delta_ (-1 = none).
    mutable std::vector<int> slot_;
    mutable std::vector<int> deltaSlot_;
};

}  // namespace detail

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_COMMON_HPP
