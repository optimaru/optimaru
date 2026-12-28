// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_SMALL_KEMPE_CHAIN_HPP
#define OPTIMARU_MOVE_SMALL_KEMPE_CHAIN_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/move/small/move_draw.hpp"
#include "optimaru/move/small/movable_entity.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Kempe chain (assignment shape): the graph-colouring move, for entities that conflict in pairs
// when they hold the same value (a timeslot, a room, a colour). It draws an entity holding a and a
// second value b, collects every entity reachable from it through conflicts between holders of a
// and of b, and swaps a <-> b on all of them. Pairs that did not conflict before still do not.
//
// The engine never draws it by itself. A use case registers it with its own conflict relation:
//
//   engine.add_move_operator(
//       std::make_unique<optimaru::KempeChainMove<Problem, MyRelation>>(MyRelation{...}));
//
// MyRelation derives from KempeRelation<Solution> and defines
//
//   // Append to `out` every entity that holds `value` and conflicts with `entity`. Others may be
//   // appended too; the move skips them. Must be symmetric and complete: a conflict left out may
//   // appear after a swap.
//   void neighbours(const Solution&, int entity, int value, std::vector<int>& out) const;
//
// and, optionally:
//
//   // Whether values a and b (a != b) may be exchanged. Default: always.
//   bool exchangeable(const Solution&, int a, int b) const;
//
//   // Propose the second value for `entity`, which holds a, drawing only from `rng`; -1 gives up
//   the
//   // step. Worth writing when `exchangeable` accepts few values; it is not asked about a proposed
//   // one. The form without `entity` works too.
//   int draw_partner(const Solution&, int entity, int a, std::mt19937_64& rng) const;
//   int draw_partner(const Solution&, int a, std::mt19937_64& rng) const;
//
//   // Whether `entity` may move from `value` to `other`. Asked of every member; one refusal gives
//   up
//   // the step. Default: every entity that is not pinned.
//   bool admit(const Solution&, int entity, int value, int other) const;
//
// apply() returns false, having changed nothing, when a member is pinned or not admitted, or when
// the component outgrows KempeChainSettings::max_component. A step costs one `neighbours` call per
// member. The relation is read on the solver's thread only.

// Where the move's knobs live.
struct KempeChainSettings {
    // The largest component the move swaps, at least 1. The search stops as soon as it is exceeded.
    int max_component = 64;
    // Draws of the second value before the step is given up. Unused with draw_partner.
    int value_attempts = 8;
};

// The optional part of a relation, to derive from.
template <typename Solution>
struct KempeRelation {
    bool exchangeable(const Solution& /*solution*/, int /*a*/, int /*b*/) const { return true; }
};

namespace detail {
template <class R, class S, class = void>
struct has_kempe_neighbours : std::false_type {};
template <class R, class S>
struct has_kempe_neighbours<
        R, S,
        std::void_t<decltype(std::declval<const R&>().neighbours(
                std::declval<const S&>(), 0, 0, std::declval<std::vector<int>&>()))>>
    : std::true_type {};
template <class R, class S, class = void>
struct has_kempe_exchangeable : std::false_type {};
template <class R, class S>
struct has_kempe_exchangeable<R, S,
                              std::void_t<decltype(std::declval<const R&>().exchangeable(
                                      std::declval<const S&>(), 0, 0))>> : std::true_type {};
template <class R, class S, class = void>
struct has_kempe_entity_draw_partner : std::false_type {};
template <class R, class S>
struct has_kempe_entity_draw_partner<
        R, S,
        std::void_t<decltype(static_cast<int>(std::declval<const R&>().draw_partner(
                std::declval<const S&>(), 0, 0, std::declval<std::mt19937_64&>())))>>
    : std::true_type {};
template <class R, class S, class = void>
struct has_kempe_admit : std::false_type {};
template <class R, class S>
struct has_kempe_admit<R, S,
                       std::void_t<decltype(static_cast<bool>(std::declval<const R&>().admit(
                               std::declval<const S&>(), 0, 0, 0)))>> : std::true_type {};
template <class R, class S, class = void>
struct has_kempe_draw_partner : std::false_type {};
template <class R, class S>
struct has_kempe_draw_partner<
        R, S,
        std::void_t<decltype(static_cast<int>(std::declval<const R&>().draw_partner(
                std::declval<const S&>(), 0, std::declval<std::mt19937_64&>())))>>
    : std::true_type {};
}  // namespace detail

template <typename Solution, typename Relation>
class KempeChainMove final : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Assignment,
                  "KempeChainMove is a move for assignment solutions");
    static_assert(detail::has_kempe_neighbours<Relation, Solution>::value,
                  "a Kempe relation needs `void neighbours(const Solution&, int entity, int "
                  "value, std::vector<int>& out) const`");

