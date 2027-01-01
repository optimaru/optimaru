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

// A shared context that several components reset: it rebuilds on the first call after a calculator
// reset and ignores the others. begin_reset() moves `generation`; claim_reset() is true once per
// generation.
struct ResetOnceContext : SharedConstraintContext {
protected:
    bool claim_reset() {
        if (reset_generation_ == generation) return false;
        reset_generation_ = generation;
        return true;
    }

private:
    std::uint64_t reset_generation_ = ~std::uint64_t{0};
};

// The context bound under Context::kKey, as a Context. Throws when another type is bound under that
// key.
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
        std::void_t<decltype(std::declval<Context&>().reset_once(std::declval<const Solution&>()))>>
    : std::true_type {};
template <typename Context, typename Solution>
struct ResetsFromMembers<Context, Solution,
                         std::void_t<decltype(std::declval<Context&>().reset_once(
                                 std::declval<const Solution&>(),
                                 std::declval<const std::vector<std::vector<int>>&>()))>>
    : std::true_type {};
}  // namespace detail

// A global whose cost reads only `Context`, a shared context that hears every change itself, so the
// objective notifies the context and not the component (notified_through_context). The base finds
// or creates the context, resets it and hands it to the subclass by context().
//
// Context needs `static constexpr const char* kKey` and `reset_once(solution)`, or
// `reset_once(solution, members_per_unit)` when it rebuilds from the members (see
// ResetOnceContext).
template <typename Solution, typename Context>
struct ContextGlobalConstraint : GlobalConstraint<Solution> {
    using GlobalConstraint<Solution>::GlobalConstraint;
    // Not copyable: a copy would share the bound context.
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
                      "the context needs exactly one of reset_once(const Solution&) and "
                      "reset_once(const Solution&, const std::vector<std::vector<int>>&)");
        if constexpr (detail::ResetsFromMembers<Context, Solution>::value) {
            context_->reset_once(solution, members_per_unit);
        } else {
            static_cast<void>(members_per_unit);
            context_->reset_once(solution);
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
