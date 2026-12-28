// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CALCULATION_DECOMPOSED_OBJECTIVE_HPP
#define OPTIMARU_SCORE_CALCULATION_DECOMPOSED_OBJECTIVE_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/score/constraint/cost_shaping.hpp"
#include "optimaru/score/constraint/preview_pieces.hpp"
#include "optimaru/score/constraint/violation_source.hpp"
#include "optimaru/score/constraint/shared_constraint_context.hpp"
#include "optimaru/score/constraint/constraint_metadata.hpp"
#include "optimaru/score/constraint/unit_constraint.hpp"
#include "optimaru/score/constraint/global_constraint.hpp"
#include "optimaru/score/constraint/member_change_global_constraint.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Decomposed score calculation
// ---------------------------------------------------------------------------
// Cost contract generalized over both solution shapes:
// a constraint declares that its cost decomposes as a sum over "units", and
// only writes the per-unit evaluation — the objective below turns that into
// a correct Objective by caching per-unit contributions and
// recomputing only the units a move touched.
//
//   sequence shape:  unit = one list (a route); members = its elements in order.
//               A route-level recalculation hook.
//   assignment shape: unit = one value (e.g. an employee); members = the entities
//               currently assigned to it (order NOT meaningful).
//
// Cost sign convention: positive = penalty, negative = reward (raw 0 = no
// violation), total score component = -(weight * cost). `level` routes the
// contribution into the hard accumulator (rounded per unit contribution —
// hard costs should be integral), the medium accumulator or the soft one.
// The objective keeps the three apart and folds medium into the engine's
// Score with the domain's MediumFoldOf<Solution> (see levels.hpp)
// when it reports a score. Contributions and totals follow "The range of a
// score" (levels.hpp): a non-finite contribution, or a hard one of 2^62 or
// more, throws std::overflow_error; the hard total is summed exactly
// (HardTotal) and saturates at +-INT64_MAX instead of wrapping.
//
// By default a touched unit is re-costed from scratch (correct for any
// cost()). A constraint that also implements the optional delta_cost() —
// the marginal cost of one member joining/leaving its unit — is maintained
// incrementally instead, which brings an assembly within a small constant
// factor of a fully hand-written objective while keeping cost definitions
// one small class each — and per-constraint score totals for free.

// One entry of the per-constraint score breakdown (the seed of a score
// analysis / constraint-match view). `cost` is in units of `level`: a medium
// total is NOT multiplied by the domain's medium fold.
struct ConstraintTotal {
    std::string name;
    double cost;   // weighted, sign as defined above (positive = penalizing)
    bool is_hard;  // level == Level::Hard
    Level level = Level::Soft;
    std::string label;  // ConstraintMetadata::label (empty = none)
};

