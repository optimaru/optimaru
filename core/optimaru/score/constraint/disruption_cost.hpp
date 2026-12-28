// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_DISRUPTION_COST_HPP
#define OPTIMARU_SCORE_CONSTRAINT_DISRUPTION_COST_HPP

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// How far a plan has moved from a reference plan, for replanning with few changes. The reference is
// an earlier plan of the same problem; the raw cost is
//
//   assignment shape  1 per entity whose value differs from its reference value
//   sequence shape    1 per element on another list than in the reference, plus
//   `predecessor_weight`
//                     per element with another predecessor (the element before it, or the start of
//                     the
//                     list). 0 by default; 0.1, say, prices ten reorderings like one moved element.
//
// What the reference leaves unassigned never counts. In no use case's default assembly: a caller
// adds it with a reference (Python: DisruptionCost). Soft at weight 1 by default; on the hard level
// a fractional predecessor weight is rounded per unit.
//
// Each unit is charged for the reference members it has lost, so an element counts once, at its
// reference unit, wherever it went. Assignment changes are O(1) deltas; sequence previews read
// per-list prefix counts in O(pieces * log n).

// The name and the defaults, the same for every solution type.
struct DisruptionCostDefaults {
    static constexpr const char* kName = "disruptionCost";
    static constexpr double kDefaultWeight = 1.0;
    static constexpr Level kDefaultLevel = Level::Soft;
};

namespace detail {

// Whether a solution's traits say if it can be read yet (`SolutionTraits<S>::readable(s)`); one
// that cannot is refused.
template <typename Traits, typename Solution, typename = void>
struct HasReadable : std::false_type {};
template <typename Traits, typename Solution>
struct HasReadable<Traits, Solution,
                   std::void_t<decltype(Traits::readable(std::declval<const Solution&>()))>>
    : std::true_type {};

}  // namespace detail

// The reference in plain arrays, by entity (assignment) or element (sequence). The plan it was read
// from may change or go away.
struct DisruptionReference {
    // The reference value or list. -1 = none.
    std::vector<int> unit_of;
    // Sequence only: the reference predecessor, an element id >= 0, or -(list + 2) for "first in
    // that list"; -1 where unit_of is -1.
    std::vector<int> predecessor;

    // Given as plain values, which may hold the problem's unassigned_value (known only at the
    // reset). One read off a solution holds -1 there.
    bool plain_values = false;

    // Encodes "the start of list `list`" as a predecessor.
    static int list_start(int list) { return -(list + 2); }

    // assignment shape: one value per entity, -1 = none.
    static DisruptionReference of_values(std::vector<int> values) {
        DisruptionReference reference;
        for (int value : values) {
            if (value < -1) {
                throw std::invalid_argument(
                        "disruptionCost: a reference value must be >= -1, not " +
                        std::to_string(value));
            }
        }
        reference.unit_of = std::move(values);
        reference.plain_values = true;
        return reference;
    }

    // Sequence shape: the elements of every list, in order. Elements up to `element_count` (the
    // largest id + 1 when -1) that are in no list have no reference.
    static DisruptionReference of_lists(const std::vector<std::vector<int>>& lists,
                                        int element_count = -1) {
        int count = element_count;
        if (count < 0) {
            count = 0;
            for (const auto& list : lists) {
                for (int element : list) count = std::max(count, element + 1);
            }
        }
        DisruptionReference reference;
        reference.unit_of.assign(static_cast<std::size_t>(count), -1);
        reference.predecessor.assign(static_cast<std::size_t>(count), -1);
        for (std::size_t l = 0; l < lists.size(); ++l) {
            int previous = list_start(static_cast<int>(l));
            for (int element : lists[l]) {
                if (element < 0 || element >= count) {
                    throw std::invalid_argument("disruptionCost: reference element " +
                                                std::to_string(element) + " is outside 0.." +
                                                std::to_string(count - 1));
                }
                if (reference.unit_of[static_cast<std::size_t>(element)] != -1) {
                    throw std::invalid_argument("disruptionCost: reference element " +
                                                std::to_string(element) + " is in two places");
                }
                reference.unit_of[static_cast<std::size_t>(element)] = static_cast<int>(l);
                reference.predecessor[static_cast<std::size_t>(element)] = previous;
                previous = element;
            }
        }
        return reference;
    }

