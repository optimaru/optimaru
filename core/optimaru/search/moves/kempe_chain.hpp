// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SEARCH_MOVES_KEMPE_CHAIN_HPP
#define OPTIMARU_SEARCH_MOVES_KEMPE_CHAIN_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/search/move_mix/move_draw.hpp"
#include "optimaru/search/moves/movable_entity.hpp"
#include "optimaru/search/operators.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Kempe chain (assignment shape, opt-in)
// ---------------------------------------------------------------------------
// The classic graph-colouring move, for any assignment solution whose entities
// conflict pairwise when they hold the same value: a timeslot, a round, a
// room, a colour. Draw an entity e holding value a and a second value b. The
// Kempe chain is the connected component of e in the graph whose nodes are the
// entities holding a or b and whose edges join two of them that conflict (one
// at a, the other at b). Swapping a <-> b on the whole component keeps every
// pair that did not conflict conflict-free: a solution that starts without a
// conflict ends without one, where a plain change would create some.
//
// The engine draws no Kempe chain by itself: a use case (or a build's
// MoveExtension) registers one with
//
//   engine.add_move_operator(
//       std::make_unique<optimaru::KempeChainMove<Problem, MyRelation>>(MyRelation{...}));
//
// and the search of every use case that does not stays as it was.
//
// The relation is the use case's. It is a type with
//
//   // Append to `out` the entities that hold `value` and conflict with
//   // `entity` (which holds another value). Entities that do not hold
//   // `value` may be appended too: the move skips them.
//   void neighbours(const Solution&, int entity, int value, std::vector<int>& out) const;
//
//   // Whether values a and b (a != b, both in [0, value_count)) may be
//   // exchanged. Optional: KempeRelation's default answers true.
//   bool exchangeable(const Solution&, int a, int b) const;
//
//   // Optional: propose the second value b for the drawn entity, which
//   // holds a, drawing only from `rng`; -1 refuses the step. Without it the
//   // move draws b uniformly among the other values, up to value_attempts
//   // times, until `exchangeable` accepts one, which wastes steps when it
//   // accepts few of them (a day's slots out of a week's): then propose b
//   // here instead. `exchangeable` is not asked about a proposed b. The
//   // three-argument form, without the entity, is read too (when both are
//   // there, this one).
//   int draw_partner(const Solution&, int entity, int a, std::mt19937_64& rng) const;
//   int draw_partner(const Solution&, int a, std::mt19937_64& rng) const;
//
//   // Optional: whether `entity` may be in a component that holds it at
//   // `value` and moves it to `other` (a lesson that may not go to that
//   // slot, a member of a block that only moves as a whole). Asked of the
//   // drawn entity and of every member the search reaches, before it joins;
//   // one refusal refuses the step, before anything is applied. Without it
//   // every entity that is not pinned may join.
//   bool admit(const Solution&, int entity, int value, int other) const;
//
// Derive it from KempeRelation<Solution> to take the default `exchangeable`.
// The conflict relation must be symmetric (x conflicts with y exactly when y
// conflicts with x), or the component depends on where the search started.
// It must also be complete: `neighbours` returns every entity holding `value`
// that conflicts with `entity`. An incomplete relation (hard clashes only, a
// nearby list) still gives a valid move, but a swap may then create conflicts
// with the entities it left out.
// The relation is read on the solver's thread only; the starts of a
// multi-start run each register a move of their own.
//
// A component that holds a pinned entity (SolutionTraits::is_pinned) or an
// entity the relation does not admit is not swapped, and neither is one
// larger than KempeChainSettings::max_component:
// apply() then returns false, having changed nothing, and the step goes to a
// small move. The swap is one editor batch, so the objective scores it as one
// change, and undo_last() restores every value exactly.
//
// Cost: the breadth-first search reads `neighbours` once per member of the
// component, so a step costs O(component * neighbours). It asks the solver's
// stop condition through StopThrottle, counting the entries `neighbours`
// returned, so a dense relation under a large cap still stops on time.
// Buffers are kept between steps; a step allocates nothing once they have
// grown.

// Where the move's knobs live.
struct KempeChainSettings {
    // The largest component the move swaps, at least 1. A larger one is
    // refused (the search stops as soon as it is reached). 1 makes the move a
    // change move that never creates a conflict.
    int max_component = 64;
    // Draws of the second value b before the move gives up on a step when
    // the relation refuses every value drawn (unused when the relation
    // proposes b itself through draw_partner).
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

    // The component of the last apply(), in the order the search reached it
    // (the drawn entity first), and the value each member held before. After
    // a refused apply() it holds what was found before the refusal.
    const std::vector<int>& last_component() const { return component_; }
    const std::vector<int>& last_previous_values() const { return previous_; }

    const Relation& relation() const { return relation_; }
    const KempeChainSettings& settings() const { return settings_; }

private:
    // The second value for entity `e` holding a: the relation's proposal when
    // it makes one, else a uniform draw that `exchangeable` accepts. -1 when
    // there is none.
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

    // Whether the relation lets `entity` (at `value`) join a component that
    // moves it to `other`; every entity when it does not say.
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

    // Breadth-first search from `start` (holding a) over the entities holding
    // a or b. False when the component holds a pinned entity or one the
    // relation does not admit, outgrows max_component or the solver asks to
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

#endif  // OPTIMARU_SEARCH_MOVES_KEMPE_CHAIN_HPP