public:
    // `name` is not copied: it must outlive the move (pass a string literal).
    explicit KempeChainMove(Relation relation, KempeChainSettings settings = {},
                            const char* name = "kempeChain")
        : relation_(std::move(relation)), settings_(settings), name_(name) {
        if (settings_.max_component < 1)
            throw std::invalid_argument("KempeChainSettings::max_component must be at least 1");
        if (settings_.value_attempts < 1)
            throw std::invalid_argument("KempeChainSettings::value_attempts must be at least 1");
    }

    const char* name() const override { return name_; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        Solution& solution = ctx.editor.solution();
        applied_ = false;
        component_.clear();
        const int entity_count = Traits::entity_count(solution);
        const int value_count = Traits::value_count(solution);
        if (entity_count < 1 || value_count < 2) return false;

        const int e = movable_entity(solution, random_index(rng, entity_count), rng);
        if (entity_is_pinned<Traits>(solution, e)) return false;
        const int a = Traits::value_of(solution, e);
        if (a < 0 || a >= value_count) return false;
        const int b = draw_partner(solution, e, a, value_count, rng);
        if (b < 0 || b >= value_count || b == a) return false;
        if (!admit(solution, e, a, b)) return false;

        if (!build_component(solution, e, a, b, ctx.stop_requested)) return false;

        ctx.editor.begin_batch();
        for (std::size_t i = 0; i < component_.size(); ++i)
            ctx.editor.assign(component_[i], previous_[i] == a ? b : a);
        ctx.editor.end_batch();
        entities.insert(entities.end(), component_.begin(), component_.end());
        applied_ = true;
        return true;
    }

    void undo_last(OperatorContext<Solution>& ctx) override {
        if (!applied_) return;
        ctx.editor.begin_batch();
        for (std::size_t i = 0; i < component_.size(); ++i)
            ctx.editor.assign(component_[i], previous_[i]);
        ctx.editor.end_batch();
        applied_ = false;
    }

    // The component of the last apply(), in the order it was reached (the drawn entity first), and
    // the value each member held before. After a refused apply(): what was found until then.
    const std::vector<int>& last_component() const { return component_; }
    const std::vector<int>& last_previous_values() const { return previous_; }

    const Relation& relation() const { return relation_; }
    const KempeChainSettings& settings() const { return settings_; }

private:
    // The second value for `e`, which holds a: the relation's proposal, else a uniform draw that
    // `exchangeable` accepts. -1 when there is none.
    int draw_partner(const Solution& solution, int e, int a, int value_count,
                     std::mt19937_64& rng) {
        if constexpr (detail::has_kempe_entity_draw_partner<Relation, Solution>::value) {
            (void)value_count;
            return relation_.draw_partner(solution, e, a, rng);
        } else if constexpr (detail::has_kempe_draw_partner<Relation, Solution>::value) {
            (void)e;
            (void)value_count;
            return relation_.draw_partner(solution, a, rng);
        } else {
            (void)e;
            for (int attempt = 0; attempt < settings_.value_attempts; ++attempt) {
                const int candidate = random_other(value_count, a, rng);
                if (exchangeable(solution, a, candidate)) return candidate;
            }
            return -1;
        }
    }

    bool admit(const Solution& solution, int entity, int value, int other) const {
        if constexpr (detail::has_kempe_admit<Relation, Solution>::value) {
            return relation_.admit(solution, entity, value, other);
        } else {
            (void)solution;
            (void)entity;
            (void)value;
            (void)other;
            return true;
        }
    }

    bool exchangeable(const Solution& solution, int a, int b) const {
        if constexpr (detail::has_kempe_exchangeable<Relation, Solution>::value) {
            return relation_.exchangeable(solution, a, b);
        } else {
            return true;
        }
    }

    // Breadth-first search from `start` (holding a) over the entities holding a or b. False when a
    // member is pinned or not admitted, when it outgrows max_component, or when the solver asks to
    // stop.
    bool build_component(const Solution& solution, int start, int a, int b,
                         const std::function<bool()>* stop_requested) {
        const auto n = static_cast<std::size_t>(Traits::entity_count(solution));
        if (mark_.size() < n) mark_.resize(n, 0);
        if (++stamp_ == 0) {  // wrapped: clear the old marks once
            std::fill(mark_.begin(), mark_.end(), 0);
            stamp_ = 1;
        }
        previous_.clear();
        throttle_.reset(stop_requested);
        std::int64_t examined = 0;  // entries `neighbours` returned, for the throttle
        const auto cap = static_cast<std::size_t>(settings_.max_component);

        mark_[static_cast<std::size_t>(start)] = stamp_;
        component_.push_back(start);
        previous_.push_back(a);
        for (std::size_t head = 0; head < component_.size(); ++head) {
            const int x = component_[head];
            const int other = previous_[head] == a ? b : a;
            found_.clear();
            relation_.neighbours(solution, x, other, found_);
            examined += 1 + static_cast<std::int64_t>(found_.size());
            if (throttle_.reached(examined)) return false;
            for (const int y : found_) {
                if (y < 0 || static_cast<std::size_t>(y) >= n) continue;
                if (mark_[static_cast<std::size_t>(y)] == stamp_) continue;
                if (Traits::value_of(solution, y) != other) continue;
                if (entity_is_pinned<Traits>(solution, y)) return false;
                if (component_.size() >= cap) return false;
                if (!admit(solution, y, other, other == a ? b : a)) return false;
                mark_[static_cast<std::size_t>(y)] = stamp_;
                component_.push_back(y);
                previous_.push_back(other);
            }
        }
        return true;
    }

    Relation relation_;
    KempeChainSettings settings_;
    const char* name_;

    std::vector<int> component_;  // members, in the order reached
    std::vector<int> previous_;   // each member's value before the swap
    std::vector<int> found_;      // one neighbours() answer
    std::vector<std::uint32_t> mark_;
    std::uint32_t stamp_ = 0;
    StopThrottle throttle_;
    bool applied_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_SMALL_KEMPE_CHAIN_HPP