    // Read off a solution of the same problem through its SolutionTraits. What is unassigned there
    // is left out; an unreadable solution (detail::HasReadable) is refused.
    template <typename Solution>
    static DisruptionReference of(const Solution& solution) {
        using Traits = SolutionTraits<Solution>;
        if constexpr (detail::HasReadable<Traits, Solution>::value) {
            if (!Traits::readable(solution)) {
                throw std::invalid_argument(
                        "disruptionCost: the reference plan is not prepared yet; score it once "
                        "(calculate_score) or give the plan as a model");
            }
        }
        if constexpr (Traits::shape == Shape::Assignment) {
            const int n = Traits::entity_count(solution);
            const int unassigned = optimaru::unassigned_value_of<Traits>(solution);
            std::vector<int> values(static_cast<std::size_t>(n), -1);
            for (int e = 0; e < n; ++e) {
                const int value = Traits::value_of(solution, e);
                if (value != unassigned) values[static_cast<std::size_t>(e)] = value;
            }
            DisruptionReference reference = of_values(std::move(values));
            reference.plain_values = false;
            return reference;
        } else {
            const int lists = Traits::list_count(solution);
            const int pool = optimaru::unassigned_list_of<Traits>(solution);
            std::vector<std::vector<int>> content(static_cast<std::size_t>(lists));
            for (int l = 0; l < lists; ++l) {
                if (l == pool) continue;  // the unassigned pool: nothing to keep
                const int size = Traits::list_size(solution, l);
                for (int p = 0; p < size; ++p) {
                    content[static_cast<std::size_t>(l)].push_back(
                            Traits::element_at(solution, l, p));
                }
            }
            return of_lists(content, Traits::element_count(solution));
        }
    }
};

namespace detail {

// The per-list prefix counts behind the sequence previews, one context per DisruptionCost instance.
// A changed list is marked, and rebuilt when a preview reads it.
template <typename Solution>
struct DisruptionSums final : SharedConstraintContext {
    struct ListCounts {
        // [k] counts over the first k elements of the list: those whose reference list is this one
        // (same), those with a reference (has), those with their reference predecessor (forward),
        // and those whose successor is their reference predecessor (reverse).
        std::vector<int> same;
        std::vector<int> has;
        std::vector<int> forward;
        std::vector<int> reverse;
        // (reference list, position) of every element whose reference list is another one, sorted.
        std::vector<std::pair<int, int>> foreign;
    };

    const Solution* solution = nullptr;
    const DisruptionReference* reference = nullptr;
    std::uint64_t prepared_generation = 0;
    mutable std::vector<ListCounts> lists;
    mutable std::vector<char> dirty;

    void prepare(const Solution& s, const DisruptionReference& ref) {
        if (solution == &s && prepared_generation == generation) return;
        solution = &s;
        reference = &ref;
        prepared_generation = generation;
        const int count = SolutionTraits<Solution>::list_count(s);
        lists.resize(static_cast<std::size_t>(count));
        dirty.assign(static_cast<std::size_t>(count), 1);
    }

    void on_list_changed(int list) override {
        if (list >= 0 && static_cast<std::size_t>(list) < dirty.size()) {
            dirty[static_cast<std::size_t>(list)] = 1;
        }
    }

    int element(int list, int position) const {
        return SolutionTraits<Solution>::element_at(*solution, list, position);
    }

    const ListCounts& counts(int list) const {
        const auto l = static_cast<std::size_t>(list);
        if (dirty[l]) rebuild(list);
        return lists[l];
    }

    void rebuild(int list) const {
        const auto l = static_cast<std::size_t>(list);
        dirty[l] = 0;
        ListCounts& c = lists[l];
        const int n = SolutionTraits<Solution>::list_size(*solution, list);
        const auto size = static_cast<std::size_t>(n) + 1;
        c.same.assign(size, 0);
        c.has.assign(size, 0);
        c.forward.assign(size, 0);
        c.reverse.assign(size, 0);
        c.foreign.clear();
        int previous = -1;
        int current = n > 0 ? element(list, 0) : -1;
        for (int i = 0; i < n; ++i) {
            const int next = i + 1 < n ? element(list, i + 1) : -1;
            const auto k = static_cast<std::size_t>(i);
            const int home = reference->unit_of[static_cast<std::size_t>(current)];
            const int before = reference->predecessor[static_cast<std::size_t>(current)];
            c.same[k + 1] = c.same[k] + (home == list ? 1 : 0);
            c.has[k + 1] = c.has[k] + (home >= 0 ? 1 : 0);
            c.forward[k + 1] = c.forward[k] + (previous >= 0 && before == previous ? 1 : 0);
            c.reverse[k + 1] = c.reverse[k] + (next >= 0 && before == next ? 1 : 0);
            if (home >= 0 && home != list) c.foreign.emplace_back(home, i);
            previous = current;
            current = next;
        }
        std::sort(c.foreign.begin(), c.foreign.end());
    }