template <typename Solution>
class DecomposedObjective final : public Objective<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    // How this domain folds its medium accumulator into Score (see
    // levels.hpp). MediumFold::none() unless the domain specializes
    // MediumFoldOf<Solution>.
    static constexpr MediumFold kMediumFold = MediumFoldOf<Solution>::value;

    DecomposedObjective& add(std::unique_ptr<UnitConstraint<Solution>> constraint) {
        unit_context_.push_back(bind_shared_context(*constraint));
        unit_constraints_.push_back(std::move(constraint));
        delta_groups_dirty_ = true;
        return *this;
    }
    DecomposedObjective& add(std::unique_ptr<GlobalConstraint<Solution>> constraint) {
        global_context_.push_back(bind_shared_context(*constraint));
        global_constraints_.push_back(std::move(constraint));
        return *this;
    }
    template <typename C, typename... Args>
    DecomposedObjective& emplace(Args&&... args) {
        return add(std::make_unique<C>(std::forward<Args>(args)...));
    }

    void rebuild(Solution& solution) override {
        validate_levels(solution);
        solution_ = &solution;
        if constexpr (Traits::shape == Shape::Assignment) {
            unit_count_ = Traits::value_count(solution);
            members_.assign(unit_count_, {});
            const int entity_count = Traits::entity_count(solution);
            entity_pos_.assign(entity_count, -1);
            for (int e = 0; e < entity_count; ++e) {
                int u = Traits::value_of(solution, e);
                if (u >= 0) {
                    entity_pos_[e] = static_cast<int>(members_[u].size());
                    members_[u].push_back(e);
                }
            }
        } else {
            unit_count_ = list_count_of(solution);
            members_.assign(unit_count_, {});
            for (int l = 0; l < unit_count_; ++l) reload_list_members(l);
        }
        const std::size_t cells = static_cast<std::size_t>(unit_count_) * unit_constraints_.size();
        cache_raw_.assign(cells, 0.0);
        cache_hard_.assign(cells, 0);
        cache_soft_.assign(cells, 0.0);
        delta_capable_.resize(unit_constraints_.size());
        for (auto& [key, context] : shared_contexts_) {
            (void)key;
            context->begin_reset();
        }
        // Preview capabilities, sampled once like the dispatch metadata. A
        // unit constraint at weight 0 (an opt-in objective left off) is not
        // asked on a move at all, previewed or applied: its contribution is 0
        // whatever it answers, and some such costs are the most expensive in
        // an assembly (compile_unit_dispatch puts its entries behind the ones
        // a move visits). This reset costs it, and constraint_costs() costs it
        // again once a move has passed, so its raw cost is still reported. An
        // instance whose shaping jumps at 0 previews through cost() on the
        // written-out candidate, never its piecewise answer (see
        // UnitConstraint::piecewise_cost), so a preview's raw is the applied
        // one exactly.
        piecewise_.resize(unit_constraints_.size());
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
            delta_capable_[c] = constraint.supports_delta();
            unit_constraints_[c]->on_reset(solution);
            piecewise_[c] = constraint.supports_piecewise_preview() &&
                            !shaping_jumps_at_zero(constraint.offset, constraint.clip);
        }
        reset_delta_groups(solution);
        compile_unit_dispatch();
        // Sampled once per reset, like the weights it reads (alike_lists_score_alike()).
        alike_lists_score_alike_ = true;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            if (unit_knobs(c).weight != 0.0 && unit_constraints_[c]->tells_alike_lists_apart())
                alike_lists_score_alike_ = false;
        }
        for (std::size_t g = 0; g < global_constraints_.size(); ++g) {
            if (global_knobs(g).weight != 0.0 && global_constraints_[g]->tells_alike_lists_apart())
                alike_lists_score_alike_ = false;
        }
        // Global dispatch partition: supports_member_change() is a capability
        // query (stable within one solve, like supports_delta()/scoped_units()),
        // so it is sampled once here instead of twice per member-change event.
        // Score-time metadata (weight/exponent/offset/clip/level) is sampled here too —
        // metadata overrides take effect at reset, when the cached per-unit
        // contributions are rebuilt against them anyway.
        // A global that is idle at weight 0 (GlobalConstraint::
        // idle_at_weight_zero) is in none of the three notification lists,
        // nor is one notified through its context (notified_through_context).
        // A context that hears member changes hears them whether or not its
        // readers are idle.
        member_change_globals_.clear();
        unit_change_globals_.clear();
        notified_globals_.clear();
        global_score_.clear();
        for (std::size_t g = 0; g < global_constraints_.size(); ++g) {
            GlobalConstraint<Solution>* pointer = global_constraints_[g].get();
            const bool idle = pointer->weight == 0.0 && pointer->idle_at_weight_zero();
            const bool through_context = pointer->notified_through_context();
            if (through_context) require_listening_context(g);
            if (!idle && !through_context) {
                notified_globals_.push_back(pointer);
                if (pointer->supports_member_change()) {
                    member_change_globals_.push_back(pointer);
                } else {
                    unit_change_globals_.push_back(pointer);
                }
            }
            global_score_.push_back({pointer, pointer->weight, pointer->exponent,
                                     pointer->level == Level::Hard, pointer->level == Level::Medium,
                                     pointer->supports_piecewise_preview(), pointer->offset,
                                     pointer->clip, idle, pointer->raw_source()});
            if (global_score_.back().source.sign != 1 && global_score_.back().source.sign != -1) {
                throw std::logic_error(pointer->name + ": raw_source() sign must be 1 or -1");
            }
            if (global_score_.back().source.previewed != nullptr &&
                context_of(*pointer) == nullptr) {
                throw std::logic_error(pointer->name +
                                       ": a previewed source needs a shared context");
            }
        }
        sources_.clear();
        linear_terms_.clear();
        source_medium_.clear();
        source_soft_.clear();
        source_hard_ = HardTotal{};
        source_soft_whole_ = 0;
        source_soft_magnitude_ = 0;
        source_soft_fractional_ = 0;
        unsourced_.clear();
        for (const GlobalScoreEntry& entry : global_score_) {
            if (entry.idle) continue;
            if (entry.source.value == nullptr) {
                unsourced_.push_back(&entry);
                continue;
            }
            const int level = entry.is_hard                                   ? 0
                              : (kMediumFold.has_medium() && entry.is_medium) ? 1
                                                                              : 2;
            const std::size_t at = level == 1   ? source_medium_.size()
                                   : level == 2 ? source_soft_.size()
                                                : 0;
            if (level == 1) source_medium_.push_back(0.0);
            if (level == 2) source_soft_.push_back(0.0);
            sources_.push_back({entry.source.value, entry.source.sign,
                                level == 1 ? 0 : whole_weight_of(entry), &entry, level, at});
        }
        // A medium level anywhere: the globals' medium contributions are
        // added in registration order only (see totals_with_globals).
        mixed_medium_ = std::any_of(sources_.begin(), sources_.end(),
                                    [](const SourceSlot& slot) { return slot.level == 1; }) ||
                        std::any_of(unsourced_.begin(), unsourced_.end(),
                                    [](const GlobalScoreEntry* entry) {
                                        return kMediumFold.has_medium() && entry->is_medium;
                                    });
        const bool linear =
                std::all_of(sources_.begin(), sources_.end(), [](const SourceSlot& slot) {
                    return slot.level != 1 && slot.whole_weight != 0 &&
                           slot.whole_weight < kLinearWeightLimit &&
                           slot.whole_weight > -kLinearWeightLimit;
                });
        // Below 2^11 terms the sums of linear_totals cannot overflow.
        if (!sources_.empty() && linear && sources_.size() < 2048) {
            for (const int level : {0, 2}) {
                for (const SourceSlot& slot : sources_) {
                    if (slot.level == level) {
                        linear_terms_.push_back({slot.value, slot.sign * slot.whole_weight});
                    }
                }
                if (level == 0) linear_hard_count_ = linear_terms_.size();
            }
        }
        compile_previewed_linear();
        collect_violation_sources();
        member_change_contexts_.clear();
        if constexpr (Traits::shape == Shape::Assignment) {
            for (SharedConstraintContext* context : shared_context_list_) {
                if (context->hears_member_changes()) member_change_contexts_.push_back(context);
            }
        }
        plan_fact_table();
        // Without a unit constraint (every cost spans the units), a move has no
        // cell to keep, save or put back: only the globals and contexts hear it.
        units_idle_ = unit_constraints_.empty() && unit_change_globals_.empty();
        this->set_previews_changes(changes_can_be_previewed());
        this->set_previews_batches(this->previews_changes() && batches_can_be_previewed());
        globals_previewed_ = globals_serve_previews();
        globals_previewed_for_ = global_constraints_.size();
        delta_group_ptrs_.clear();
        counting_groups_.clear();
        for (const auto& group : delta_groups_) {
            delta_group_ptrs_.push_back(group.get());
            if (!group->supports_change_preview()) counting_groups_.push_back(group.get());
        }
        hard_units_ = HardTotal();
        medium_units_ = 0.0;
        soft_units_ = 0.0;
        unit_hard_.assign(unit_count_, HardTotal());
        penalized_.clear();
        penalized_pos_.assign(unit_count_, -1);
        batch_depth_ = 0;
        dirty_units_.assign(unit_count_, 0);
        dirty_unit_list_.clear();
        trial_active_ = false;
        rollback_active_ = false;
        saved_units_.assign(unit_count_, 0);
        batch_slot_.assign(unit_count_, -1);
        saved_unit_list_.clear();
        saved_raw_.resize(cells);
        saved_hard_.resize(cells);
        saved_soft_.resize(cells);
        saved_unit_hard_.resize(unit_count_);
        for (int u = 0; u < unit_count_; ++u) refresh_unit(u, dispatch_end(u));
        verify_share_classes();
        for (const auto& g : global_constraints_) g->reset(solution, members_);
        compile_preview_globals();
        moved_since_reset_ = false;
        // Every constraint, unit and global, has seen the solution: the shared
        // contexts may now build whatever they keep per list.
        if constexpr (Traits::shape == Shape::Sequence) {
            for (SharedConstraintContext* context : shared_context_list_) {
                for (int l = 0; l < unit_count_; ++l) context->on_list_changed(l);
            }
        }
    }

    // assignment: the entity leaves its old value's unit and joins the new one.
    // Delta-capable constraints fold the change into the cached raw cost;
    // the rest re-cost the touched unit from scratch.
    //
    // The bodies are behind `if constexpr` because these are virtuals: the
    // vtable instantiates them even for a sequence solution, whose traits have
    // no value_of at all. The engine never calls this pair for a sequence shape.
    void before_assign(int entity_index) override {
        if constexpr (Traits::shape == Shape::Assignment) {
            pending_old_unit_ = Traits::value_of(*solution_, entity_index);
        } else {
            (void)entity_index;
        }
    }
    void after_assign(int entity_index) override {
        if constexpr (Traits::shape != Shape::Assignment) {
            (void)entity_index;
            return;
        } else {
            const int new_unit = Traits::value_of(*solution_, entity_index);
            if (new_unit == pending_old_unit_) return;
            if (facts_pending_) build_fact_table();
            // A move between two units reaches the member-change globals as one
            // on_member_moved, after both touches; a lone leave or join as
            // on_member_changed, inside its touch.
            const bool moved = pending_old_unit_ >= 0 && new_unit >= 0;
            if (pending_old_unit_ >= 0) {
                // Swap-remove via the tracked position (member order carries no
                // meaning for assignment units).
                std::vector<int>& m = members_[pending_old_unit_];
                const int pos = entity_pos_[entity_index];
                const int last = m.back();
                m[pos] = last;
                entity_pos_[last] = pos;
                m.pop_back();
                entity_pos_[entity_index] = -1;
                touch_unit_member_changed(pending_old_unit_, entity_index, /*joined=*/false,
                                          /*notify_globals=*/!moved);
            }
            if (new_unit >= 0) {
                entity_pos_[entity_index] = static_cast<int>(members_[new_unit].size());
                members_[new_unit].push_back(entity_index);
                touch_unit_member_changed(new_unit, entity_index, /*joined=*/true,
                                          /*notify_globals=*/!moved);
            }
            if (moved) {
                for (GlobalConstraint<Solution>* global : member_change_globals_) {
                    global->on_member_moved(*solution_, entity_index, pending_old_unit_,
                                            members_[pending_old_unit_], new_unit,
                                            members_[new_unit]);
                }
            }
        }
    }

    // The medium and soft contributions as the reset left them. A level whose
    // contributions are all whole numbers, below 2^53 in all, adds up exactly
    // and counts as 0.
    double soft_magnitude() const override {
        double medium = 0.0, soft = 0.0;
        bool medium_whole = true, soft_whole = true;
        const auto count = [&](Level level, double contribution) {
            if (level == Level::Hard) return;
            const bool is_medium = kMediumFold.has_medium() && level == Level::Medium;
            (is_medium ? medium : soft) += std::fabs(contribution);
            (is_medium ? medium_whole : soft_whole) &= std::floor(contribution) == contribution;
        };
        const std::size_t constraints = unit_constraints_.size();
        for (std::size_t c = 0; c < constraints; ++c) {
            const Level level = unit_knobs(c).level;
            for (std::size_t idx = c; idx < cache_soft_.size(); idx += constraints)
                count(level, cache_soft_[idx]);
        }
        for (const GlobalScoreEntry& entry : global_score_) {
            if (entry.idle) continue;
            const Level level = entry.is_hard     ? Level::Hard
                                : entry.is_medium ? Level::Medium
                                                  : Level::Soft;
            if (level != Level::Hard)
                count(level, global_contribution(entry, entry.constraint->cost()));
        }
        if (soft_whole && soft < kExactDoubleLimit) soft = 0.0;
        if ((medium_whole && medium < kExactDoubleLimit) ||
            kMediumFold.kind != MediumFold::Kind::IntoSoft)
            return soft;
        return soft + medium * kMediumFold.unit;
    }

    // The unit the entity leaves and the one it joins, each priced by the
    // deltas a real change would fold, and every global by its own preview.
    bool preview_change(int entity_index, int value, Score& out) override {
        if constexpr (Traits::shape != Shape::Assignment) {
            (void)entity_index, (void)value, (void)out;
            return false;
        } else {
            if (!this->previews_changes() || changes_previewed_for_ != global_constraints_.size())
                return false;
            if (facts_pending_) build_fact_table();
            const int from = Traits::value_of(*solution_, entity_index);
            if (from == value) {
                out = score();
                return true;
            }
            const PreviewPass pass(shared_context_list_, ++preview_pass_);
            Totals totals{hard_units_, medium_units_, soft_units_};
            if (!unit_constraints_.empty()) {
                if (from >= 0) preview_member_change(from, entity_index, /*joined=*/false, totals);
                if (value >= 0) preview_member_change(value, entity_index, /*joined=*/true, totals);
            }
            const EntityMove move{entity_index, from, value};
            preview_globals(&move, 1, totals, [&](const GlobalConstraint<Solution>& global) {
                return global.change_preview_cost(*solution_, entity_index, from, value);
            });
            out = fold_score(totals.hard, totals.medium, totals.soft);
            return true;
        }
    }

    // Every touched unit priced once, whatever the number of its members that
    // come and go, and every global once.
    bool preview_batch(const EntityChange* changes, int count, Score& out) override {
        if constexpr (Traits::shape != Shape::Assignment) {
            (void)changes, (void)count, (void)out;
            return false;
        } else {
            if (!this->previews_batches() || changes_previewed_for_ != global_constraints_.size())
                return false;
            if (facts_pending_) build_fact_table();
            const PreviewPass pass(shared_context_list_, ++preview_pass_);
            Totals totals{hard_units_, medium_units_, soft_units_};
            if (count == 2 && preview_swap(changes, totals)) {
                out = fold_score(totals.hard, totals.medium, totals.soft);
                return true;
            }
            const bool globals = !global_score_.empty();  // only they read batch_moves_
            batch_moves_.clear();
            batch_unit_count_ = 0;
            for (int i = 0; i < count; ++i) {
                const int entity = changes[i].entity;
                const int from = Traits::value_of(*solution_, entity);
                const int to = changes[i].value;
                if (from == to) continue;
                if (globals) batch_moves_.push_back({entity, from, to});
                if (from >= 0) batch_unit(from).left.push_back(entity);
                if (to >= 0) batch_unit(to).joined.push_back(entity);
            }
            for (int i = 0; i < batch_unit_count_; ++i) {
                PreviewedBatchUnit& touched = batch_units_[i];
                preview_unit_batch(touched.unit,
                                   {touched.left.data(), static_cast<int>(touched.left.size()),
                                    touched.joined.data(), static_cast<int>(touched.joined.size())},
                                   totals);
                batch_slot_[touched.unit] = -1;
            }
            preview_batch_globals(batch_moves_.data(), static_cast<int>(batch_moves_.size()),
                                  totals);
            out = fold_score(totals.hard, totals.medium, totals.soft);
            return true;
        }
    }

    void begin_batch() override { ++batch_depth_; }

    void begin_trial() override {
        // Assignment shape: always, so that a rejected move puts the saved
        // cells back and evaluates no unit constraint a second time. Sequence
        // shape: only when a constraint is re-costed in full; the others
        // restore themselves through the inverse list notifications, and a
        // snapshot beside them would only duplicate that work.
        if (Traits::shape != Shape::Assignment && !has_full_recost_) return;
        if (facts_pending_) build_fact_table();
        trial_active_ = true;
        rollback_active_ = false;
        saved_unit_list_.clear();
        saved_hard_units_total_ = hard_units_;
        saved_medium_units_total_ = medium_units_;
        saved_soft_units_total_ = soft_units_;
    }

    void begin_rollback() override {
        if (trial_active_) rollback_active_ = true;
    }

    void end_trial(bool accepted) override {
        if (!trial_active_) return;
        if (!accepted) {
            for (int unit : saved_unit_list_) {
                const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
                const UnitDispatchEntry* const end = dispatch_live_end(unit);
                for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
                    const std::size_t idx = base + entry->c;
                    cache_raw_[idx] = saved_raw_[idx];
                    cache_hard_[idx] = saved_hard_[idx];
                    cache_soft_[idx] = saved_soft_[idx];
                }
                unit_hard_[unit] = saved_unit_hard_[unit];
            }
            hard_units_ = saved_hard_units_total_;
            medium_units_ = saved_medium_units_total_;
            soft_units_ = saved_soft_units_total_;
            for (int unit : saved_unit_list_) set_penalized(unit, unit_hard_[unit].positive());
        }
        for (int unit : saved_unit_list_) saved_units_[unit] = 0;
        saved_unit_list_.clear();
        trial_active_ = false;
        rollback_active_ = false;
    }

    void end_batch() override {
        if (batch_depth_ <= 0 || --batch_depth_ != 0) return;
        for (int unit : dirty_unit_list_) {
            const std::vector<int>& members = members_[unit];
            if (!rollback_active_) {
                if (has_full_recost_) {
                    const std::size_t base =
                            static_cast<std::size_t>(unit) * unit_constraints_.size();
                    const UnitDispatchEntry* const end = dispatch_live_end(unit);
                    begin_share_pass();
                    for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end;
                         ++entry) {
                        if (!is_full_recost(entry->kind)) continue;
                        save_unit_for_trial(unit);
                        apply_raw(unit, *entry, base + entry->c, raw_cost(*entry, unit, members));
                    }
                }
                set_penalized(unit, unit_hard_[unit].positive());
            }
            for (GlobalConstraint<Solution>* global : unit_change_globals_) {
                global->on_unit_changed(*solution_, unit, members);
            }
            dirty_units_[unit] = 0;
        }
        dirty_unit_list_.clear();
    }

    // sequence: the touched list is re-read and re-costed whole (O(list size)).
    void before_list_edit(int /*list_index*/) override {}
    void after_list_edit(int list_index) override {
        moved_since_reset_ = true;
        reload_list_members(list_index);
        for (SharedConstraintContext* context : shared_context_list_) {
            context->on_list_changed(list_index);
        }
        touch_unit(list_index);
    }

    Score score() override {
        assert(!rollback_active_);  // the totals are put back by end_trial()
        const Totals totals = totals_with_globals();
        return fold_score(totals.hard, totals.medium, totals.soft);
    }

    // The three accumulators as score levels (penalties negative), BEFORE the
    // medium fold: what score() folds into its Score. The
    // domain's 3-level Score adapter reads this instead of decoding the fold.
    // The hard level saturates at +-INT64_MAX like score()'s.
    struct LevelScores {
        long long hard;
        double medium;
        double soft;
    };
    LevelScores level_scores() const {
        const Totals totals = totals_with_globals();
        check_soft_total(totals.medium);
        check_soft_total(totals.soft);
        return {-totals.hard.saturated(), totals.medium == 0.0 ? 0.0 : -totals.medium,
                totals.soft == 0.0 ? 0.0 : -totals.soft};
    }

    // Previews answer on a sequence domain whenever every global constraint can
    // preview (see GlobalConstraint::supports_preview) and the working
    // solution is set.
    bool has_previews() const override { return previews_served(); }

    // Alike lists score alike unless a constraint at a non-zero weight tells them apart, as
    // sampled at the last reset (false before the first).
    bool alike_lists_score_alike() const override { return alike_lists_score_alike_; }

    // --- sequence shape: move previews -----------------------------------------
    // Generic, for every assembly: the move's candidate list contents are
    // described as pieces of the current lists (see ListPiece) and every unit
    // constraint is asked what it would cost on them, exactly as
    // after_list_edit() would after the move, so the preview equals the
    // applied score by construction. A constraint with the piecewise contract
    // answers from its prefix sums in O(pieces); any other has the candidate
    // list written into a scratch vector and is asked cost() on it, O(list)
    // — for a cost() that keeps its contract and derives everything from
    // (solution facts, unit, members); one that read a derived values would
    // see the pre-move derived values here, which ScoreChecks::Full reports. Either way a
    // preview is cheaper than the apply/score/undo cycle it replaces (no list
    // mutations, no second re-cost on undo, no derived-state refreshes) and, more
    // importantly, lets the preview-only strategies (iterated local search)
    // run on an assembly at all. Global constraints take part through their
    // preview contract; an assembly with a global that lacks it declines
    // every preview (see GlobalConstraint::supports_preview).
    bool preview_segment_move(int from_list, int start, int len, int to_list, int insert_at,
                              Score& out) override {
        if (!previews_served() || len <= 0) return false;
        const int from_size = static_cast<int>(members_[from_list].size());
        const ListPiece segment{from_list, start, start + len, false};
        PreviewRun runs[2];
        runs[0].unit = from_list;
        runs[0].add({from_list, 0, start, false});
        runs[0].add({from_list, start + len, from_size, false});
        if (from_list == to_list) {
            runs[0].insert_at(insert_at, segment);
            out = preview_score(runs, 1);
            return true;
        }
        const int to_size = static_cast<int>(members_[to_list].size());
        runs[1].unit = to_list;
        runs[1].add({to_list, 0, insert_at, false});
        runs[1].add(segment);
        runs[1].add({to_list, insert_at, to_size, false});
        out = preview_score(runs, 2);
        return true;
    }
    bool preview_swap(int l1, int p1, int l2, int p2, Score& out) override {
        if (!previews_served()) return false;
        PreviewRun runs[2];
        if (l1 == l2) {
            if (p1 == p2) {  // a no-op: the current score, exactly
                out = score();
                return true;
            }
            const int a = std::min(p1, p2), b = std::max(p1, p2);
            const int size = static_cast<int>(members_[l1].size());
            runs[0].unit = l1;
            runs[0].add({l1, 0, a, false});
            runs[0].add({l1, b, b + 1, false});
            runs[0].add({l1, a + 1, b, false});
            runs[0].add({l1, a, a + 1, false});
            runs[0].add({l1, b + 1, size, false});
            out = preview_score(runs, 1);
            return true;
        }
        const int size1 = static_cast<int>(members_[l1].size());
        const int size2 = static_cast<int>(members_[l2].size());
        runs[0].unit = l1;
        runs[0].add({l1, 0, p1, false});
        runs[0].add({l2, p2, p2 + 1, false});
        runs[0].add({l1, p1 + 1, size1, false});
        runs[1].unit = l2;
        runs[1].add({l2, 0, p2, false});
        runs[1].add({l1, p1, p1 + 1, false});
        runs[1].add({l2, p2 + 1, size2, false});
        out = preview_score(runs, 2);
        return true;
    }
    bool preview_reverse(int list, int first, int last, Score& out) override {
        if (!previews_served()) return false;
        const int size = static_cast<int>(members_[list].size());
        PreviewRun run;
        run.unit = list;
        run.add({list, 0, first, false});
        run.add({list, first, last + 1, true});
        run.add({list, last + 1, size, false});
        out = preview_score(&run, 1);
        return true;
    }
    bool preview_tail_swap(int l1, int c1, int l2, int c2, Score& out) override {
        if (!previews_served() || l1 == l2) return false;
        const int size1 = static_cast<int>(members_[l1].size());
        const int size2 = static_cast<int>(members_[l2].size());
        PreviewRun runs[2];
        runs[0].unit = l1;
        runs[0].add({l1, 0, c1, false});
        runs[0].add({l2, c2, size2, false});
        runs[1].unit = l2;
        runs[1].add({l2, 0, c2, false});
        runs[1].add({l1, c1, size1, false});
        out = preview_score(runs, 2);
        return true;
    }
    bool preview_exchange(int l1, int p1, int len1, int l2, int p2, int len2, Score& out) override {
        if (!previews_served() || l1 == l2) return false;
        const int size1 = static_cast<int>(members_[l1].size());
        const int size2 = static_cast<int>(members_[l2].size());
        PreviewRun runs[2];
        runs[0].unit = l1;
        runs[0].add({l1, 0, p1, false});
        runs[0].add({l2, p2, p2 + len2, false});
        runs[0].add({l1, p1 + len1, size1, false});
        runs[1].unit = l2;
        runs[1].add({l2, 0, p2, false});
        runs[1].add({l1, p1, p1 + len1, false});
        runs[1].add({l2, p2 + len2, size2, false});
        out = preview_score(runs, 2);
        return true;
    }
    bool preview_insert(int list, int pos, int element, Score& out) override {
        if (!previews_served()) return false;
        const int size = static_cast<int>(members_[list].size());
        PreviewRun run;
        run.unit = list;
        run.add({list, 0, pos, false});
        run.add({-1, element, element + 1, false});
        run.add({list, pos, size, false});
        out = preview_score(&run, 1);
        return true;
    }

    // The most (entity, unit) pairs the table of member facts may have; above
    // it those constraints go by their deltas. 0 turns the table off. Read at
    // the next reset.
    void set_max_fact_cells(std::size_t cells) { max_fact_cells_ = cells; }

    // Weighted total per constraint, for score explanation ("which constraint
    // costs how much"). Sums the existing cache; a constraint in the fact table
    // keeps none during a solve, so after a move it is re-costed on every unit.
    // Like score()
    // and constraint_costs(), it uses the knobs sampled at the last reset
    // (SampledKnobs): an edit to a component after the reset takes effect,
    // and is checked (validate_level), at the next one.
    std::vector<ConstraintTotal> constraint_totals() const {
        std::vector<ConstraintTotal> totals;
        const std::size_t C = unit_constraints_.size();
        for (std::size_t c = 0; c < C; ++c) {
            const Level level = unit_knobs(c).level;
            double sum = 0.0;
            if (cells_are_stale(c)) {  // plain: weight * raw, summed over the units
                for (const double raw : current_unit_costs(c)) sum += unit_knobs(c).weight * raw;
                totals.push_back({unit_constraints_[c]->name, sum, level == Level::Hard, level,
                                  unit_constraints_[c]->label});
                continue;
            }
            for (int u = 0; u < unit_count_; ++u) {
                const std::size_t idx = static_cast<std::size_t>(u) * C + c;
                // Medium cells live in cache_soft_ (one level per constraint).
                sum += level == Level::Hard ? static_cast<double>(cache_hard_[idx])
                                            : cache_soft_[idx];
            }
            totals.push_back({unit_constraints_[c]->name, sum, level == Level::Hard, level,
                              unit_constraints_[c]->label});
        }
        for (std::size_t g = 0; g < global_constraints_.size(); ++g) {
            const GlobalConstraint<Solution>& global = *global_constraints_[g];
            const SampledKnobs knobs = global_knobs(g);
            // At weight 0 the total is 0 whatever cost() says, and an idle
            // global's cost() is not current: not asked.
            totals.push_back({global.name,
                              knobs.weight == 0.0
                                      ? 0.0
                                      : weighted_cost(knobs.weight, global.cost(), knobs.exponent,
                                                      knobs.offset, knobs.clip),
                              knobs.level == Level::Hard, knobs.level, global.label});
        }
        return totals;
    }

    // RAW per-unit costs per constraint — what cost() returned, before the
    // weight, the exponent and the hard rounding. constraint_totals() reports
    // the weighted result; this reports the input to it.
    //
    // It is what lets a caller re-price an assembly WITHOUT re-scoring: the
    // weight/level/exponent arithmetic is a pure function of these numbers
    // (see the Python packages' `score()`), so one scoring pass answers every
    // "what would this cost at weight 10 / as a soft term" question. The raw
    // cost has no weight baked in, so it stays valid as the metadata changes.
    //
    // Per-unit rather than summed because the exponent shapes each unit's cost
    // BEFORE the weight (see apply_raw): a different exponent cannot be
    // recovered from a total. Global constraints own no unit, so they report
    // their single cost() as a one-element list.
    //
    // `units` names the units a SCOPED unit constraint evaluates
    // (scoped_units() != nullptr: the in-range indices, ascending, each once);
    // the other cells of unit_costs are 0 and never evaluated. The literal
    // offset formula (clip = false) charges every EVALUATED unit, a raw 0
    // included, so a re-pricing caller needs that set: `scoped` is false and
    // `units` empty for a constraint that evaluates every unit (and for every
    // global).
    //
    // weight, exponent, level, offset and clip are the knobs the score uses,
    // sampled at the last reset (SampledKnobs), as constraint_totals() reports
    // them. `signed_cost` is raw_cost_can_be_negative() on the working solution's
    // data (false before the first reset): the Python mirror refuses such an
    // entry on a level that counts toward the hard score, as the objective
    // does at reset.
    //
    // A unit constraint at weight 0 and a global that is idle at weight 0 are
    // left out of the moves, so after a move their cells and aggregates are
    // those of the last reset; and a member of a group with integral deltas
    // on the direct hard fold (kGroupedHardInt) keeps its hard cell current
    // but not its raw one; a constraint in the fact table keeps neither. Their
    // raw costs are computed here instead, on the
    // current members: cost() per evaluated unit, and a reset() of the global
    // (its own aggregates only, which is why a const report may do it). So
    // the report describes the current solution for every constraint. Right
    // after a reset nothing is recomputed; after a move every report
    // computes them again. Because of that reset this is not a call for
    // another thread to make while a solve runs on this objective.
    struct ConstraintCosts {
        std::string name;
        double weight;  // the weight in effect (sampled at the last reset)
        double exponent;
        bool is_hard;  // level == Level::Hard
        bool is_global;
        std::vector<double> unit_costs;
        Level level;  // the level in effect (sampled at the last reset)
        bool reward;
        bool level_flippable;
        std::string label;  // ConstraintMetadata::label (empty = none)
        // What weight=None / level=None mean for this component
        // (ConstraintMetadata::default_weight / default_level): equal to
        // weight / level unless the assembly re-stated them.
        double default_weight;
        Level default_level;
        double offset = 0.0;  // the offset / clip in effect (sampled at the last reset)
        bool clip = true;
        bool scoped = false;
        std::vector<int> units;
        bool signed_cost = false;
    };
    std::vector<ConstraintCosts> constraint_costs() const {
        std::vector<ConstraintCosts> out;
        const std::size_t C = unit_constraints_.size();
        out.reserve(C + global_constraints_.size());
        for (std::size_t c = 0; c < C; ++c) {
            const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
            const SampledKnobs knobs = unit_knobs(c);
            std::vector<double> costs;
            // c < unit_knobs_.size(): sampled at the last reset, so the cells
            // below exist (a constraint added since has none yet).
            if (cells_are_stale(c) ||
                (moved_since_reset_ && solution_ != nullptr && c < unit_knobs_.size() &&
                 (knobs.weight == 0.0 || (grouped_delta_[c] && direct_grouped_hard_delta_[c])))) {
                costs = current_unit_costs(c);
            } else {
                costs.reserve(static_cast<std::size_t>(unit_count_));
                for (int u = 0; u < unit_count_; ++u) {
                    costs.push_back(cache_raw_[static_cast<std::size_t>(u) * C + c]);
                }
            }
            ConstraintCosts entry{constraint.name,
                                  knobs.weight,
                                  knobs.exponent,
                                  knobs.level == Level::Hard,
                                  false,
                                  std::move(costs),
                                  knobs.level,
                                  constraint.reward,
                                  constraint.level_flippable,
                                  constraint.label,
                                  constraint.default_weight,
                                  constraint.default_level,
                                  knobs.offset,
                                  knobs.clip,
                                  false,
                                  {}};
            entry.signed_cost =
                    solution_ != nullptr && constraint.raw_cost_can_be_negative(*solution_);
            if (const std::vector<int>* scope = constraint.reported_units()) {
                entry.scoped = true;
                for (int u : *scope) {
                    if (u >= 0 && u < unit_count_) entry.units.push_back(u);
                }
                std::sort(entry.units.begin(), entry.units.end());
                entry.units.erase(std::unique(entry.units.begin(), entry.units.end()),
                                  entry.units.end());
            }
            out.push_back(std::move(entry));
        }
        for (std::size_t g = 0; g < global_constraints_.size(); ++g) {
            const GlobalConstraint<Solution>& global = *global_constraints_[g];
            const SampledKnobs knobs = global_knobs(g);
            if (moved_since_reset_ && solution_ != nullptr && g < global_score_.size() &&
                global_score_[g].constraint == &global && global_score_[g].idle) {
                global_constraints_[g]->reset(*solution_, members_);
            }
            ConstraintCosts entry{global.name,
                                  knobs.weight,
                                  knobs.exponent,
                                  knobs.level == Level::Hard,
                                  true,
                                  {global.cost()},
                                  knobs.level,
                                  global.reward,
                                  global.level_flippable,
                                  global.label,
                                  global.default_weight,
                                  global.default_level,
                                  knobs.offset,
                                  knobs.clip,
                                  false,
                                  {}};
            entry.signed_cost = solution_ != nullptr && global.raw_cost_can_be_negative(*solution_);
            out.push_back(std::move(entry));
        }
        return out;
    }

    const std::vector<std::vector<int>>& members_per_unit() const { return members_; }
    std::size_t delta_group_count() const { return delta_groups_.size(); }

    // Read-only view of the assembly, so a domain can inspect it (e.g. for
    // score explanation or configuration dumps).
    const std::vector<std::unique_ptr<UnitConstraint<Solution>>>& unit_constraint_list() const {
        return unit_constraints_;
    }
    const std::vector<std::unique_ptr<GlobalConstraint<Solution>>>& global_constraint_list() const {
        return global_constraints_;
    }

    // The shared context its key (Context::kKey) names, as the components
    // added so far bound it, or nullptr when none asked for it. For a domain
    // that reads what the context keeps, such as a selection bias of the
    // search; it lives as long as this objective and follows every change.
    template <typename Context>
    Context* shared_context() const {
        const auto it = shared_contexts_.find(Context::kKey);
        return it == shared_contexts_.end() ? nullptr : dynamic_cast<Context*>(it->second.get());
    }

    // Units whose weighted hard cost is currently > 0, as an unordered list,
    // for violation-guided move selection. O(1) maintenance per touched unit.
    const std::vector<int>& penalized_units() const { return penalized_; }

    // One entry of members_per_unit(): who is on a unit now, the entities on a value (in no order),
    // the elements of a list (in order). For a move that asks between two steps, such as a Kempe
    // chain's relation; valid until the solution changes.
    const std::vector<int>& members_of(int unit) const {
        return members_[static_cast<std::size_t>(unit)];
    }

    // Whether a hard constraint is violated somewhere violating_entity() can
    // draw from: a place a constraint names, or a penalized unit.
    bool names_violations() const {
        if (!penalized_.empty()) return true;
        return std::any_of(
                violation_sources_.begin(), violation_sources_.end(),
                [](const ViolationSource* source) { return source->violation_count() > 0; });
    }
    // An entity behind a hard violation, for violation-guided move selection:
    // of one place drawn among those the hard constraints name
    // (UnitConstraint / GlobalConstraint::violation_source), or while they
    // name none, a member of a penalized unit. -1 when there is none.
    int violating_entity(std::mt19937_64& rng) const {
        std::size_t total = 0;
        for (const ViolationSource* source : violation_sources_) total += source->violation_count();
        if (total > 0) {
            std::size_t index = rng() % total;
            for (const ViolationSource* source : violation_sources_) {
                const std::size_t count = source->violation_count();
                if (index < count) return source->violating_entity(index, rng);
                index -= count;
            }
        }
        if (penalized_.empty()) return -1;
        const std::vector<int>& members = members_[penalized_[rng() % penalized_.size()]];
        return members.empty() ? -1 : members[rng() % members.size()];
    }

