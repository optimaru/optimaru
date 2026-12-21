// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_SCORE_CONSTRAINT_CONTEXT_GLOBAL_HPP
#define OPTIMARU_SCORE_CONSTRAINT_CONTEXT_GLOBAL_HPP

#include <cassert>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace optimaru {

// A shared context that several components reset: it rebuilds once per
// calculator reset, on the first component's call, and ignores the others.
// The objective starts every reset with begin_reset(), which moves
// `generation`; claimReset() is true once per generation.
struct ResetOnceContext : SharedConstraintContext {
protected:
    bool claimReset() {
        if (resetGeneration_ == generation) return false;
        resetGeneration_ = generation;
        return true;
    }

private:
    std::uint64_t resetGeneration_ = ~std::uint64_t{0};
};

// The context bound under Context::kKey, as a Context: a component of
// another type under the same key is refused. For components that bind a
// context themselves (a unit constraint reading one, say).
template <typename Context>
Context& shared_context_as(SharedConstraintContext& context) {
    auto* typed = dynamic_cast<Context*>(&context);
    if (typed == nullptr) {
        throw std::logic_error(std::string(Context::kKey) +
                               ": the shared context under this key is of another type");
    }
    return *typed;
}

namespace detail {
template <typename Context, typename Solution, typename = void>
struct ResetsFromMembers : std::false_type {};
template <typename Context, typename Solution, typename = void>
struct ResetsFromSolution : std::false_type {};
template <typename Context, typename Solution>
struct ResetsFromSolution<
        Context, Solution,
        std::void_t<decltype(std::declval<Context&>().resetOnce(std::declval<const Solution&>()))>>
    : std::true_type {};
template <typename Context, typename Solution>
struct ResetsFromMembers<Context, Solution,
                         std::void_t<decltype(std::declval<Context&>().resetOnce(
                                 std::declval<const Solution&>(),
                                 std::declval<const std::vector<std::vector<int>>&>()))>>
    : std::true_type {};
}  // namespace detail

// A global whose cost reads only `Context`, a shared context that hears
// every change itself (hears_member_changes on an assignment,
// on_list_changed on a sequence), so the objective sends the component no
// change (notified_through_context). The base does the binding: the context
// is created and found under `Context::kKey`, reset through
// `Context::resetOnce(solution)`, or `resetOnce(solution, members_per_unit)`
// when the context rebuilds from the members (once per calculator reset, see
// ResetOnceContext), and handed to the subclass by context().
//
// Context needs `static constexpr const char* kKey` and one of the two
// resetOnce overloads.
template <typename Solution, typename Context>
struct ContextGlobalConstraint : GlobalConstraint<Solution> {
    using GlobalConstraint<Solution>::GlobalConstraint;
    // Not copyable: a copy would share the bound context, which only the
    // calculator that built it may move.
    ContextGlobalConstraint(const ContextGlobalConstraint&) = delete;
    ContextGlobalConstraint& operator=(const ContextGlobalConstraint&) = delete;

    const char* shared_context_key() const override { return Context::kKey; }
    std::unique_ptr<SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<Context>();
    }
    void bind_shared_context(SharedConstraintContext& context) override {
        context_ = &shared_context_as<Context>(context);
    }
    bool notified_through_context() const override { return true; }

    void reset(const Solution& solution,
               const std::vector<std::vector<int>>& members_per_unit) override {
        static_assert(detail::ResetsFromMembers<Context, Solution>::value !=
                              detail::ResetsFromSolution<Context, Solution>::value,
                      "the context needs exactly one of resetOnce(const Solution&) and "
                      "resetOnce(const Solution&, const std::vector<std::vector<int>>&)");
        if constexpr (detail::ResetsFromMembers<Context, Solution>::value) {
            context_->resetOnce(solution, members_per_unit);
        } else {
            static_cast<void>(members_per_unit);
            context_->resetOnce(solution);
        }
    }
    // Unreachable: the context hears the changes (notified_through_context).
    void on_unit_changed(const Solution& /*solution*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {
        throw std::logic_error(this->name +
                               ": on_unit_changed is unreachable (the context hears changes)");
    }

protected:
    // The bound context; the component must have been added to an objective.
    Context& context() const {
        assert(context_ != nullptr);
        return *context_;
    }

private:
    Context* context_ = nullptr;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_CONTEXT_GLOBAL_HPP