    // How many elements of positions [begin, end) of `list` have reference list `unit`.
    int homed(int list, int begin, int end, int unit) const {
        const ListCounts& c = counts(list);
        if (unit == list) {
            return c.same[static_cast<std::size_t>(end)] - c.same[static_cast<std::size_t>(begin)];
        }
        const auto low =
                std::lower_bound(c.foreign.begin(), c.foreign.end(), std::make_pair(unit, begin));
        const auto high =
                std::lower_bound(c.foreign.begin(), c.foreign.end(), std::make_pair(unit, end));
        return static_cast<int>(high - low);
    }
};

inline std::string next_disruption_key() {
    static std::atomic<std::uint64_t> counter{0};
    return "optimaru.disruption." + std::to_string(counter.fetch_add(1));
}

}  // namespace detail

template <typename Solution>
struct DisruptionCost final : UnitConstraint<Solution> {
    using Traits = SolutionTraits<Solution>;
    static constexpr bool kSequence = Traits::shape == Shape::Sequence;
    static constexpr double kDefaultWeight = DisruptionCostDefaults::kDefaultWeight;
    static constexpr Level kDefaultLevel = DisruptionCostDefaults::kDefaultLevel;

    // Without a reference the cost is 0: what a catalog assembly holds to report the defaults.
    DisruptionCost() : DisruptionCost(DisruptionReference{}, 0.0, kDefaultWeight) {}

    // `predecessor_weight` (sequence shape only; finite, >= 0) prices a changed predecessor against
    // 1 for a changed list.
    explicit DisruptionCost(DisruptionReference reference, double predecessor_weight = 0.0,
                            double weight = kDefaultWeight)
        : UnitConstraint<Solution>(DisruptionCostDefaults::kName, weight, kDefaultLevel),
          reference_(std::move(reference)),
          predecessor_weight_(predecessor_weight),
          key_(detail::next_disruption_key()) {
        if (!std::isfinite(predecessor_weight) || predecessor_weight < 0.0) {
            throw std::invalid_argument(
                    "disruptionCost: predecessor_weight must be finite and >= 0");
        }
        if (!kSequence && predecessor_weight != 0.0) {
            throw std::invalid_argument(
                    "disruptionCost: predecessor_weight applies to lists (the sequence shape) "
                    "only");
        }
        if (kSequence && reference_.predecessor.size() != reference_.unit_of.size()) {
            throw std::invalid_argument("disruptionCost: a list reference needs its predecessors");
        }
    }

    const DisruptionReference& reference() const { return reference_; }
    double predecessor_weight() const { return predecessor_weight_; }

    void on_reset(const Solution& solution) override {
        const int units = unit_count(solution);
        const int items = item_count(solution);
        // Entities or elements past the end of the reference are new and never count.
        if (!reference_.unit_of.empty() && static_cast<int>(reference_.unit_of.size()) < items) {
            reference_.unit_of.resize(static_cast<std::size_t>(items), -1);
            if constexpr (kSequence)
                reference_.predecessor.resize(static_cast<std::size_t>(items), -1);
        }
        if (!reference_.unit_of.empty() && static_cast<int>(reference_.unit_of.size()) != items) {
            throw std::invalid_argument(std::string("disruptionCost: the reference has ") +
                                        std::to_string(reference_.unit_of.size()) +
                                        (kSequence ? " elements" : " entities") + ", the problem " +
                                        std::to_string(items) + "; read it off the same problem");
        }
        int unassigned = -1;
        if constexpr (!kSequence) unassigned = optimaru::unassigned_value_of<Traits>(solution);
        if (unassigned >= 0 && reference_.plain_values) {
            std::replace(reference_.unit_of.begin(), reference_.unit_of.end(), unassigned, -1);
        }
        reference_count_.assign(static_cast<std::size_t>(units), 0);
        for (int unit : reference_.unit_of) {
            if (unit < 0) continue;
            if (unit == unassigned) {  // a real value of a larger problem
                throw std::invalid_argument("disruptionCost: the reference names value " +
                                            std::to_string(unit) +
                                            ", which here stands for unassigned; read it off the "
                                            "same problem");
            }
            if (unit >= units) {
                throw std::invalid_argument(std::string("disruptionCost: the reference names ") +
                                            (kSequence ? "list " : "value ") +
                                            std::to_string(unit) + ", the problem has " +
                                            std::to_string(units));
            }
            ++reference_count_[static_cast<std::size_t>(unit)];
        }
        if constexpr (kSequence) {
            if (sums_ != nullptr) sums_->prepare(solution, reference_);
        }
    }