private:
    // Level sanity, checked at every reset because the metadata is mutable
    // until then (ConstraintAssembly::level / offset / clip, or the setters,
    // in any order): a medium constraint needs a domain medium fold; a
    // reward can never be hard (its raw cost is <= 0, so a hard reward would
    // push the hard score above 0); the hard-0 rule (python::
    // check_literal_offset): no clip false with an offset != 0 on a level that
    // counts toward the hard score; and the sign rule (SignedCostLevelError):
    // no instance whose raw cost can be negative on this problem
    // (raw_cost_can_be_negative) on such a level. The last one reads the data, so
    // it is asked only of an instance that sits on such a level.
    template <typename Constraint>
    static void validate_level(const Constraint& constraint, const Solution& solution) {
        if (constraint.level == Level::Medium && !kMediumFold.has_medium()) {
            throw std::logic_error("Constraint '" + constraint.name +
                                   "' is medium-level, but this domain declares no medium fold "
                                   "(specialize optimaru::MediumFoldOf<Solution>)");
        }
        if (constraint.reward && constraint.level == Level::Hard) {
            throw std::logic_error("Constraint '" + constraint.name +
                                   "' is a reward and cannot be hard");
        }
        if (!constraint.clip && constraint.offset != 0.0 &&
            kMediumFold.counts_toward_hard(constraint.level)) {
            throw std::logic_error("Constraint '" + constraint.name +
                                   "' cannot use clip=false with a non-zero offset on a level that "
                                   "counts toward the hard score (hard 0 must mean no violation)");
        }
        if (!constraint.reward && kMediumFold.counts_toward_hard(constraint.level) &&
            constraint.raw_cost_can_be_negative(solution)) {
            throw SignedCostLevelError(constraint.name, constraint.level);
        }
    }
    void validate_levels(const Solution& solution) const {
        for (const auto& constraint : unit_constraints_) validate_level(*constraint, solution);
        for (const auto& constraint : global_constraints_) validate_level(*constraint, solution);
    }

    // Folds one weighted contribution into the right accumulator (positive =
    // penalty). Hard rounds per contribution; medium rounds too when the fold
    // lands it in the hard level. Both check the range rule of levels.hpp.
    template <typename Entry>
    static void accumulate(const Entry& entry, double value, HardTotal& hard, double& medium,
                           double& soft) {
        const std::string& name = entry.constraint->name;
        if (entry.is_hard) {
            hard.add(round_hard_contribution(value, name));
        } else if (kMediumFold.has_medium() && entry.is_medium) {
            medium += medium_contribution(value, name);
        } else {
            soft += checked_soft_contribution(value, name);
        }
    }

    // One medium contribution: rounded like a hard one when the fold lands
    // medium in the hard level, range-checked like a soft one otherwise.
    static double medium_contribution(double value, const std::string& name) {
        return kMediumFold.rounds_medium()
                       ? static_cast<double>(round_hard_contribution(value, name))
                       : checked_soft_contribution(value, name);
    }

    // The unit totals plus every global's contribution, per level, as
    // penalties (positive = worse) and before the medium fold.
    struct Totals {
        HardTotal hard;
        double medium;
        double soft;
    };
    Totals totals_with_globals() const {
        if (sources_.empty()) return ordered_totals();
        Totals totals{hard_units_, medium_units_, soft_units_};
        std::int64_t magnitude = 0;
        const bool exact = source_totals(totals, magnitude);
        if (unsourced_.empty()) return totals;
        // Globals without a source next to the sources: asked for their
        // cost() as usual. When the sources' soft sum was exact and every
        // other soft contribution is whole too, with all the magnitudes
        // below 2^53, the registration-order sum is that same integer, so
        // the others are added after the sources. Otherwise, or with a
        // medium level, every global is summed in registration order.
        if (exact && !mixed_medium_) {
            HardTotal hard;
            double soft = 0.0;
            double size = std::fabs(totals.soft) + static_cast<double>(magnitude);
            bool whole = true;
            for (const GlobalScoreEntry* entry : unsourced_) {
                const double value = global_contribution(*entry, entry->constraint->cost());
                const std::string& name = entry->constraint->name;
                if (entry->is_hard) {
                    hard.add(round_hard_contribution(value, name));
                } else {
                    const double contribution = checked_soft_contribution(value, name);
                    whole = whole && std::floor(contribution) == contribution;
                    size += std::fabs(contribution);
                    soft += contribution;
                }
            }
            if (whole && size < kExactDoubleLimit) {
                totals.soft += soft;
                totals.hard.add(hard);
                return totals;
            }
        }
        return ordered_totals();
    }

    // Every global in registration order, each asked for its cost().
    Totals ordered_totals() const {
        Totals totals{hard_units_, medium_units_, soft_units_};
        for (const GlobalScoreEntry& entry : global_score_) {
            // An idle global's aggregates are not current: not asked. Any
            // other global at weight 0 is asked as it always was (its
            // contribution is an exact 0): only one that declares itself
            // idle is treated differently from before.
            if (entry.idle) continue;
            accumulate(entry, global_contribution(entry, entry.constraint->cost()), totals.hard,
                       totals.medium, totals.soft);
        }
        return totals;
    }

    // The sources' contributions added to `totals`, which holds the unit
    // totals. True when the soft part was summed exactly, as an integer with
    // the unit total, `magnitude` then the sum of the sources' soft
    // magnitudes; false when it is the registration-order double sum.
    bool source_totals(Totals& totals, std::int64_t& magnitude) const {
#ifndef NDEBUG
        // A source must be what cost() reports, on either path below.
        for (const SourceSlot& slot : sources_) {
            assert(slot.sign * static_cast<double>(*slot.value) == slot.entry->constraint->cost());
        }
#endif
        if (!linear_terms_.empty() && linear_totals(linear_terms_, totals, magnitude)) return true;
        for (SourceSlot& slot : sources_) {
            const std::int64_t raw = slot.sign * *slot.value;
            if (raw == slot.raw && slot.fresh) continue;
            if (slot.whole_weight != 0 && slot.fresh && step_whole(slot, raw)) continue;
            refresh_source(slot, raw);
        }
        for (const double value : source_medium_) totals.medium += value;
        totals.hard.add(source_hard_);
        // Whole contributions whose magnitudes add up below 2^53, after a
        // whole unit total below that too: every partial sum of the ordered
        // loop is a whole number a double holds exactly, so that loop gives
        // exactly the integer sum, kept as the values move.
        const double units = totals.soft;
        if (source_soft_fractional_ == 0 && std::floor(units) == units &&
            std::fabs(units) + static_cast<double>(source_soft_magnitude_) < kExactDoubleLimit) {
            totals.soft = units + static_cast<double>(source_soft_whole_);
            magnitude = source_soft_magnitude_;
            return true;
        }
        for (const double value : source_soft_) totals.soft += value;
        return false;
    }

    // A soft total of finite contributions can still overflow a double.
    static void check_soft_total(double total) {
        if (!std::isfinite(total)) {
            throw std::overflow_error("the soft score is not finite (" + std::to_string(total) +
                                      "); lower the soft weights or exponents");
        }
    }

    // Accumulated penalties -> the engine score, through the domain's medium
    // fold. The hard level saturates at +-INT64_MAX (levels.hpp, rule 2).
    // Normalizes -0.0 to 0.0: a penalty-free assembly should report the
    // same "0soft" a hand-written objective does, not "-0".
    static Score fold_score(const HardTotal& hard, double medium, double soft) {
        std::int64_t penalty;
        if constexpr (kMediumFold.kind == MediumFold::Kind::IntoSoft) {
            soft += medium * kMediumFold.unit;
            penalty = hard.saturated();
        } else if constexpr (kMediumFold.kind == MediumFold::Kind::BelowHard) {
            penalty = fold_below_hard_saturating(hard, medium,
                                                 static_cast<std::int64_t>(kMediumFold.unit));
        } else {
            (void)medium;
            penalty = hard.saturated();
        }
        check_soft_total(soft);
        return {-penalty, soft == 0.0 ? 0.0 : -soft};
    }

    // Hands `constraint` the context its key names, creating it on first use.
    // Shared by both add() overloads, so a unit and a global constraint asking
    // for the same key get the very same instance.
    template <typename Constraint>
    SharedConstraintContext* bind_shared_context(Constraint& constraint) {
        const char* context_key = constraint.shared_context_key();
        if (context_key == nullptr || *context_key == '\0') return nullptr;
        auto [it, inserted] = shared_contexts_.try_emplace(context_key);
        if (inserted) it->second = constraint.create_shared_context();
        if (!it->second) {
            throw std::logic_error("Constraint shared context '" + std::string(context_key) +
                                   "' has no factory");
        }
        if (inserted) shared_context_list_.push_back(it->second.get());
        constraint.bind_shared_context(*it->second);
        return it->second.get();
    }

    // How one (unit, constraint) pair is handled on the member-change hot
    // path, decided once per reset (capability queries and metadata are
    // sampled at rebuild, like delta_capable_ always was).
    enum DispatchKind : std::uint8_t {
        kGroupedHardInt = 0,  // grouped delta, hard, integral weight: direct fold
        kGroupedApply = 1,    // grouped delta folded through apply_raw (soft/shaped)
        kVirtualDelta = 2,    // per-constraint delta_cost() call
        kFullRecost = 3,      // cost() re-run, in a batch once per touched unit at its
                              // end: no delta contract, a raw that must be exact
                              // (shaping_jumps_at_zero), or a constant-time cost()
        // The same two for an instance of a share class ("Repeats share the
        // raw cost" below): the delta or the cost is asked of one instance
        // per unit event and reused by the others.
        kSharedVirtualDelta = 4,
        kSharedFullRecost = 5,
    };
    static bool is_full_recost(std::uint8_t kind) {
        return kind == kFullRecost || kind == kSharedFullRecost;
    }
    static bool is_shared(std::uint8_t kind) { return kind >= kSharedVirtualDelta; }
    // One compiled dispatch entry: everything the hot path needs, contiguous
    // (the constraint pointer for the virtual call, the classification, and
    // the reset-sampled metadata apply_raw uses).
    struct UnitDispatchEntry {
        UnitConstraint<Solution>* constraint;
        double weight;
        double exponent;
        std::uint32_t c;  // constraint index (cache/buffer addressing)
        std::uint8_t kind;
        bool is_hard;
        bool is_medium;
        // offset != 0: the shaping reads unit_offset_[c] / unit_clip_[c]. A flag
        // in the entry's padding, so an unshifted assembly
        // keeps its 32-byte entries and its plain weighted_cost().
        bool shifted;
    };

    // The compiled entries of one unit: [dispatch_begin, dispatch_end).
    const UnitDispatchEntry* dispatch_begin(int unit) const {
        return dispatch_.data() + dispatch_start_[unit];
    }
    const UnitDispatchEntry* dispatch_end(int unit) const {
        return dispatch_.data() + dispatch_start_[unit + 1];
    }
    // The end of the entries a move visits: [dispatch_begin, dispatch_live_end)
    // are the unit's constraints with a weight, [dispatch_live_end,
    // dispatch_end) the ones at weight 0, which only a reset costs.
    const UnitDispatchEntry* dispatch_live_end(int unit) const {
        return dispatch_.data() + dispatch_live_end_[unit];
    }

    // --- Repeats share the raw cost ----------------------------------------
    // A constraint picked several times is several components that differ
    // only in their knobs (ConstraintMetadata::repeats_first), so they all
    // have the same raw cost and the same delta. compile_unit_dispatch puts
    // such instances into a share class, and within one pass over a unit's
    // dispatch entries (a member change, a re-cost, a batch end, one list of
    // a preview) the first entry of a class that needs the value asks its
    // component and the others reuse the answer: N picks cost one cost() or
    // delta_cost() call instead of N. Every instance still keeps its own
    // cells (raw, hard, soft) and its own shaping, so nothing else changes:
    // the score is bit for bit the one N independent components give.
    //
    // A pass is identified by share_pass_; share_stamp_[k] says whether class
    // k already holds this pass's value in share_value_[k].
    void begin_share_pass() const { ++share_pass_; }
    template <typename Compute>
    double shared_value(const UnitDispatchEntry& entry, Compute&& compute) const {
        const std::uint32_t k = share_class_[entry.c];
        if (share_stamp_[k] == share_pass_) return share_value_[k];
        const double value = compute();
        share_stamp_[k] = share_pass_;
        share_value_[k] = value;
        return value;
    }
    // cost() of one entry's component on a unit, through its share class.
    double raw_cost(const UnitDispatchEntry& entry, int unit,
                    const std::vector<int>& members) const {
        if (!is_shared(entry.kind)) return entry.constraint->cost(*solution_, unit, members);
        return shared_value(entry,
                            [&] { return entry.constraint->cost(*solution_, unit, members); });
    }

    // The share class of every unit constraint: the index of the earliest
    // instance it shares with (itself when it shares with none). Instance c
    // joins the class of the first earlier instance f of its name that is the
    // name's first instance or another repeat, and that the objective handles
    // the same way, so one answer serves both:
    //   - the same dispatch kind, kVirtualDelta or kFullRecost (a repeat
    //     whose shaping jumps at 0 re-costs while a plain one takes deltas,
    //     and the members of a compiled delta group are evaluated together
    //     by the group already);
    //   - the same preview path (piecewise_);
    //   - the same scope (scoped_units()), so both sit in the same units'
    //     dispatch entries.
    // Instances that match no earlier one stay on their own, as before.
    // Declaring a repeat whose first instance is a component of another type
    // is a programming error and throws (other instances of the name that
    // are neither the first nor repeats are simply not shared with). A repeat
    // of the right type built with other domain parameters is caught by
    // verify_share_classes at every reset.
    //
    // Runs after has_full_recost_ was read off the unshared kinds, and turns
    // kFullRecost into kSharedFullRecost: test a kind with is_full_recost().
    void compile_share_classes(std::vector<UnitDispatchEntry>& metas) {
        const std::size_t C = unit_constraints_.size();
        share_class_.resize(C);
        share_stamp_.assign(C, 0);
        share_value_.assign(C, 0.0);
        share_pass_ = 0;
        std::vector<std::size_t> class_size(C, 1);
        auto same_scope = [](const std::vector<int>* a, const std::vector<int>* b) {
            return (a == nullptr) == (b == nullptr) && (a == nullptr || *a == *b);
        };
        for (std::size_t c = 0; c < C; ++c) {
            share_class_[c] = static_cast<std::uint32_t>(c);
            const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
            if (!constraint.repeats_first) continue;
            bool first_seen = false;
            for (std::size_t f = 0; f < c; ++f) {
                const UnitConstraint<Solution>& earlier = *unit_constraints_[f];
                if (earlier.name != constraint.name) continue;
                const bool is_first = !first_seen;
                first_seen = true;
                if (typeid(earlier) != typeid(constraint)) {
                    if (!is_first) continue;
                    throw std::logic_error("Constraint '" + constraint.name +
                                           "' is declared a repeat of the first instance of its "
                                           "name, which is a different component");
                }
                if (!is_first && !earlier.repeats_first) continue;
                if (share_class_[f] != f) continue;  // its class's first instance was tried already
                if (metas[f].kind != metas[c].kind ||
                    (metas[c].kind != kVirtualDelta && metas[c].kind != kFullRecost) ||
                    piecewise_[f] != piecewise_[c] ||
                    !same_scope(earlier.scoped_units(), constraint.scoped_units())) {
                    continue;
                }
                share_class_[c] = static_cast<std::uint32_t>(f);
                ++class_size[f];
                break;
            }
        }
        for (std::size_t c = 0; c < C; ++c) {
            if (class_size[share_class_[c]] < 2) continue;
            metas[c].kind =
                    metas[c].kind == kVirtualDelta ? kSharedVirtualDelta : kSharedFullRecost;
        }
    }

    // The check behind the sharing, at every reset (after the units were
    // re-costed): each instance of a share class is asked its own cost() and
    // must return the raw cost its class computed, bit for bit. A component
    // declared a repeat although its parameters differ from the first
    // instance's fails here on the first solution where they matter, which
    // ScoreChecks::Full (a reset per check) turns into a check of every step.
    // A reset costs every instance once, as it did before sharing.
    void verify_share_classes() const {
        for (int unit = 0; unit < unit_count_; ++unit) {
            const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
            const UnitDispatchEntry* const end = dispatch_end(unit);
            for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
                if (!is_shared(entry->kind) || share_class_[entry->c] == entry->c) continue;
                const double own = entry->constraint->cost(*solution_, unit, members_[unit]);
                if (own != cache_raw_[base + entry->c]) {
                    char values[80];  // every digit: the two may differ in the last bit only
                    std::snprintf(values, sizeof values, "%.17g against %.17g", own,
                                  cache_raw_[base + entry->c]);
                    throw std::logic_error(
                            "Constraint '" + entry->constraint->name +
                            "' is declared a repeat of the first instance of its name "
                            "(add_repeats), but its raw cost differs from that instance's (" +
                            values + " on unit " + std::to_string(unit) +
                            "); add it with add_instances()");
                }
            }
        }
    }

    // One unit's shaped, weighted contribution (the knobs sampled at reset).
    double unit_contribution(const UnitDispatchEntry& entry, double raw) const {
        if (!entry.shifted) return weighted_cost(entry.weight, raw, entry.exponent);
        return weighted_cost(entry.weight, raw, entry.exponent, unit_offset_[entry.c],
                             unit_clip_[entry.c] != 0);
    }

    // Compiles the per-unit dispatch table: one contiguous, pre-classified
    // entry per (unit, applicable constraint), so the per-event hot path is
    // one switch on `kind` instead of per-constraint capability probes and
    // scattered metadata loads. A unit visits every "applies-to-all"
    // constraint (scoped_units()==nullptr) plus the ones explicitly scoped to
    // it. Constraints scoped to a subset of units are thereby skipped on the
    // ~all other units they can only contribute 0 to — the dominant waste
    // when many per-worker rules exist. All cost/save/restore loops iterate
    // this instead of [0,C), so scoped-out (unit,c) cells stay at their reset
    // value (0) forever, which is exactly their true cost. A unit has one
    // entry per constraint, however often the constraint's list names it (a
    // list handed in by a caller may repeat a unit): a second entry would
    // fold every delta of the unit twice. An index that is no unit has none.
    //
    // Within a unit the entries of constraints at weight 0 (and, once the fact
    // table is built, of the constraints in it) come last, behind
    // dispatch_live_end: a move (a member change, a list edit, a batch end, a
    // preview, the trial snapshot) visits only the entries before it, in the
    // order they always had. A weight-0 entry adds an exact 0 to every total
    // (weighted_cost), so leaving it out changes no score, bit for bit; its
    // raw cell then describes the last reset, and constraint_costs() costs
    // such a constraint itself once a move has passed. A full re-cost at
    // weight 0 does not count for has_full_recost_ either: no trial snapshot
    // is taken for cells no move writes. One thing a move still does for a
    // constraint at weight 0: a member of a compiled delta group is evaluated
    // with its group (the group computes all its members' deltas in one
    // pass), and only its fold is left out.
    //
    // An instance whose shaping jumps at 0 (shaping_jumps_at_zero: the threshold
    // with a negative offset) needs its raw exactly as cost() gives it: a
    // raw accumulated as cache_raw_ + sign * delta (kGroupedApply,
    // kVirtualDelta) can keep a residue of 1e-16 where it should be back at
    // 0, which the shaping charges the whole |offset|^exponent. Such an
    // instance takes kFullRecost instead, on the applies, in a batch
    // (end_batch) and through the trial snapshot (a rejected move
    // restores the saved exact cells), like a constraint without a delta
    // contract. The one exception is a member of a compiled group with
    // integral raw deltas (has_integral_raw_deltas: school timetabling's slot
    // group, employee scheduling's assignment group): integral deltas below
    // 2^53 accumulate exactly, so it keeps kGroupedApply. kGroupedHardInt
    // never meets the case (it needs offset 0). Every other combination
    // keeps its dispatch: clip=false with any offset and the threshold with
    // offset >= 0 are continuous at 0, so a residue there stays a residue.
    void compile_unit_dispatch() {
        const std::size_t C = unit_constraints_.size();
        std::vector<UnitDispatchEntry> metas(C);
        unit_offset_.assign(C, 0.0);
        unit_clip_.assign(C, 1);
        unit_knobs_.clear();
        unit_knobs_.reserve(C);
        linear_.assign(C, 0);
        has_full_recost_ = false;
        recost_blocks_previews_ = false;
        for (std::size_t c = 0; c < C; ++c) {
            const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
            UnitDispatchEntry& meta = metas[c];
            meta.constraint = unit_constraints_[c].get();
            meta.weight = constraint.weight;
            meta.exponent = constraint.exponent;
            meta.c = static_cast<std::uint32_t>(c);
            const bool exact_raw = shaping_jumps_at_zero(constraint.offset, constraint.clip);
            if (!delta_capable_[c]) {
                meta.kind = kFullRecost;
            } else if (grouped_delta_[c]) {
                meta.kind = direct_grouped_hard_delta_[c]              ? kGroupedHardInt
                            : exact_raw && !integral_grouped_delta_[c] ? kFullRecost
                                                                       : kGroupedApply;
            } else {
                meta.kind = exact_raw || constraint.cost_is_constant_time() ? kFullRecost
                                                                            : kVirtualDelta;
            }
            if (meta.kind == kFullRecost && meta.weight != 0.0) {
                has_full_recost_ = true;
                // A preview prices the change by the delta, which an exact raw
                // or a constraint without one does not offer.
                recost_blocks_previews_ |= exact_raw || !delta_capable_[c];
            }
            meta.is_hard = constraint.level == Level::Hard;
            meta.is_medium = constraint.level == Level::Medium;
            meta.shifted = constraint.offset != 0.0;
            unit_offset_[c] = constraint.offset;
            unit_clip_[c] = constraint.clip ? 1 : 0;
            unit_knobs_.push_back(live_knobs(constraint));
            // A hard contribution is rounded per unit: linear only at a whole
            // weight, and until a raw cost that is not whole is stored.
            const bool rounded = meta.is_hard || (meta.is_medium && kMediumFold.rounds_medium());
            linear_[c] = meta.exponent == 1.0 && !meta.shifted && std::isfinite(meta.weight) &&
                         (!rounded || (meta.is_hard && std::trunc(meta.weight) == meta.weight));
        }
        compile_share_classes(metas);
        std::vector<std::size_t> apply_all;
        for (std::size_t c = 0; c < C; ++c)
            if (unit_constraints_[c]->scoped_units() == nullptr) apply_all.push_back(c);
        // A scope is a set of units: listed_by[u] is the constraint that
        // listed unit u last, so a list that names a unit again adds nothing.
        std::vector<std::size_t> listed_by(static_cast<std::size_t>(unit_count_), C);
        const auto lists_first = [&](std::size_t c, int u) {
            if (u < 0 || u >= unit_count_ || listed_by[u] == c) return false;
            listed_by[u] = c;
            return true;
        };
        dispatch_start_.assign(static_cast<std::size_t>(unit_count_) + 1, 0);
        for (std::size_t c = 0; c < C; ++c) {
            const std::vector<int>* su = unit_constraints_[c]->scoped_units();
            if (su == nullptr) continue;
            for (int u : *su)
                if (lists_first(c, u)) ++dispatch_start_[u + 1];
        }
        listed_by.assign(listed_by.size(), C);  // the scopes are walked once more, to fill
        std::size_t total = 0;
        for (int u = 0; u < unit_count_; ++u) {
            total += apply_all.size() + dispatch_start_[u + 1];
            dispatch_start_[u + 1] = total;
        }
        dispatch_.resize(total);
        dispatch_live_end_.assign(static_cast<std::size_t>(unit_count_), 0);
        std::vector<std::size_t> cursor(unit_count_);
        for (int u = 0; u < unit_count_; ++u) cursor[u] = dispatch_start_[u];
        // Two passes in the same order: the constraints with a weight, then
        // the ones at weight 0.
        for (const bool live : {true, false}) {
            for (int u = 0; u < unit_count_; ++u) {
                for (std::size_t c : apply_all) {
                    if ((metas[c].weight != 0.0) == live) dispatch_[cursor[u]++] = metas[c];
                }
            }
            for (std::size_t c = 0; c < C; ++c) {
                const std::vector<int>* su = unit_constraints_[c]->scoped_units();
                if (su == nullptr || (metas[c].weight != 0.0) != live) continue;
                for (int u : *su)
                    if (lists_first(c, u)) dispatch_[cursor[u]++] = metas[c];
            }
            if (live) {
                for (int u = 0; u < unit_count_; ++u) dispatch_live_end_[u] = cursor[u];
            }
        }
        compile_preview_terms();
    }

    // --- Preview terms ------------------------------------------------------
    // Components that name a term of their shared context (UnitConstraint::
    // preview_term) are priced together in a preview: one
    // SharedConstraintContext::preview_unit() call per candidate unit instead
    // of one piecewise_cost() call per component. A unit's terms are the live
    // entries of one context (the first that has a term there), in dispatch
    // order. An instance of a share class or one without the piecewise preview
    // keeps its own path.
    struct UnitPreviewTerms {
        // The context that serves the unit (bind_preview_terms said so), or null.
        SharedConstraintContext* context = nullptr;
        // Every live entry of the unit is a plain term (none, on a unit no
        // constraint with a weight applies to): bound with its weight, so
        // preview_unit() returns the unit's contributions and the parts of
        // the part globals. Otherwise the terms are bound Raw, entry by entry.
        bool plain = false;
        bool parts = false;  // the answer carries every part global's part
        // Into preview_cells_: the cache cells of its Soft terms, in dispatch
        // order. A preview subtracts their current values, read cell by cell
        // as the applied path adds its changes, so no running total of the
        // unit can drift away from them.
        std::uint32_t soft_start = 0;
        std::uint32_t soft_count = 0;
    };
    // How a preview turns the term of one dispatch entry into its
    // contribution. Two plain cases are worked out without the general path
    // (unit_contribution and the level's rounding), with the very arithmetic
    // it comes to for them.
    enum PreviewTermKind : std::uint8_t {
        kTermGeneral = 0,
        // Hard, no exponent, no offset, a whole weight: weight * raw in
        // integers, exact while |raw| <= limit keeps it below 2^53.
        kTermWholeHard = 1,
        // Soft, no exponent, no offset: weight * raw, finite for any term.
        kTermPlainSoft = 2,
    };
    struct PreviewTermEntry {
        std::int64_t whole_weight = 0;
        std::int64_t limit = 0;
        int term = -1;          // the component's preview_term(), or -1
        std::int8_t slot = -1;  // the entry's place among its unit's terms, or -1
        std::uint8_t kind = kTermGeneral;
    };
    // A global whose preview cost follows from the candidate units' parts
    // (GlobalConstraint::preview_part_term).
    struct PartGlobal {
        std::uint32_t g = 0;  // into global_score_
        int term = -1;
        double factor = 1.0;
        const std::int64_t* parts = nullptr;
        bool linear_soft = false;  // soft, no exponent, no offset: weight * raw
    };
    static constexpr int kMaxPartGlobals = 4;

    // Classifies the dispatch entries (after every unit constraint's on_reset()).
    void compile_preview_terms() {
        preview_terms_.clear();
        preview_term_entry_.clear();
        preview_term_context_.clear();
        if constexpr (Traits::shape != Shape::Sequence) {
            return;
        }
        const std::size_t C = unit_constraints_.size();
        std::vector<int> term(C, -1);
        for (std::size_t c = 0; c < C; ++c) {
            if (unit_context_[c] == nullptr || !piecewise_[c]) continue;
            term[c] = unit_constraints_[c]->preview_term();
        }
        preview_terms_.assign(static_cast<std::size_t>(unit_count_), UnitPreviewTerms{});
        preview_term_entry_.assign(dispatch_.size(), PreviewTermEntry{});
        preview_term_context_.assign(static_cast<std::size_t>(unit_count_), nullptr);
        for (int u = 0; u < unit_count_; ++u) {
            UnitPreviewTerms& group = preview_terms_[u];
            SharedConstraintContext*& unit_context = preview_term_context_[u];
            int slots = 0;
            const std::size_t end = dispatch_live_end_[u];
            group.plain = true;
            for (std::size_t e = dispatch_start_[u]; e < end; ++e) {
                const UnitDispatchEntry& entry = dispatch_[e];
                SharedConstraintContext* context = unit_context_[entry.c];
                PreviewTermEntry& compiled = preview_term_entry_[e];
                if (term[entry.c] < 0 || is_shared(entry.kind) ||
                    (unit_context != nullptr && unit_context != context) ||
                    slots >= SharedConstraintContext::kMaxPreviewTerms - kMaxPartGlobals) {
                    group.plain = false;
                    continue;
                }
                unit_context = context;
                compiled.term = term[entry.c];
                compiled.slot = static_cast<std::int8_t>(slots++);
                const double magnitude = std::fabs(entry.weight);
                if (entry.exponent != 1.0 || entry.shifted || !std::isfinite(entry.weight)) {
                    // shaped: the general path
                } else if (entry.is_hard) {
                    // A live entry has a weight (dispatch_live_end_), so
                    // magnitude >= 1 here; the test keeps the division safe.
                    if (std::trunc(entry.weight) == entry.weight && magnitude >= 1.0 &&
                        magnitude < 0x1p31) {
                        compiled.kind = kTermWholeHard;
                        compiled.whole_weight = static_cast<std::int64_t>(entry.weight);
                        compiled.limit = ((std::int64_t{1} << 53) - 1) /
                                         static_cast<std::int64_t>(magnitude);
                    }
                } else if (!(kMediumFold.has_medium() && entry.is_medium) && magnitude < 0x1p500) {
                    compiled.kind = kTermPlainSoft;
                }
                group.plain = group.plain && compiled.kind != kTermGeneral;
            }
        }
    }

    // After every global's reset(): the globals a preview asks (the ones with
    // a weight that do not say they cost nothing on this solution), which of
    // them follow from the units' parts, and the terms each unit's shared
    // context is to answer (SharedConstraintContext::bind_preview_terms).
    void compile_preview_globals() {
        preview_globals_.clear();
        part_globals_.clear();
        preview_cells_.clear();
        preview_globals_piecewise_ = true;
        const bool sequence = !preview_terms_.empty();
        // The one context every unit with terms reads, if there is such a one:
        // only its globals can be part globals (a unit has one answer).
        SharedConstraintContext* everywhere = nullptr;
        bool one_context = sequence;
        for (int u = 0; sequence && u < unit_count_ && one_context; ++u) {
            SharedConstraintContext* context = preview_term_context_[u];
            if (context == nullptr) continue;
            one_context = everywhere == nullptr || everywhere == context;
            everywhere = context;
        }
        for (std::size_t g = 0; g < global_score_.size(); ++g) {
            const GlobalScoreEntry& entry = global_score_[g];
            if (entry.weight == 0.0) continue;
            if (entry.constraint->costs_nothing() && global_contribution(entry, 0.0) == 0.0) {
                continue;
            }
            preview_globals_.push_back(static_cast<std::uint32_t>(g));
            SharedConstraintContext* context = global_context_[g];
            const int term = context == nullptr ? -1 : entry.constraint->preview_part_term();
            const std::int64_t* parts = term < 0 ? nullptr : entry.constraint->preview_unit_parts();
            if (one_context && parts != nullptr &&
                (everywhere == nullptr || everywhere == context) &&
                part_globals_.size() < static_cast<std::size_t>(kMaxPartGlobals)) {
                everywhere = context;
                const bool linear_soft = !entry.is_hard &&
                                         !(kMediumFold.has_medium() && entry.is_medium) &&
                                         entry.exponent == 1.0 && entry.offset == 0.0;
                part_globals_.push_back({static_cast<std::uint32_t>(g), term,
                                         entry.constraint->preview_part_factor(), parts,
                                         linear_soft});
            } else {
                preview_globals_piecewise_ = preview_globals_piecewise_ && entry.piecewise;
            }
        }
        if (!sequence) return;
        std::vector<SharedConstraintContext::PreviewTerm> terms;
        for (int u = 0; u < unit_count_; ++u) {
            UnitPreviewTerms& group = preview_terms_[u];
            group.context = preview_term_context_[u];
            group.parts = false;
            group.soft_start = static_cast<std::uint32_t>(preview_cells_.size());
            group.soft_count = 0;
            terms.clear();
            const std::size_t end = dispatch_live_end_[u];
            if (group.plain) {
                for (std::size_t e = dispatch_start_[u]; e < end; ++e) {
                    const PreviewTermEntry& compiled = preview_term_entry_[e];
                    if (compiled.kind == kTermWholeHard) {
                        terms.push_back({compiled.term, SharedConstraintContext::TermUse::Hard,
                                         compiled.whole_weight, compiled.limit, 0.0});
                    } else {
                        terms.push_back({compiled.term, SharedConstraintContext::TermUse::Soft, 0,
                                         0, dispatch_[e].weight});
                        preview_cells_.push_back(dispatch_[e].c);
                        ++group.soft_count;
                    }
                }
                if (!part_globals_.empty()) {
                    if (group.context == nullptr) group.context = everywhere;
                    for (const PartGlobal& part : part_globals_) {
                        terms.push_back(
                                {part.term, SharedConstraintContext::TermUse::Raw, 0, 0, 0.0});
                    }
                    group.parts = true;
                }
            } else {
                for (std::size_t e = dispatch_start_[u]; e < end; ++e) {
                    const PreviewTermEntry& compiled = preview_term_entry_[e];
                    if (compiled.slot < 0) continue;
                    terms.push_back(
                            {compiled.term, SharedConstraintContext::TermUse::Raw, 0, 0, 0.0});
                }
            }
            if (terms.empty() || group.context == nullptr ||
                !group.context->bind_preview_terms(u, terms.data(),
                                                   static_cast<int>(terms.size()))) {
                group.context = nullptr;
                group.parts = false;
            }
        }
    }

    void collect_violation_sources() {
        violation_sources_.clear();
        const auto collect = [this](const auto& constraint) {
            if (constraint.level != Level::Hard || constraint.weight == 0.0) return;
            const ViolationSource* source = constraint.violation_source();
            if (source != nullptr && std::find(violation_sources_.begin(), violation_sources_.end(),
                                               source) == violation_sources_.end())
                violation_sources_.push_back(source);
        };
        for (const auto& constraint : unit_constraints_) collect(*constraint);
        for (const auto& constraint : global_constraints_) collect(*constraint);
    }

    void reset_delta_groups(const Solution& solution) {
        if (delta_groups_dirty_) {
            rebuild_delta_groups(solution);
            delta_groups_dirty_ = false;
            return;
        }
        refresh_direct_grouped_hard_deltas();
        for (const auto& group : delta_groups_) group->on_reset(solution);
    }

    void refresh_direct_grouped_hard_deltas() {
        std::fill(direct_grouped_hard_delta_.begin(), direct_grouped_hard_delta_.end(), 0);
        std::fill(integral_grouped_delta_.begin(), integral_grouped_delta_.end(), 0);
        for (const auto& group : delta_groups_) {
            if (!group->has_integral_raw_deltas()) continue;
            for (std::size_t index : group->indexes()) {
                const UnitConstraint<Solution>& constraint = *unit_constraints_[index];
                integral_grouped_delta_[index] = 1;
                // The direct fold adds weight * raw delta: exact only for an
                // unshaped contribution (exponent 1, no offset).
                direct_grouped_hard_delta_[index] =
                        constraint.level == Level::Hard && constraint.exponent == 1.0 &&
                        constraint.offset == 0.0 && std::isfinite(constraint.weight) &&
                        std::trunc(constraint.weight) == constraint.weight;
            }
        }
    }

    void rebuild_delta_groups(const Solution& solution) {
        delta_groups_.clear();
        grouped_delta_.assign(unit_constraints_.size(), 0);
        direct_grouped_hard_delta_.assign(unit_constraints_.size(), 0);
        integral_grouped_delta_.assign(unit_constraints_.size(), 0);
        grouped_delta_buffer_.assign(unit_constraints_.size(), 0.0);

        std::vector<std::unique_ptr<UnitConstraintDeltaGroup<Solution>>> candidates;
        std::unordered_map<std::string, std::size_t> group_by_key;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            if (!delta_capable_[c] || unit_constraints_[c]->sums_member_facts()) continue;
            const char* key = unit_constraints_[c]->delta_group_key();
            if (key == nullptr || *key == '\0') continue;
            auto [it, inserted] = group_by_key.try_emplace(key, candidates.size());
            if (inserted) {
                auto group = unit_constraints_[c]->create_delta_group();
                if (!group) {
                    throw std::logic_error("Delta group '" + std::string(key) + "' has no factory");
                }
                candidates.push_back(std::move(group));
            }
            candidates[it->second]->add(c, *unit_constraints_[c]);
        }

        for (auto& group : candidates) {
            if (group->indexes().size() < 2 || !group->is_beneficial()) continue;
            for (std::size_t index : group->indexes()) {
                if (index >= unit_constraints_.size() || grouped_delta_[index]) {
                    throw std::logic_error("Invalid or duplicate delta-group constraint index");
                }
                grouped_delta_[index] = 1;
            }
            group->on_reset(solution);
            delta_groups_.push_back(std::move(group));
        }
        refresh_direct_grouped_hard_deltas();
    }

    // The sequence shape traits calls are behind `if constexpr` so an assignment
    // solution (whose traits have no list operations) still compiles.
    int list_count_of(const Solution& solution) const {
        if constexpr (Traits::shape == Shape::Sequence) {
            return Traits::list_count(solution);
        } else {
            (void)solution;
            return 0;
        }
    }
    void reload_list_members(int list_index) {
        if constexpr (Traits::shape == Shape::Sequence) {
            const int size = Traits::list_size(*solution_, list_index);
            std::vector<int>& m = members_[list_index];
            m.resize(size);
            for (int p = 0; p < size; ++p) {
                m[p] = Traits::element_at(*solution_, list_index, p);
            }
        } else {
            (void)list_index;
        }
    }

    // Store a unit's new raw cost for one constraint (cell `idx` = unit row
    // base + entry.c) and fold the weighted, shaped (and, for hard, rounded)
    // difference into the running totals.
    // A soft cost without shaping, the common case on every move, is folded
    // here; the rest in apply_shaped_raw. Both do the same arithmetic
    // (weighted_cost at exponent 1 is weight * raw).
    void apply_raw(int unit, const UnitDispatchEntry& entry, std::size_t idx, double raw) {
        if (entry.is_hard || entry.is_medium || entry.shifted || entry.exponent != 1.0 ||
            entry.weight == 0.0) {
            apply_shaped_raw(unit, entry, idx, raw);
            return;
        }
        cache_raw_[idx] = raw;
        const double value = checked_soft_contribution(entry.weight * raw, entry.constraint->name);
        soft_units_ += value - cache_soft_[idx];
        cache_soft_[idx] = value;
    }
    void apply_shaped_raw(int unit, const UnitDispatchEntry& entry, std::size_t idx, double raw) {
        cache_raw_[idx] = raw;
        const double value = unit_contribution(entry, raw);
        const std::string& name = entry.constraint->name;
        if (entry.is_hard) {
            if (std::trunc(raw) != raw) linear_[entry.c] = 0;
            // Both cells are below 2^62 (rule 1), so their difference fits.
            const long long rounded = round_hard_contribution(value, name);
            hard_units_.add(rounded - cache_hard_[idx]);
            unit_hard_[unit].add(rounded - cache_hard_[idx]);
            cache_hard_[idx] = rounded;
        } else if (kMediumFold.has_medium() && entry.is_medium) {
            // Medium cells share cache_soft_ (a constraint has one level).
            const double medium = medium_contribution(value, name);
            medium_units_ += medium - cache_soft_[idx];
            cache_soft_[idx] = medium;
        } else {
            const double change = checked_soft_contribution(value, name) - cache_soft_[idx];
            soft_units_ += change;
            cache_soft_[idx] = value;
        }
    }

    // Re-cost one unit against its unit constraints up to `end`: dispatch_end
    // at a reset (every constraint), dispatch_live_end on a move.
    void refresh_unit(int unit, const UnitDispatchEntry* end) {
        const std::vector<int>& m = members_[unit];
        const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
        begin_share_pass();
        for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
            apply_raw(unit, *entry, base + entry->c, raw_cost(*entry, unit, m));
        }
        set_penalized(unit, unit_hard_[unit].positive());
    }
    // A list edit: re-cost the unit, then notify the globals.
    void touch_unit(int unit) {
        refresh_unit(unit, dispatch_live_end(unit));
        for (GlobalConstraint<Solution>* global : notified_globals_) {
            global->on_unit_changed(*solution_, unit, members_[unit]);
        }
    }
    // assignment move path: `entity` just joined/left `unit` (members_ already
    // updated). Delta-capable constraints adjust the cached raw cost by the
    // marginal term; the rest fall back to a full unit re-cost.
    void touch_unit_member_changed(int unit, int entity, bool joined, bool notify_globals) {
        moved_since_reset_ = true;
        if (!units_idle_) save_unit_for_trial(unit);
        for (SharedConstraintContext* context : member_change_contexts_) {
            context->on_member_changed(unit, entity, joined);
        }
        const std::vector<int>& m = members_[unit];
        if (units_idle_) {
            if (notify_globals) {
                for (GlobalConstraint<Solution>* global : member_change_globals_) {
                    global->on_member_changed(*solution_, unit, m, entity, joined);
                }
            }
            return;
        }
        if (rollback_active_) {
            // end_trial() puts the unit's cells and the totals back as they
            // were saved. The globals fold the inverse themselves, and so does
            // a group that may count the changes it is asked about; its
            // answer is not needed.
            for (UnitConstraintDeltaGroup<Solution>* group : counting_groups_) {
                group->evaluate(*solution_, unit, m, entity, grouped_delta_buffer_.data());
            }
            if (notify_globals) {
                for (GlobalConstraint<Solution>* global : member_change_globals_) {
                    global->on_member_changed(*solution_, unit, m, entity, joined);
                }
            }
            if (unit_change_globals_.empty()) return;
            if (batch_depth_ > 0) {
                mark_dirty(unit);
                return;
            }
            for (GlobalConstraint<Solution>* global : unit_change_globals_) {
                global->on_unit_changed(*solution_, unit, m);
            }
            return;
        }
        const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
        for (UnitConstraintDeltaGroup<Solution>* group : delta_group_ptrs_) {
            group->evaluate(*solution_, unit, m, entity, grouped_delta_buffer_.data());
        }
        const double* const grouped_deltas = grouped_delta_buffer_.data();
        long long* const cache_hard = cache_hard_.data();
        const double sign = joined ? 1.0 : -1.0;
        // Hard totals are integral, so folding the loop's contributions
        // through one local accumulator is exact (unlike the soft doubles,
        // which keep their original accumulation order through apply_raw).
        HardTotal hard_acc;
        const UnitDispatchEntry* const end = dispatch_live_end(unit);
        begin_share_pass();
        for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
            switch (entry->kind) {
                case kGroupedHardInt: {
                    // Grouped, hard, integral raw delta and weight: fold the
                    // weighted delta directly, no rounding/shaping needed.
                    // Branchless on purpose: a zero delta folds zeros, which
                    // beats an unpredictable data-dependent branch here.
                    // (The cell's cache_raw_ is intentionally left stale: for a
                    // grouped-hard constraint nothing reads it until the next
                    // reset rebuilds every cell from cost().) The cell stays
                    // below 2^62 (rule 1 of levels.hpp), so the cast and the
                    // two additions are defined.
                    const double weighted = entry->weight * (sign * grouped_deltas[entry->c]);
                    long long& cell = cache_hard[base + entry->c];
                    if (!(std::fabs(static_cast<double>(cell) + weighted) < kMaxHardContribution)) {
                        throw_contribution_overflow(entry->constraint->name,
                                                    static_cast<double>(cell) + weighted, true);
                    }
                    const long long score_delta = static_cast<long long>(weighted);
                    cell += score_delta;
                    hard_acc.add(score_delta);
                    break;
                }
                case kGroupedApply: {
                    // Branchless like the hard case: re-applying an unchanged
                    // raw folds an exact 0.0 into the soft total.
                    const std::size_t idx = base + entry->c;
                    apply_raw(unit, *entry, idx, cache_raw_[idx] + sign * grouped_deltas[entry->c]);
                    break;
                }
                case kVirtualDelta: {
                    const double d = entry->constraint->delta_cost(*solution_, unit, m, entity);
                    if (d == 0.0) break;
                    const std::size_t idx = base + entry->c;
                    apply_raw(unit, *entry, idx, cache_raw_[idx] + sign * d);
                    break;
                }
                case kFullRecost:
                    if (batch_depth_ == 0) {
                        apply_raw(unit, *entry, base + entry->c,
                                  entry->constraint->cost(*solution_, unit, m));
                    }
                    break;
                case kSharedVirtualDelta: {
                    const double d = shared_value(*entry, [&] {
                        return entry->constraint->delta_cost(*solution_, unit, m, entity);
                    });
                    if (d == 0.0) break;
                    const std::size_t idx = base + entry->c;
                    apply_raw(unit, *entry, idx, cache_raw_[idx] + sign * d);
                    break;
                }
                case kSharedFullRecost:
                    if (batch_depth_ == 0) {
                        apply_raw(unit, *entry, base + entry->c, raw_cost(*entry, unit, m));
                    }
                    break;
            }
        }
        if (has_facts_) {
            const Fact& fact = facts_[fact_cell(entity, unit)];
            hard_acc.add(joined ? fact.hard : -fact.hard);
            medium_units_ += sign * fact.medium;
            soft_units_ += sign * fact.soft;
        }
        if (!hard_acc.is_zero()) {
            hard_units_.add(hard_acc);
            unit_hard_[unit].add(hard_acc);
        }
        if (notify_globals) {
            for (GlobalConstraint<Solution>* global : member_change_globals_) {
                global->on_member_changed(*solution_, unit, m, entity, joined);
            }
        }
        if (batch_depth_ > 0) {
            mark_dirty(unit);
            return;
        }
        set_penalized(unit, unit_hard_[unit].positive());
        for (GlobalConstraint<Solution>* global : unit_change_globals_) {
            global->on_unit_changed(*solution_, unit, m);
        }
    }
    void mark_dirty(int unit) {
        if (dirty_units_[unit]) return;
        dirty_units_[unit] = 1;
        dirty_unit_list_.push_back(unit);
    }
    // --- The fact table ----------------------------------------------------
    // The constraints that sum one fact per member (UnitConstraint::
    // sums_member_facts), added up: per (entity, unit) the weighted hard,
    // medium and soft cost of the entity there. A move reads one row instead
    // of visiting the constraints, so their cells are those of the last reset
    // and a report costs them itself (cells_are_stale). In the table is a
    // constraint with a weight and without shaping, whose terms are whole on a
    // level that is rounded per unit; the others go by their delta as any
    // constraint does, and so do all of them on a problem of more than
    // kMaxFactCells pairs.
    //
    // Built at the first trial or preview after a reset, not by the reset: an
    // objective that scores one plan, or a few changes to it (the placement
    // analysis), goes by the deltas and never pays for a table. At the cap it
    // takes 50 MB (24 bytes a pair), and as much again while it is built.
    static constexpr std::size_t kMaxFactCells = std::size_t{1} << 21;
    struct Fact {
        long long hard = 0;
        double medium = 0.0;
        double soft = 0.0;
        bool operator==(const Fact& o) const {
            return hard == o.hard && medium == o.medium && soft == o.soft;
        }
    };
    std::size_t fact_cell(int entity, int unit) const {
        return static_cast<std::size_t>(entity) * fact_columns_ +
               static_cast<std::size_t>(fact_column_[unit]);
    }
    bool in_facts(std::size_t c) const { return c < in_facts_.size() && in_facts_[c] != 0; }
    void add_facts(int entity, int unit, bool joined, Totals& totals) const {
        const Fact& fact = facts_[fact_cell(entity, unit)];
        const double sign = joined ? 1.0 : -1.0;
        totals.hard.add(joined ? fact.hard : -fact.hard);
        totals.medium += sign * fact.medium;
        totals.soft += sign * fact.soft;
    }
    // At a reset: no table yet, and whether the first trial has one to build.
    void plan_fact_table() {
        in_facts_.assign(unit_constraints_.size(), 0);
        has_facts_ = facts_pending_ = false;
        facts_.clear();
        if (Traits::shape != Shape::Assignment || unit_count_ == 0 || entity_pos_.empty()) return;
        if (entity_pos_.size() > max_fact_cells_ / static_cast<std::size_t>(unit_count_)) return;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) facts_pending_ |= wants_facts(c);
    }
    bool wants_facts(std::size_t c) const {
        const SampledKnobs knobs = unit_knobs(c);
        return knobs.weight != 0.0 && std::isfinite(knobs.weight) && knobs.exponent == 1.0 &&
               knobs.offset == 0.0 && unit_constraints_[c]->sums_member_facts();
    }
    void build_fact_table() {
        facts_pending_ = false;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) in_facts_[c] = wants_facts(c);
        // A term that cannot be in the table takes its constraint out of it.
        while (!fill_fact_table()) {
        }
        has_facts_ = std::find(in_facts_.begin(), in_facts_.end(), 1) != in_facts_.end();
        if (!has_facts_) return;
        // The table's constraints leave the entries a move visits.
        for (int u = 0; u < unit_count_; ++u) {
            const auto begin = dispatch_.begin() + static_cast<std::ptrdiff_t>(dispatch_start_[u]);
            const auto end = dispatch_.begin() + static_cast<std::ptrdiff_t>(dispatch_live_end_[u]);
            const auto kept = std::stable_partition(
                    begin, end, [&](const UnitDispatchEntry& entry) { return !in_facts(entry.c); });
            dispatch_live_end_[u] = static_cast<std::size_t>(kept - dispatch_.begin());
        }
    }
    // Column by column. Units whose columns are equal (the beds of a room, the
    // vehicles of a kind) share one, which keeps the table small.
    bool fill_fact_table() {
        const std::size_t entities = entity_pos_.size();
        const std::size_t units = static_cast<std::size_t>(unit_count_);
        // No unit's hard total can leave the range one contribution may have.
        const double hard_limit = kMaxHardContribution / static_cast<double>(entities);
        std::vector<std::vector<char>> in_scope(unit_constraints_.size());
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            const std::vector<int>* scope = unit_constraints_[c]->scoped_units();
            if (!in_facts(c) || scope == nullptr) continue;
            in_scope[c].assign(units, 0);
            for (const int unit : *scope)
                if (unit >= 0 && unit < unit_count_) in_scope[c][unit] = 1;
        }
        const std::vector<int> nobody;
        std::vector<Fact> columns;  // the distinct ones, one after the other
        std::vector<Fact> column(entities);
        std::unordered_multimap<std::size_t, int> known;  // hash -> column
        fact_column_.assign(units, 0);
        for (int unit = 0; unit < unit_count_; ++unit) {
            std::fill(column.begin(), column.end(), Fact{});
            for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
                if (!in_facts(c) || (!in_scope[c].empty() && !in_scope[c][unit])) continue;
                const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
                const SampledKnobs knobs = unit_knobs(c);
                const bool hard = knobs.level == Level::Hard;
                const bool medium = kMediumFold.has_medium() && knobs.level == Level::Medium;
                const bool rounded = hard || (medium && kMediumFold.rounds_medium());
                for (std::size_t entity = 0; entity < entities; ++entity) {
                    const double term =
                            knobs.weight * constraint.delta_cost(*solution_, unit, nobody,
                                                                 static_cast<int>(entity));
                    if (rounded ? !(std::fabs(term) < hard_limit) || std::trunc(term) != term
                                : !std::isfinite(term)) {
                        in_facts_[c] = 0;
                        return false;
                    }
                    if (hard) {
                        long long& sum = column[entity].hard;
                        sum += static_cast<long long>(term);
                        if (!(std::fabs(static_cast<double>(sum)) < hard_limit)) {
                            in_facts_[c] = 0;
                            return false;
                        }
                    } else {
                        (medium ? column[entity].medium : column[entity].soft) += term;
                    }
                }
            }
            std::size_t hash = 0;
            for (const Fact& fact : column) {
                for (const std::size_t part :
                     {std::hash<long long>{}(fact.hard), std::hash<double>{}(fact.medium + 0.0),
                      std::hash<double>{}(fact.soft + 0.0)})  // -0.0 == 0.0
                    hash = hash * 1099511628211u + part;
            }
            int found = -1;
            const auto [first, last] = known.equal_range(hash);
            for (auto it = first; it != last && found < 0; ++it) {
                const auto start =
                        columns.begin() + static_cast<std::ptrdiff_t>(it->second * entities);
                if (std::equal(column.begin(), column.end(), start)) found = it->second;
            }
            if (found < 0) {
                found = static_cast<int>(known.size());
                known.emplace(hash, found);
                columns.insert(columns.end(), column.begin(), column.end());
            }
            fact_column_[unit] = found;
        }
        // By entity: a move reads the two columns of one row.
        fact_columns_ = known.size();
        facts_.resize(columns.size());
        for (std::size_t k = 0; k < fact_columns_; ++k) {
            for (std::size_t entity = 0; entity < entities; ++entity)
                facts_[entity * fact_columns_ + k] = columns[k * entities + entity];
        }
        return true;
    }
    // Whether the cells of `c` no longer describe the plan: it is in the fact
    // table and a move has passed.
    bool cells_are_stale(std::size_t c) const { return moved_since_reset_ && in_facts(c); }
    // The raw cost of every unit on the current members; 0 outside the scope.
    std::vector<double> current_unit_costs(std::size_t c) const {
        const UnitConstraint<Solution>& constraint = *unit_constraints_[c];
        std::vector<double> costs(static_cast<std::size_t>(unit_count_), 0.0);
        if (const std::vector<int>* scope = constraint.scoped_units()) {
            for (const int u : *scope) {
                if (u >= 0 && u < unit_count_)
                    costs[u] = constraint.cost(*solution_, u, members_[u]);
            }
        } else {
            for (int u = 0; u < unit_count_; ++u)
                costs[u] = constraint.cost(*solution_, u, members_[u]);
        }
        return costs;
    }

    // What touch_unit_member_changed would add to the totals, with nothing
    // written: the same deltas, folded with the same arithmetic.
    [[gnu::always_inline]] void preview_member_change(int unit, int entity, bool joined,
                                                      Totals& totals) {
        const std::vector<int>& m = members_[unit];
        for (UnitConstraintDeltaGroup<Solution>* group : delta_group_ptrs_) {
            group->evaluate(*solution_, unit, m, entity, grouped_delta_buffer_.data());
        }
        const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
        const double sign = joined ? 1.0 : -1.0;
        const UnitDispatchEntry* const end = dispatch_live_end(unit);
        begin_share_pass();
        for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
            const std::size_t idx = base + entry->c;
            const std::string& name = entry->constraint->name;
            if (entry->kind == kGroupedHardInt) {
                const double change = entry->weight * (sign * grouped_delta_buffer_[entry->c]);
                const double cell = static_cast<double>(cache_hard_[idx]) + change;
                if (!(std::fabs(cell) < kMaxHardContribution)) {
                    throw_contribution_overflow(name, cell, true);
                }
                totals.hard.add(static_cast<long long>(change));
                continue;
            }
            const auto delta = [&] {
                return entry->constraint->delta_cost(*solution_, unit, m, entity);
            };
            const double d = entry->kind == kGroupedApply ? grouped_delta_buffer_[entry->c]
                             : is_shared(entry->kind)     ? shared_value(*entry, delta)
                                                          : delta();
            preview_delta(*entry, idx, sign * d, totals);
        }
        if (has_facts_) add_facts(entity, unit, joined, totals);
    }
    // Adds to the totals what the cell `idx` would change by when its raw cost
    // changes by `change`. Without shaping that is weight * change, whatever
    // the cell holds (linear_), so the cell is not read. A change of 0 takes the
    // same way: whether a move changes a cost is a coin toss, and a branch on
    // it costs more than adding 0.
    [[gnu::always_inline]] void preview_delta(const UnitDispatchEntry& entry, std::size_t idx,
                                              double change, Totals& totals) {
        const double value = entry.weight * change;
        if (linear_[entry.c] && std::fabs(value) < kMaxHardContribution) {
            if (!entry.is_hard) {
                (kMediumFold.has_medium() && entry.is_medium ? totals.medium : totals.soft) +=
                        value;
                return;
            }
            if (std::trunc(change) == change) {
                totals.hard.add(static_cast<long long>(value));
                return;
            }
        }
        if (change != 0.0) preview_raw(entry, idx, cache_raw_[idx] + change, totals);
    }
    // Adds to the totals what the cell `idx` would change by at the raw cost
    // `raw`.
    [[gnu::always_inline]] void preview_raw(const UnitDispatchEntry& entry, std::size_t idx,
                                            double raw, Totals& totals) {
        const std::string& name = entry.constraint->name;
        // weighted_cost at exponent 1 is weight * raw.
        const double value = !entry.shifted && entry.exponent == 1.0
                                     ? entry.weight * raw
                                     : unit_contribution(entry, raw);
        if (entry.is_hard) {
            totals.hard.add(round_hard_contribution(value, name) - cache_hard_[idx]);
        } else if (kMediumFold.has_medium() && entry.is_medium) {
            totals.medium += medium_contribution(value, name) - cache_soft_[idx];
        } else {
            totals.soft += checked_soft_contribution(value, name) - cache_soft_[idx];
        }
    }

    // A unit a previewed batch touches, with who leaves and who joins.
    struct PreviewedBatchUnit {
        int unit = -1;
        std::vector<int> left;
        std::vector<int> joined;
    };
    PreviewedBatchUnit& batch_unit(int unit) {
        int& slot = batch_slot_[unit];
        if (slot < 0) {
            slot = batch_unit_count_++;
            if (batch_units_.size() < static_cast<std::size_t>(batch_unit_count_))
                batch_units_.emplace_back();
            batch_units_[slot].unit = unit;
            batch_units_[slot].left.clear();
            batch_units_[slot].joined.clear();
        }
        return batch_units_[slot];
    }
    void preview_batch_globals(const EntityMove* moves, int count, Totals& totals) const {
        preview_globals(moves, count, totals, [&](const GlobalConstraint<Solution>& global) {
            return global.batch_preview_cost(*solution_, moves, count);
        });
    }
    // Every global's contribution once `moves` are made; `raw_of` asks one
    // global for its previewed raw cost.
    template <typename RawOf>
    void preview_globals(const EntityMove* moves, int count, Totals& totals,
                         const RawOf& raw_of) const {
        if (!previewed_linear_.empty() && preview_linear(moves, count, totals, raw_of)) return;
        for (const GlobalScoreEntry& entry : global_score_) {
            if (entry.weight == 0.0) continue;
            accumulate(entry, global_contribution(entry, raw_of(*entry.constraint)), totals.hard,
                       totals.medium, totals.soft);
        }
    }
    // The same from previewed_linear_, in integers. False, and nothing added,
    // when that sum would not be exact (linear_totals).
    template <typename RawOf>
    bool preview_linear(const EntityMove* moves, int count, Totals& totals,
                        const RawOf& raw_of) const {
        for (SharedConstraintContext* context : previewing_contexts_)
            context->preview_moves(moves, count);
        for (const AskedPreview& asked : asked_previews_) {
            const double raw = raw_of(*asked.constraint);
            // Too large for the integer sum: every global is asked (again).
            if (!(std::fabs(raw) < 2147483648.0)) return false;
            asked_values_[asked.at] = static_cast<std::int64_t>(raw);
        }
#ifndef NDEBUG
        for (const GlobalScoreEntry& entry : global_score_) {
            assert(entry.source.previewed == nullptr ||
                   entry.source.sign * static_cast<double>(*entry.source.previewed) ==
                           raw_of(*entry.constraint));
        }
#endif
        std::int64_t magnitude = 0;
        return linear_totals(previewed_linear_, totals, magnitude);
    }
    // The batch most often asked about, two entities trading their units: the
    // two unit batches are known without sorting the changes by unit. False,
    // and nothing added, for any other pair of changes.
    bool preview_swap(const EntityChange* changes, Totals& totals) {
        const int a = changes[0].entity, b = changes[1].entity;
        const int from = Traits::value_of(*solution_, a);
        const int to = changes[0].value;
        if (from < 0 || to < 0 || from == to || changes[1].value != from ||
            Traits::value_of(*solution_, b) != to)
            return false;
        preview_unit_batch(from, {&a, 1, &b, 1}, totals);
        preview_unit_batch(to, {&b, 1, &a, 1}, totals);
        const EntityMove moves[2] = {{a, from, to}, {b, to, from}};
        preview_batch_globals(moves, 2, totals);
        return true;
    }
    void preview_unit_batch(int unit, const UnitBatch& batch, Totals& totals) {
        const std::vector<int>& m = members_[unit];
        const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
        const UnitDispatchEntry* const end = dispatch_live_end(unit);
        begin_share_pass();
        for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
            const auto delta = [&] {
                return entry->constraint->batch_delta_cost(*solution_, unit, m, batch);
            };
            const double d = is_shared(entry->kind) ? shared_value(*entry, delta) : delta();
            const std::size_t idx = base + entry->c;
            preview_delta(*entry, idx, d, totals);
        }
        if (has_facts_) {
            for (int i = 0; i < batch.left_count; ++i)
                add_facts(batch.left[i], unit, false, totals);
            for (int i = 0; i < batch.joined_count; ++i)
                add_facts(batch.joined[i], unit, true, totals);
        }
    }
    // Whether preview_change() can price a change: everything a move would ask
    // (a constraint at weight 0 is not) has a delta or a preview that holds
    // before the change. Sampled at reset, after the dispatch is compiled.
    bool changes_can_be_previewed() {
        changes_previewed_for_ = global_constraints_.size();
        if (Traits::shape != Shape::Assignment || recost_blocks_previews_) return false;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            if (unit_knobs(c).weight != 0.0 && !grouped_delta_[c] &&
                !unit_constraints_[c]->supports_change_preview()) {
                return false;
            }
        }
        for (const auto& group : delta_groups_) {
            if (!group->supports_change_preview()) return false;
        }
        for (const GlobalScoreEntry& entry : global_score_) {
            if (entry.weight != 0.0 && !entry.constraint->supports_change_preview()) return false;
        }
        return true;
    }

    // The same for preview_batch(), on top of it. A compiled delta group
    // evaluates one entity at a time, so an assembly with one declines.
    bool batches_can_be_previewed() const {
        if (!delta_groups_.empty()) return false;
        for (std::size_t c = 0; c < unit_constraints_.size(); ++c) {
            if (unit_knobs(c).weight != 0.0 && !unit_constraints_[c]->supports_batch_preview())
                return false;
        }
        for (const GlobalScoreEntry& entry : global_score_) {
            if (entry.weight != 0.0 && !entry.constraint->supports_batch_preview()) return false;
        }
        return true;
    }

    // List previews are a sequence shape feature and need every global's cooperation.
    // The preview_* bodies behind this gate are compiled for every shape, so
    // they may only use what both shapes have (members_, no list Traits calls).
    bool previews_served() const {
        if (Traits::shape != Shape::Sequence || solution_ == nullptr) return false;
        // Sampled at the last reset while no global was added since.
        if (globals_previewed_for_ == global_constraints_.size()) return globals_previewed_;
        return globals_serve_previews();
    }
    bool globals_serve_previews() const {
        for (std::size_t g = 0; g < global_constraints_.size(); ++g) {
            // A global at weight 0 is never asked (see preview_score): the
            // weight sampled at the last reset, the one the score uses.
            if (global_knobs(g).weight != 0.0 && !global_constraints_[g]->supports_preview()) {
                return false;
            }
        }
        return true;
    }

    // One previewed list: its candidate contents as pieces (empty pieces are
    // dropped as they are added). Fixed capacity keeps a preview free of heap
    // allocation: no move needs more than five pieces.
    struct PreviewRun {
        static constexpr int kCapacity = kMaxPreviewPieces;
        int unit = -1;
        int count = 0;
        ListPiece pieces[kCapacity];

        void add(const ListPiece& piece) {
            if (piece.end <= piece.begin) return;
            assert(count < kCapacity);
            pieces[count++] = piece;
        }
        // Insert `piece` so that it starts at element `index` of the run,
        // splitting the piece that position falls inside (two pieces at most).
        void insert_at(int index, const ListPiece& piece) {
            if (piece.end <= piece.begin) return;
            assert(count + 2 <= kCapacity);
            int at = 0;
            int offset = 0;
            while (at < count && offset + pieces[at].size() <= index) {
                offset += pieces[at].size();
                ++at;
            }
            if (at < count && offset < index) {
                // Split pieces[at] at `index - offset` elements in. Only
                // forward pieces are ever split (the source list's remainder
                // in preview_segment_move).
                const ListPiece whole = pieces[at];
                assert(!whole.reversed);
                const int head = index - offset;
                ListPiece first = whole, second = whole;
                first.end = whole.begin + head;
                second.begin = whole.begin + head;
                for (int i = count; i > at + 1; --i) pieces[i] = pieces[i - 1];
                pieces[at] = first;
                pieces[at + 1] = second;
                ++count;
                ++at;
            }
            for (int i = count; i > at; --i) pieces[i] = pieces[i - 1];
            pieces[at] = piece;
            ++count;
        }
    };

    // Writes a run out as a plain member list.
    void materialize(const PreviewRun& run, std::vector<int>& out) const {
        out.clear();
        for (int i = 0; i < run.count; ++i) {
            const ListPiece& piece = run.pieces[i];
            if (piece.detached()) {
                out.push_back(piece.begin);
                continue;
            }
            const std::vector<int>& source = members_[piece.list];
            if (piece.reversed) {
                for (int k = piece.end; k-- > piece.begin;) out.push_back(source[k]);
            } else {
                out.insert(out.end(), source.begin() + piece.begin, source.begin() + piece.end);
            }
        }
    }

    // The score with each run's unit holding the run's contents: the cached
    // contributions of the touched units are swapped for a fresh cost of the
    // candidate contents, per cell, with the same weight / shaping / hard
    // rounding apply_raw() uses. Piecewise constraints answer from their sums;
    // a candidate list is written out the first time a constraint needs it,
    // and only that list.
    // Opens a preview pass on every shared context (SharedConstraintContext::
    // preview_pass) and closes it on the way out.
    struct PreviewPass {
        const std::vector<SharedConstraintContext*>& contexts;
        PreviewPass(const std::vector<SharedConstraintContext*>& list, std::uint64_t pass)
            : contexts(list) {
            for (SharedConstraintContext* context : contexts) context->preview_pass = pass;
        }
        ~PreviewPass() {
            for (SharedConstraintContext* context : contexts) context->preview_pass = 0;
        }
    };

    // One plain unit of a preview (UnitPreviewTerms::plain, served by its
    // context): the contributions its context adds up for the candidate
    // contents, in place of the unit's current totals (every live entry of a
    // plain unit is one of its terms, so its totals are theirs). False when
    // the context declines the call, or the unit's hard total does not fit an
    // int64; nothing is changed then.
    bool price_plain_unit(const UnitPreviewTerms& group, const PreviewRun& run, HardTotal& hard,
                          double& soft, SharedConstraintContext::UnitPreview& answer) const {
        const HardTotal& current = unit_hard_[run.unit];
        if (!current.fits() || current.low() == std::numeric_limits<std::int64_t>::min()) {
            return false;
        }
        if (!group.context->preview_unit(run.unit, run.pieces, run.count, answer)) return false;
        hard.add(answer.hard);
        hard.add(-current.low());
        soft += answer.soft_total;
        const double* cells =
                cache_soft_.data() + static_cast<std::size_t>(run.unit) * unit_constraints_.size();
        const std::uint32_t* soft_cells = preview_cells_.data() + group.soft_start;
        for (std::uint32_t k = 0; k < group.soft_count; ++k) soft -= cells[soft_cells[k]];
        return true;
    }

    // preview_score() for the common shape of a move: every touched unit is
    // plain and every global asked follows from the units' parts or answers
    // piecewise. The same terms as the general path below (equal to it
    // within the soft tolerance, not necessarily bit for bit),
    // without its bookkeeping for the cases that cannot occur here (a
    // written-out list, a share class, a shaped term). False, with nothing
    // changed, when one does occur after all: the general path then prices
    // the move.
    bool preview_plain(const PreviewRun* runs, int count, Score& out) const {
        if (preview_terms_.empty() || !preview_globals_piecewise_) return false;
        const std::size_t part_count = part_globals_.size();
        // A pass lets the contexts keep a candidate for the components and
        // globals asked one by one; the part globals and the units' own
        // terms are asked once each and need none.
        std::optional<PreviewPass> pass;
        if (preview_globals_.size() != part_count)
            pass.emplace(shared_context_list_, ++preview_pass_);
        HardTotal hard = hard_units_;
        double medium = medium_units_;
        double soft = soft_units_;
        std::int64_t part_delta[kMaxPartGlobals] = {0, 0, 0, 0};
        SharedConstraintContext::UnitPreview answer;
        for (int i = 0; i < count; ++i) {
            const int unit = runs[i].unit;
            const UnitPreviewTerms& group = preview_terms_[unit];
            // A unit its context does not add up whole: the general path
            // (what was asked of the contexts so far is only their scratch).
            if (!group.plain || (part_count != 0 && !group.parts)) return false;
            if (group.context == nullptr) {
                if (dispatch_live_end_[unit] != dispatch_start_[unit]) return false;
                continue;
            }
            if (!price_plain_unit(group, runs[i], hard, soft, answer)) return false;
            // The parts are the unit's only Raw terms, in part_globals_ order.
            for (std::size_t k = 0; k < part_count; ++k) {
                part_delta[k] += answer.raw[k] - part_globals_[k].parts[runs[i].unit];
            }
        }
        if (!preview_globals_.empty()) {
            PreviewedUnit changes[2];
            if (preview_globals_.size() != part_count) {
                for (int i = 0; i < count; ++i) {
                    changes[i] = {runs[i].unit, nullptr, runs[i].pieces, runs[i].count};
                }
            }
            std::size_t part = 0;
            for (const std::uint32_t g : preview_globals_) {
                const GlobalScoreEntry& entry = global_score_[g];
                double raw;
                if (part < part_count && part_globals_[part].g == g) {
                    const PartGlobal& part_global = part_globals_[part];
                    raw = entry.constraint->cost() +
                          part_global.factor * static_cast<double>(part_delta[part]);
                    ++part;
                    if (part_global.linear_soft) {
                        // global_contribution() and accumulate() for a soft
                        // global without shaping: the same product, checked.
                        soft += checked_soft_contribution(entry.weight * raw,
                                                          entry.constraint->name);
                        continue;
                    }
                } else if (!entry.constraint->piecewise_preview_cost(*solution_, changes, count,
                                                                     raw)) {
                    return false;
                }
                accumulate(entry, global_contribution(entry, raw), hard, medium, soft);
            }
        }
        out = fold_score(hard, medium, soft);
        return true;
    }

    Score preview_score(const PreviewRun* runs, int count) const {
        Score plain;
        if (preview_plain(runs, count, plain)) return plain;
        const PreviewPass pass(shared_context_list_, ++preview_pass_);
        PreviewedUnit changes[2];
        auto materialize_run = [&](int i) {
            if (changes[i].members != nullptr) return;
            materialize(runs[i], preview_scratch_[i]);
            changes[i].members = &preview_scratch_[i];
        };
        auto materialize_all = [&] {
            for (int i = 0; i < count; ++i) materialize_run(i);
        };
        for (int i = 0; i < count; ++i) {
            changes[i] = {runs[i].unit, nullptr, runs[i].pieces, runs[i].count};
        }
        HardTotal hard = hard_units_;
        double medium = medium_units_;
        double soft = soft_units_;
        SharedConstraintContext::UnitPreview answer;
        for (int i = 0; i < count; ++i) {
            const int unit = changes[i].unit;
            const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
            // A constraint at weight 0 contributes nothing and is not asked.
            const UnitDispatchEntry* const end = dispatch_live_end(unit);
            // What the unit's shared context answers in one call: all of a
            // plain unit, or the raw costs of the entries that name a term.
            const PreviewTermEntry* term_entry = nullptr;
            if (!preview_terms_.empty() && preview_terms_[unit].context != nullptr) {
                const UnitPreviewTerms& group = preview_terms_[unit];
                if (group.plain) {
                    if (price_plain_unit(group, runs[i], hard, soft, answer)) continue;
                } else if (group.context->preview_unit(unit, runs[i].pieces, runs[i].count,
                                                       answer)) {
                    term_entry = preview_term_entry_.data();
                }
            }
            // The candidate raw cost of one entry: its term, its piecewise
            // answer, or cost() on the written-out list.
            auto candidate_raw = [&](const UnitDispatchEntry& entry) {
                if (term_entry != nullptr) {
                    const int slot = term_entry[&entry - dispatch_.data()].slot;
                    if (slot >= 0) return static_cast<double>(answer.raw[slot]);
                }
                double raw;
                if (!piecewise_[entry.c] ||
                    !entry.constraint->piecewise_cost(*solution_, unit, runs[i].pieces,
                                                      runs[i].count, raw)) {
                    materialize_run(i);  // this run only: the other may stay piecewise
                    raw = entry.constraint->cost(*solution_, unit, *changes[i].members);
                }
                return raw;
            };
            auto add_entry = [&](const UnitDispatchEntry& entry) {
                const std::size_t idx = base + entry.c;
                const double raw =
                        is_shared(entry.kind)
                                ? shared_value(entry, [&] { return candidate_raw(entry); })
                                : candidate_raw(entry);
                const double value = unit_contribution(entry, raw);
                const std::string& name = entry.constraint->name;
                if (entry.is_hard) {
                    hard.add(round_hard_contribution(value, name) - cache_hard_[idx]);
                } else if (kMediumFold.has_medium() && entry.is_medium) {
                    medium += medium_contribution(value, name) - cache_soft_[idx];
                } else {
                    soft += checked_soft_contribution(value, name) - cache_soft_[idx];
                }
            };
            begin_share_pass();
            const UnitDispatchEntry* entry = dispatch_begin(unit);
            if (term_entry == nullptr) {
                for (; entry != end; ++entry) add_entry(*entry);
                continue;
            }
            // In dispatch order as always: the soft total is a sum of doubles.
            for (const PreviewTermEntry* compiled = term_entry + (entry - dispatch_.data());
                 entry != end; ++entry, ++compiled) {
                if (compiled->kind != kTermGeneral) {
                    const std::int64_t raw = answer.raw[compiled->slot];
                    if (compiled->kind == kTermPlainSoft) {
                        const double value = entry->weight * static_cast<double>(raw);
                        soft += value - cache_soft_[base + entry->c];
                        continue;
                    }
                    if (raw <= compiled->limit && raw >= -compiled->limit) {
                        hard.add(compiled->whole_weight * raw - cache_hard_[base + entry->c]);
                        continue;
                    }
                }
                add_entry(*entry);
            }
        }
        for (const std::uint32_t g : preview_globals_) {
            const GlobalScoreEntry& entry = global_score_[g];
            double raw;
            if (!entry.piecewise ||
                !entry.constraint->piecewise_preview_cost(*solution_, changes, count, raw)) {
                materialize_all();
                raw = entry.constraint->preview_cost(*solution_, changes, count);
            }
            accumulate(entry, global_contribution(entry, raw), hard, medium, soft);
        }
        return fold_score(hard, medium, soft);
    }

    void set_penalized(int unit, bool on) {
        const bool is = penalized_pos_[unit] >= 0;
        if (on == is) return;
        if (on) {
            penalized_pos_[unit] = static_cast<int>(penalized_.size());
            penalized_.push_back(unit);
        } else {
            const int pos = penalized_pos_[unit];
            const int last = penalized_.back();
            penalized_[pos] = last;
            penalized_pos_[last] = pos;
            penalized_.pop_back();
            penalized_pos_[unit] = -1;
        }
    }

    // A global notified through its context (GlobalConstraint::
    // notified_through_context) needs a context that hears every change.
    void require_listening_context(std::size_t g) const {
        const SharedConstraintContext* context = global_context_[g];
        bool listens = context != nullptr;
        if constexpr (Traits::shape == Shape::Assignment) {
            listens = listens && context->hears_member_changes();
        }
        if (!listens) {
            throw std::logic_error(global_constraints_[g]->name +
                                   ": notified_through_context() needs a shared context that "
                                   "hears every change");
        }
    }

    void save_unit_for_trial(int unit) {
        if (!trial_active_ || rollback_active_ || saved_units_[unit]) return;
        saved_units_[unit] = 1;
        saved_unit_list_.push_back(unit);
        const std::size_t base = static_cast<std::size_t>(unit) * unit_constraints_.size();
        const UnitDispatchEntry* const end = dispatch_live_end(unit);
        for (const UnitDispatchEntry* entry = dispatch_begin(unit); entry != end; ++entry) {
            const std::size_t idx = base + entry->c;
            saved_raw_[idx] = cache_raw_[idx];
            saved_hard_[idx] = cache_hard_[idx];
            saved_soft_[idx] = cache_soft_[idx];
        }
        saved_unit_hard_[unit] = unit_hard_[unit];
    }

    // Score-time view of one global constraint (metadata sampled at reset).
    struct GlobalScoreEntry {
        GlobalConstraint<Solution>* constraint;
        double weight;
        double exponent;
        bool is_hard;
        bool is_medium;
        bool piecewise;  // supports_piecewise_preview(), sampled at reset
        double offset;
        bool clip;
        bool idle;  // weight 0 and idle_at_weight_zero(): not notified, cost() not asked
        // GlobalConstraint::raw_source(), sampled at reset.
        typename GlobalConstraint<Solution>::RawSource source{};
    };

    // One scoring global with a raw source (GlobalConstraint::raw_source):
    // the score reads the values in one pass over these slots. A slot keeps
    // the contribution of the value last read (rounded when hard, checked
    // otherwise) and recomputes it only when the value moved. The hard ones
    // are kept summed, exactly, in source_hard_; the soft ones too while
    // they are whole (source_soft_whole_), and otherwise added per score in
    // registration order, as accumulate() would.
    struct SourceSlot {
        const std::int64_t* value;
        std::int64_t sign;
        // Not 0: the contribution is this whole weight times the raw value,
        // exactly (no shaping; see whole_weight_of).
        std::int64_t whole_weight;
        const GlobalScoreEntry* entry;
        int level;           // 0 hard, 1 medium, 2 soft
        std::size_t at = 0;  // medium or soft: into source_medium_ or source_soft_
        bool fresh = false;
        std::int64_t raw = 0;
        std::int64_t hard = 0;
        // soft: the contribution as an exact integer, when it is one
        bool whole = false;
        std::int64_t whole_value = 0;
    };

    struct LinearTerm {
        const std::int64_t* value;
        std::int64_t factor;
    };
    // The shared context a global's key names, or nullptr.
    SharedConstraintContext* context_of(const GlobalConstraint<Solution>& global) const {
        const char* const key = global.shared_context_key();
        const auto it = key == nullptr ? shared_contexts_.end() : shared_contexts_.find(key);
        return it == shared_contexts_.end() ? nullptr : it->second.get();
    }
    // The terms of a preview (previewed_linear_): linear_terms_ with each source
    // read where its context leaves the previewed value, or, for one without,
    // where the answer of its own preview is put (asked_values_). Only when
    // the sources are linear, are all there is, and a context previews one.
    void compile_previewed_linear() {
        previewed_linear_.clear();
        previewing_contexts_.clear();
        asked_previews_.clear();
        if (Traits::shape != Shape::Assignment || linear_terms_.empty() || !unsourced_.empty())
            return;
        for (const SourceSlot& slot : sources_) {
            if (slot.entry->source.previewed == nullptr) continue;
            SharedConstraintContext* const context = context_of(*slot.entry->constraint);
            if (std::find(previewing_contexts_.begin(), previewing_contexts_.end(), context) ==
                previewing_contexts_.end())
                previewing_contexts_.push_back(context);
        }
        if (previewing_contexts_.empty()) return;
        asked_values_.assign(sources_.size(), 0);
        for (const int level : {0, 2}) {  // the order of linear_terms_
            for (const SourceSlot& slot : sources_) {
                if (slot.level != level) continue;
                const std::int64_t* value = slot.entry->source.previewed;
                std::int64_t sign = slot.sign;
                if (value == nullptr) {
                    const std::size_t at = asked_previews_.size();
                    asked_previews_.push_back({slot.entry->constraint, at});
                    value = &asked_values_[at];
                    sign = 1;  // the answer is the raw cost itself
                }
                previewed_linear_.push_back({value, sign * slot.whole_weight});
            }
        }
    }

    // Every source linear (linear_terms_): the hard and soft totals as the
    // per-slot path would give them, summed straight from the values in
    // integers, as a dedicated calculator would. With every value at most
    // 2^31 in magnitude and every weight below 2^20, each product is below 2^51
    // and is the slot's contribution exactly (round_hard_contribution keeps
    // it, a double holds it); the soft magnitudes summing below 2^53 with
    // the unit total makes every partial sum of the ordered double loop exact
    // too, so the integer sum is what that loop gives. Otherwise false, and
    // the per-slot path scores (its slots refresh what moved meanwhile).
    bool linear_totals(const std::vector<LinearTerm>& terms, Totals& totals,
                       std::int64_t& magnitude_out) const {
        const LinearTerm* const begin = terms.data();
        const LinearTerm* const middle = begin + linear_hard_count_;
        const LinearTerm* const end = begin + terms.size();
        // The sizes with the sums, in one pass: value ^ (value >> 63) is
        // |value| - 1 for a negative value, so all of them below 2^31 means
        // each |value| <= 2^31, each product is below 2^51, and fewer than
        // 2^11 of them overflow no sum. Unsigned, so that the sums of larger
        // values, thrown away below, may wrap.
        std::uint64_t bits = 0;
        const auto product_of = [&bits](const LinearTerm& term) {
            const std::int64_t value = *term.value;
            bits |= static_cast<std::uint64_t>(value ^ (value >> 63));
            return static_cast<std::uint64_t>(term.factor) * static_cast<std::uint64_t>(value);
        };
        std::uint64_t hard = 0;
        for (const LinearTerm* term = begin; term != middle; ++term) hard += product_of(*term);
        std::uint64_t soft = 0;
        std::uint64_t magnitude = 0;
        for (const LinearTerm* term = middle; term != end; ++term) {
            const std::uint64_t product = product_of(*term);
            soft += product;
            magnitude += static_cast<std::int64_t>(product) < 0 ? 0 - product : product;
        }
        if (bits >= (std::uint64_t{1} << 31)) return false;
        const double units = totals.soft;
        if (!(std::floor(units) == units &&
              std::fabs(units) + static_cast<double>(magnitude) < kExactDoubleLimit)) {
            return false;
        }
        totals.soft = units + static_cast<double>(static_cast<std::int64_t>(soft));
        totals.hard.add(static_cast<std::int64_t>(hard));
        magnitude_out = static_cast<std::int64_t>(magnitude);
        return true;
    }

    // A global's weight when its contribution is weight * raw with no shaping
    // (exponent 1, offset 0: shape_cost returns the raw cost as it is) and
    // the weight a whole number of modest size; 0 otherwise. clip need not
    // be checked: at offset 0 shape_cost ignores it.
    static std::int64_t whole_weight_of(const GlobalScoreEntry& entry) {
        const double weight = entry.weight;
        if (entry.exponent != 1.0 || entry.offset != 0.0) return 0;
        if (!(std::fabs(weight) < 2147483648.0) || std::floor(weight) != weight) return 0;
        return static_cast<std::int64_t>(weight);
    }

    // A whole-weight slot's value moved: its contribution weight * raw, in
    // integers. The double path (refresh_source) gives the same number
    // whenever the product stays below 2^53, where doubles are exact and
    // round_hard_contribution keeps it as it is; past that, or when the soft
    // slot's last contribution was not whole, false sends it there.
    bool step_whole(SourceSlot& slot, std::int64_t raw) const {
        std::int64_t contribution = 0;
        if (detail::mul_overflows(slot.whole_weight, raw, contribution) ||
            !(contribution < kExactWhole && contribution > -kExactWhole)) {
            return false;
        }
        if (slot.level == 0) {
            source_hard_.add(contribution - slot.hard);
            slot.hard = contribution;
        } else {
            if (!slot.whole) return false;
            source_soft_whole_ += contribution - slot.whole_value;
            source_soft_magnitude_ += (contribution < 0 ? -contribution : contribution) -
                                      (slot.whole_value < 0 ? -slot.whole_value : slot.whole_value);
            slot.whole_value = contribution;
            source_soft_[slot.at] = static_cast<double>(contribution);
        }
        slot.raw = raw;
        return true;
    }

    // A slot's value moved (or was never read): its new contribution.
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((noinline))
#endif
    void refresh_source(SourceSlot& slot, std::int64_t raw) const {
        const GlobalScoreEntry& entry = *slot.entry;
        const std::string& name = entry.constraint->name;
        const double value = global_contribution(entry, static_cast<double>(raw));
        if (slot.level == 0) {
            const std::int64_t hard = round_hard_contribution(value, name);
            source_hard_.subtract(slot.hard);
            source_hard_.add(hard);
            slot.hard = hard;
        } else if (slot.level == 1) {
            source_medium_[slot.at] = medium_contribution(value, name);
        } else {
            const double soft = checked_soft_contribution(value, name);
            source_soft_[slot.at] = soft;
            // The exact sum of the whole soft contributions (see
            // totals_with_globals): take the old one out, put the new in.
            if (slot.fresh) {
                if (slot.whole) {
                    source_soft_whole_ -= slot.whole_value;
                    source_soft_magnitude_ -=
                            slot.whole_value < 0 ? -slot.whole_value : slot.whole_value;
                } else {
                    --source_soft_fractional_;
                }
            }
            slot.whole = std::fabs(soft) < kExactDoubleLimit && std::floor(soft) == soft;
            if (slot.whole) {
                slot.whole_value = static_cast<std::int64_t>(soft);
                source_soft_whole_ += slot.whole_value;
                source_soft_magnitude_ +=
                        slot.whole_value < 0 ? -slot.whole_value : slot.whole_value;
            } else {
                ++source_soft_fractional_;
            }
        }
        slot.raw = raw;
        slot.fresh = true;
    }

    // One global's shaped, weighted total (the knobs sampled at reset).
    static double global_contribution(const GlobalScoreEntry& entry, double raw) {
        return weighted_cost(entry.weight, raw, entry.exponent, entry.offset, entry.clip);
    }

    // The knobs of one instance as the score uses them: sampled at the last
    // reset (compile_unit_dispatch for a unit constraint, global_score_ for a
    // global), the component's own metadata for one added since or before any
    // reset. constraint_totals() and constraint_costs() report these, so they
    // explain score() even after a component was edited.
    struct SampledKnobs {
        double weight;
        double exponent;
        Level level;
        double offset;
        bool clip;
    };
    static SampledKnobs live_knobs(const ConstraintMetadata& constraint) {
        return {constraint.weight, constraint.exponent, constraint.level, constraint.offset,
                constraint.clip};
    }
    SampledKnobs unit_knobs(std::size_t c) const {
        return c < unit_knobs_.size() ? unit_knobs_[c] : live_knobs(*unit_constraints_[c]);
    }
    SampledKnobs global_knobs(std::size_t g) const {
        if (g >= global_score_.size() ||
            global_score_[g].constraint != global_constraints_[g].get()) {
            return live_knobs(*global_constraints_[g]);
        }
        const GlobalScoreEntry& entry = global_score_[g];
        const Level level = entry.is_hard     ? Level::Hard
                            : entry.is_medium ? Level::Medium
                                              : Level::Soft;
        return {entry.weight, entry.exponent, level, entry.offset, entry.clip};
    }

    std::unordered_map<std::string, std::unique_ptr<SharedConstraintContext>> shared_contexts_;
    std::vector<SharedConstraintContext*> shared_context_list_;  // the same, insertion order
    std::vector<std::unique_ptr<UnitConstraint<Solution>>> unit_constraints_;
    std::vector<std::unique_ptr<GlobalConstraint<Solution>>> global_constraints_;
    bool alike_lists_score_alike_ = false;
    // Global dispatch partition (raw pointers, built at reset): the
    // member-change fast-path subscribers and the unit-diff rest.
    std::vector<GlobalConstraint<Solution>*> member_change_globals_;
    std::vector<GlobalConstraint<Solution>*> unit_change_globals_;
    std::vector<GlobalConstraint<Solution>*> notified_globals_;  // both, registration order
    // assignment: the shared contexts that hear every join and leave
    // (SharedConstraintContext::hears_member_changes), sampled at reset.
    std::vector<SharedConstraintContext*> member_change_contexts_;
    std::vector<GlobalScoreEntry> global_score_;  // all globals, registration order
    // The raw-source pass (SourceSlot): mutable, it is a cache of score().
    // Scoring state that score() (const) updates: an objective is scored by
    // one thread at a time, as all of its state assumes.
    mutable std::vector<SourceSlot> sources_;
    // When every source is hard or soft with a small whole weight: each one's
    // address and sign * weight, hard ones first (see linear_totals).
    std::vector<LinearTerm> linear_terms_;
    // The same for a preview (compile_previewed_linear).
    struct AskedPreview {
        const GlobalConstraint<Solution>* constraint;
        std::size_t at;  // into asked_values_
    };
    std::vector<LinearTerm> previewed_linear_;
    std::vector<SharedConstraintContext*> previewing_contexts_;
    std::vector<AskedPreview> asked_previews_;
    mutable std::vector<std::int64_t> asked_values_;
    std::size_t linear_hard_count_ = 0;
    static constexpr std::int64_t kLinearWeightLimit = std::int64_t{1} << 20;
    mutable std::vector<double> source_medium_, source_soft_;  // registration order
    mutable std::int64_t source_soft_whole_ = 0;               // sum of the whole soft ones
    mutable std::int64_t source_soft_magnitude_ = 0;           // sum of their magnitudes
    mutable int source_soft_fractional_ = 0;                   // soft slots not whole (or unread)
    static constexpr double kExactDoubleLimit = 9007199254740992.0;  // 2^53
    static constexpr std::int64_t kExactWhole = std::int64_t{1} << 53;
    mutable HardTotal source_hard_;
    std::vector<const GlobalScoreEntry*> unsourced_;  // non-idle globals with no source
    bool mixed_medium_ = false;
    std::vector<std::unique_ptr<UnitConstraintDeltaGroup<Solution>>> delta_groups_;
    std::vector<UnitConstraintDeltaGroup<Solution>*> delta_group_ptrs_;  // dense view
    // Those that do not answer previews: evaluate() may keep counts, so it is
    // called for every change, the undoing of a rejected one included.
    std::vector<UnitConstraintDeltaGroup<Solution>*> counting_groups_;
    std::vector<UnitDispatchEntry> dispatch_;     // per unit: compiled entries, contiguous
    std::vector<std::size_t> dispatch_start_;     // unit -> [start, end) into dispatch_
    std::vector<std::size_t> dispatch_live_end_;  // unit -> end of its entries with a weight
    std::vector<char> delta_capable_;       // supports_delta() per unit constraint, cached at reset
    std::vector<double> unit_offset_;       // per unit constraint: offset, sampled at reset
    std::vector<char> unit_clip_;           // per unit constraint: clip, sampled at reset
    std::vector<SampledKnobs> unit_knobs_;  // per unit constraint: every knob, sampled at reset
    std::vector<char> piecewise_;           // supports_piecewise_preview() per unit constraint
    std::vector<char> grouped_delta_;       // delta is supplied by a compiled structural group
    std::vector<char> direct_grouped_hard_delta_;
    std::vector<char> integral_grouped_delta_;  // in a group with has_integral_raw_deltas()
    std::vector<double> grouped_delta_buffer_;
    bool delta_groups_dirty_ = true;
    // How many globals previews_changes() was sampled with, at the last reset
    // (a unit constraint added later needs a reset before any score).
    std::size_t changes_previewed_for_ = 0;
    bool has_full_recost_ = false;  // some dispatch entry is kFullRecost (compile_unit_dispatch)
    bool recost_blocks_previews_ = false;  // ... and has no delta to preview a change with
    // Share classes ("Repeats share the raw cost"), per unit constraint:
    // the class, and per class the pass its value belongs to and the value.
    // Mutable because a preview (const) shares within its own passes; like
    // preview_scratch_, that makes an objective single-threaded.
    std::vector<std::uint32_t> share_class_;
    mutable std::vector<std::uint64_t> share_stamp_;
    mutable std::vector<double> share_value_;
    mutable std::uint64_t share_pass_ = 0;
    // previews_served()'s answer about the globals, sampled at reset for
    // globals_previewed_for_ of them (a global added since asks again).
    bool globals_previewed_ = false;
    std::size_t globals_previewed_for_ = static_cast<std::size_t>(-1);
    std::vector<SharedConstraintContext*> unit_context_;    // per unit constraint; null = none
    std::vector<SharedConstraintContext*> global_context_;  // per global constraint; null = none
    std::vector<UnitPreviewTerms> preview_terms_;  // per unit; empty = not a sequence shape
    std::vector<SharedConstraintContext*> preview_term_context_;  // per unit: its terms' context
    std::vector<PreviewTermEntry> preview_term_entry_;            // per dispatch entry
    std::vector<std::uint32_t> preview_cells_;    // the plain units' cache cells (UnitPreviewTerms)
    std::vector<std::uint32_t> preview_globals_;  // into global_score_: the ones previews ask
    std::vector<PartGlobal> part_globals_;        // of those, the ones read from the units' parts
    bool preview_globals_piecewise_ = false;      // each of the others answers piecewise
    // The last preview pass handed to the shared contexts (preview_score).
    mutable std::uint64_t preview_pass_ = 0;

    Solution* solution_ = nullptr;
    // A move was applied since the last reset: what the moves leave out (unit
    // constraints at weight 0, idle globals) no longer describes members_.
    bool moved_since_reset_ = false;
    std::vector<char> linear_;    // per unit constraint: weight * change is its cells' change
    std::vector<char> in_facts_;  // per unit constraint: its terms are in the fact table
    bool has_facts_ = false;
    bool facts_pending_ = false;  // the first trial or preview builds the table
    std::size_t max_fact_cells_ = kMaxFactCells;
    std::vector<Fact> facts_;       // by fact_cell
    std::vector<int> fact_column_;  // per unit: its column of facts_
    std::size_t fact_columns_ = 0;
    int unit_count_ = 0;
    int pending_old_unit_ = -1;
    std::vector<std::vector<int>>
            members_;  // per unit: entities (assignment) / elements (sequence)
    mutable std::vector<int> preview_scratch_[2];  // sequence previews: candidate contents
    std::vector<int> entity_pos_;        // assignment: index of entity in its unit's members
    std::vector<double> cache_raw_;      // per (unit, constraint), raw (pre-weight/shape)
    std::vector<long long> cache_hard_;  // per (unit, constraint), weighted + rounded
    std::vector<double> cache_soft_;     // per (unit, constraint), weighted
    HardTotal hard_units_;               // exact, never wraps (levels.hpp)
    double medium_units_ = 0.0;          // medium penalties, BEFORE the fold
    double soft_units_ = 0.0;
    std::vector<HardTotal> unit_hard_;  // per unit: weighted hard total (> 0 when penalizing)
    // Of the hard constraints at a weight, each once (several may share one).
    std::vector<const ViolationSource*> violation_sources_;
    std::vector<int> penalized_;      // units with unit_hard_ > 0 (unordered)
    std::vector<int> penalized_pos_;  // index in penalized_, or -1
    int batch_depth_ = 0;
    std::vector<char> dirty_units_;
    std::vector<int> dirty_unit_list_;
    bool trial_active_ = false;
    bool rollback_active_ = false;
    bool units_idle_ = false;  // a move changes no unit's cost, sampled at reset
    std::vector<char> saved_units_;
    // preview_batch(): the changes that change something, and the units they
    // touch (batch_slot_[unit] = its place in batch_units_, or -1).
    std::vector<EntityMove> batch_moves_;
    std::vector<PreviewedBatchUnit> batch_units_;
    int batch_unit_count_ = 0;
    std::vector<int> batch_slot_;
    std::vector<int> saved_unit_list_;
    std::vector<double> saved_raw_;
    std::vector<long long> saved_hard_;
    std::vector<double> saved_soft_;
    std::vector<HardTotal> saved_unit_hard_;
    HardTotal saved_hard_units_total_;
    double saved_medium_units_total_ = 0;
    double saved_soft_units_total_ = 0;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CALCULATION_DECOMPOSED_OBJECTIVE_HPP