    double cost(const Solution& /*solution*/, int unit,
                const std::vector<int>& members) const override {
        if (reference_.unit_of.empty()) return 0.0;
        std::int64_t kept = 0;
        std::int64_t moved_after = 0;
        int previous = DisruptionReference::list_start(unit);
        for (int member : members) {
            const auto m = static_cast<std::size_t>(member);
            if (reference_.unit_of[m] == unit) ++kept;
            if constexpr (kSequence) {
                if (reference_.unit_of[m] >= 0 && reference_.predecessor[m] != previous)
                    ++moved_after;
                previous = member;
            }
        }
        return combine(reference_count_[static_cast<std::size_t>(unit)] - kept, moved_after);
    }

    // Assignment: joining its reference value takes 1 off that unit's raw cost; any other join
    // changes nothing.
    bool supports_delta() const override { return !kSequence; }
    bool supports_change_preview() const override { return !kSequence; }
    double delta_cost(const Solution& /*solution*/, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        if (reference_.unit_of.empty()) return 0.0;
        return reference_.unit_of[static_cast<std::size_t>(entity)] == unit ? -1.0 : 0.0;
    }

    // sequence shape: the previews from the per-list prefix counts.
    const char* shared_context_key() const override { return kSequence ? key_.c_str() : nullptr; }
    std::unique_ptr<SharedConstraintContext> create_shared_context() const override {
        if constexpr (kSequence) {
            return std::make_unique<detail::DisruptionSums<Solution>>();
        } else {
            return nullptr;
        }
    }
    void bind_shared_context(SharedConstraintContext& context) override {
        if constexpr (kSequence) sums_ = static_cast<detail::DisruptionSums<Solution>*>(&context);
    }
    bool supports_piecewise_preview() const override { return kSequence; }
    bool piecewise_cost(const Solution& /*solution*/, int unit, const ListPiece* pieces, int count,
                        double& out) const override {
        if constexpr (!kSequence) {
            return false;
        } else {
            if (reference_.unit_of.empty()) {
                out = 0.0;
                return true;
            }
            if (sums_ == nullptr || sums_->solution == nullptr) return false;
            std::int64_t kept = 0;
            std::int64_t moved_after = 0;
            int previous = DisruptionReference::list_start(unit);
            for (int i = 0; i < count; ++i) {
                const ListPiece& piece = pieces[i];
                if (piece.size() <= 0) continue;
                if (piece.detached()) {
                    const auto m = static_cast<std::size_t>(piece.begin);
                    if (reference_.unit_of[m] == unit) ++kept;
                    if (reference_.unit_of[m] >= 0 && reference_.predecessor[m] != previous) {
                        ++moved_after;
                    }
                    previous = piece.begin;
                    continue;
                }
                kept += sums_->homed(piece.list, piece.begin, piece.end, unit);
                if (predecessor_weight_ == 0.0) continue;  // the head and tail are not needed
                const auto& c = sums_->counts(piece.list);
                const int head =
                        sums_->element(piece.list, piece.reversed ? piece.end - 1 : piece.begin);
                const int tail =
                        sums_->element(piece.list, piece.reversed ? piece.begin : piece.end - 1);
                const auto b = static_cast<std::size_t>(piece.begin);
                const auto e = static_cast<std::size_t>(piece.end);
                const int with_reference = c.has[e] - c.has[b];
                // Inside a reversed piece the predecessors are the list's successors.
                const int inside_kept = piece.reversed ? c.reverse[e - 1] - c.reverse[b]
                                                       : c.forward[e] - c.forward[b + 1];
                const auto h = static_cast<std::size_t>(head);
                const int head_kept =
                        reference_.unit_of[h] >= 0 && reference_.predecessor[h] == previous ? 1 : 0;
                moved_after += with_reference - inside_kept - head_kept;
                previous = tail;
            }
            out = combine(reference_count_[static_cast<std::size_t>(unit)] - kept, moved_after);
            return true;
        }
    }

private:
    static int unit_count(const Solution& solution) {
        if constexpr (kSequence) {
            return Traits::list_count(solution);
        } else {
            return Traits::value_count(solution);
        }
    }
    static int item_count(const Solution& solution) {
        if constexpr (kSequence) {
            return Traits::element_count(solution);
        } else {
            return Traits::entity_count(solution);
        }
    }

    // One place for the arithmetic, so that a preview and an applied score give the same double.
    double combine(std::int64_t moved, std::int64_t moved_after) const {
        if (predecessor_weight_ == 0.0) return static_cast<double>(moved);
        return static_cast<double>(moved) + predecessor_weight_ * static_cast<double>(moved_after);
    }

    DisruptionReference reference_;
    double predecessor_weight_;
    std::string key_;
    std::vector<std::int64_t> reference_count_;
    detail::DisruptionSums<Solution>* sums_ = nullptr;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_DISRUPTION_COST_HPP
