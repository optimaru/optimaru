// Tests of the scoring: full and incremental scores, move previews, contexts, constraint assemblies
// and the building blocks of constraints.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/fairness.hpp"
#include "optimaru/score/constraint/geo.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/constraint/occupancy_grid.hpp"
#include "optimaru/score/constraint/run_rows.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/testing/preview_parity.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

void testScoresAgree() {
    std::printf("== ScoreChecks: what counts as the same soft score ==\n");
    using optimaru::scores_agree;
    // A recompute that differs by a few units in the last place at a magnitude of 1e9 is no
    // corruption, though it is above the absolute bound of 1e-6.
    check(scores_agree({-1, -1873706508.692967}, {-1, -1873706508.692969}),
          "a few units in the last place of a large soft score agree");
    check(!scores_agree({-1, -1873706508.0}, {-1, -1873706508.01}),
          "a difference of 0.01 at that size does not");
    check(scores_agree({0, -12.0000004}, {0, -12.0}), "small scores: within 1e-6 agree");
    check(!scores_agree({0, -12.00001}, {0, -12.0}), "small scores: 1e-5 does not");
    check(!scores_agree({1, -12.0}, {0, -12.0}), "hard levels must be equal");
    // +200.1 and -200.1 medium, folded by 1e9, next to a total of 0.
    check(scores_agree({0, 0.000057}, {0, 0.0}, 400.2e9),
          "a residue of large contributions that cancel agrees");
    check(!scores_agree({0, 1.0}, {0, 0.0}, 400.2e9), "a soft unit next to them does not");

    using optimaru::improves;
    check(!improves({0, -69260.76 + 1.5e-11}, {0, -69260.76}), "rounding noise is no improvement");
    check(!improves({0, -12.0}, {0, -12.0}) && !improves({0, -13.0}, {0, -12.0}),
          "neither is the same or a worse score");
    check(improves({0, -69260.76 + 1e-6}, {0, -69260.76}), "a gain of 1e-6 is");
    check(!improves({0, -1.0e13 + 0.01}, {0, -1.0e13}) &&
                  improves({0, -1.0e13 + 1.0}, {0, -1.0e13}),
          "one soft unit is an improvement below a medium level packed into 1e13, its noise is "
          "not");
    check(improves({1, -50.0}, {0, -12.0}) && !improves({0, -12.0}, {1, -50.0}),
          "a better hard level improves whatever the soft score");
}

// DecomposedObjective. Unit = worker, members = its tasks. The delta path, the full re-cost and a
// recompute from scratch must agree at every step of a random walk, with a shaped constraint and a
// global too.
struct TaConflict final : optimaru::UnitConstraint<TaskAssignment> {
    std::vector<std::vector<char>> adj;
    TaConflict(const TaskAssignment& s, double weight)
        : UnitConstraint("conflict", weight, optimaru::Level::Hard),
          adj(s.assignment.size(), std::vector<char>(s.assignment.size(), 0)) {
        for (auto [a, b] : s.conflicts) adj[a][b] = adj[b][a] = 1;
    }
    double cost(const TaskAssignment&, int, const std::vector<int>& members) const override {
        double c = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                if (adj[members[a]][members[b]]) c += 1;
            }
        }
        return c;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const TaskAssignment&, int, const std::vector<int>& members,
                      int entity) const override {
        double c = 0;
        for (int t : members) {
            if (t != entity && adj[entity][t]) c += 1;
        }
        return c;
    }
};

template <bool WithDelta>
struct TaCost final : optimaru::UnitConstraint<TaskAssignment> {
    explicit TaCost(double weight, double exp = 1.0)
        : UnitConstraint(WithDelta ? "cost" : "cost (no delta)", weight, optimaru::Level::Soft) {
        exponent = exp;
    }
    double cost(const TaskAssignment& s, int unit, const std::vector<int>& members) const override {
        double c = 0;
        for (int t : members) c += static_cast<double>(s.cost[t][unit]);
        return c;
    }
    bool supports_delta() const override { return WithDelta; }
    double delta_cost(const TaskAssignment& s, int unit, const std::vector<int>&,
                      int entity) const override {
        return static_cast<double>(s.cost[entity][unit]);
    }
};

struct TaBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    explicit TaBalance(double weight)
        : GlobalConstraint("balance", weight, optimaru::Level::Soft) {}
    std::vector<long> counts;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        for (const auto& m : members_per_unit) counts.push_back(static_cast<long>(m.size()));
    }
    void on_unit_changed(const TaskAssignment&, int unit,
                         const std::vector<int>& members) override {
        counts[unit] = static_cast<long>(members.size());
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const TaskAssignment& s, int unit, const std::vector<int>& members, int,
                           bool) override {
        on_unit_changed(s, unit, members);
    }
    double cost() const override {
        double c = 0;
        for (long n : counts) c += static_cast<double>(n) * static_cast<double>(n);
        return c;
    }
};

// The sum of squared worker loads, kept from joins and leaves alone.
struct TaJoinBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaJoinBalance() : MemberChangeGlobalConstraint("joinBalance", 1.0, optimaru::Level::Soft) {}
    std::vector<long> counts;
    long squares = 0;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
    double cost() const override { return static_cast<double>(squares); }
};

void testMemberChangeGlobalConstraint() {
    std::printf("== MemberChangeGlobalConstraint ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    auto build = [&s] {
        auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        calc->emplace<TaJoinBalance>();
        calc->rebuild(s);
        return calc;
    };
    auto calc = build();
    auto change = [&](int entity, int value) {
        calc->before_assign(entity);
        s.assignment[entity] = value;
        calc->after_assign(entity);
    };

    std::mt19937_64 rng(7);
    bool agrees = true;
    for (int step = 0; step < 2000; ++step) {
        // One draw per statement: the evaluation order of arguments is the compiler's choice.
        const int task = static_cast<int>(rng() % 6);
        // Occasionally unassign, so a leave without a join is exercised.
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        change(task, worker);
        if (!(calc->score() == build()->score())) agrees = false;
    }
    check(agrees, "joins and leaves keep the aggregate equal to a fresh reset, 2000 moves");

    // A batched move, rejected: the inverse writes restore the aggregate. Loads 3, 1, 1, 1 (squares
    // 12) become 1, 2, 2, 1 (squares 10).
    const int loads[6] = {0, 0, 0, 1, 2, 3};
    for (int task = 0; task < 6; ++task) change(task, loads[task]);
    const Score before = calc->score();
    calc->begin_trial();
    calc->begin_batch();
    change(0, 1);
    change(1, 2);
    calc->end_batch();
    check(before == Score{0, -12.0} && calc->score() == Score{0, -10.0} &&
                  calc->score() == build()->score(),
          "... inside a batch too, for a move that changes it");
    calc->begin_rollback();
    calc->begin_batch();
    change(1, 0);
    change(0, 0);
    calc->end_batch();
    calc->end_trial(false);
    check(calc->score() == before, "... and a rolled-back move restores it");

    TaJoinBalance direct;
    check(direct.supports_member_change(), "supports_member_change() is true");
    bool thrown = false;
    try {
        direct.on_unit_changed(s, 0, {});
    } catch (const std::logic_error&) {
        thrown = true;
    }
    check(thrown, "on_unit_changed, which the objective never calls for it, throws");
}

// The squared loads again, with a move between two workers as one on_member_moved call; it counts
// the calls of both kinds.
struct TaMovedBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaMovedBalance() : MemberChangeGlobalConstraint("movedBalance", 1.0, optimaru::Level::Soft) {}
    std::vector<long> counts;
    long squares = 0;
    int changed = 0;
    int moved = 0;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void step(int unit, long by) {
        const long before = counts[unit];
        counts[unit] += by;
        squares += counts[unit] * counts[unit] - before * before;
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        ++changed;
        step(unit, joined ? 1 : -1);
    }
    void on_member_moved(const TaskAssignment&, int, int from_unit,
                         const std::vector<int>& from_members, int to_unit,
                         const std::vector<int>& to_members) override {
        ++moved;
        // Both units' members are up to date when the call comes.
        if (static_cast<long>(from_members.size()) != counts[from_unit] - 1 ||
            static_cast<long>(to_members.size()) != counts[to_unit] + 1) {
            ++stale;
        }
        step(from_unit, -1);
        step(to_unit, 1);
    }
    double cost() const override { return static_cast<double>(squares); }
    int stale = 0;
};

void testMemberMovedHook() {
    std::printf("== MemberChangeGlobalConstraint::on_member_moved ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
    auto owned = std::make_unique<TaMovedBalance>();
    TaMovedBalance& global = *owned;
    calc->add(std::move(owned));
    // The default on_member_moved: a leave, then a join.
    auto plain = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
    plain->emplace<TaJoinBalance>();
    calc->rebuild(s);
    plain->rebuild(s);
    auto change = [&](int entity, int value) {
        calc->before_assign(entity);
        plain->before_assign(entity);
        s.assignment[entity] = value;
        calc->after_assign(entity);
        plain->after_assign(entity);
    };
    std::mt19937_64 rng(11);
    bool agrees = true;
    int moves = 0;
    int lone = 0;
    for (int step = 0; step < 2000; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        const int from = s.assignment[task];
        if (from == worker) continue;
        (from >= 0 && worker >= 0 ? moves : lone) += 1;
        change(task, worker);
        if (!(calc->score() == plain->score())) agrees = false;
    }
    check(agrees && moves > 0 && lone > 0,
          "an override and the default (a leave, then a join) score alike, 2000 changes");
    check(global.moved == moves && global.changed == lone,
          "a move between two units is one on_member_moved; a lone leave or join is one "
          "on_member_changed");
    check(global.stale == 0, "on_member_moved sees both units' members updated");

    // A batched swap between workers 1 and 2, rolled back by the inverse writes: the aggregate is
    // back where it was.
    change(0, 1);
    change(1, 2);
    const Score before = calc->score();
    const int movedBefore = global.moved;
    calc->begin_trial();
    calc->begin_batch();
    change(0, 2);
    change(1, 1);
    calc->end_batch();
    const bool moveAgrees = calc->score() == plain->score();
    calc->begin_rollback();
    calc->begin_batch();
    change(1, 2);
    change(0, 1);
    calc->end_batch();
    calc->end_trial(false);
    check(moveAgrees && global.moved == movedBefore + 4 && calc->score() == before,
          "... inside a batch too, and a rolled-back swap restores it");
}

// The squared loads kept by a shared context that hears every join and leave; two globals read it
// and are sent no change.
struct TaLoadContext final : optimaru::SharedConstraintContext {
    std::vector<long> counts;
    long squares = 0;
    int heard = 0;
    std::uint64_t built = ~std::uint64_t{0};
    void build(const std::vector<std::vector<int>>& members_per_unit) {
        if (built == generation) return;
        built = generation;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        ++heard;
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
};

struct TaContextBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    TaContextBalance(std::string name, bool through, const char* key = "ta.loads")
        : GlobalConstraint(std::move(name), 1.0, optimaru::Level::Soft),
          through(through),
          key(key) {}
    bool through;
    const char* key;
    TaLoadContext* context = nullptr;
    int told = 0;
    const char* shared_context_key() const override { return key; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaLoadContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& shared) override {
        context = static_cast<TaLoadContext*>(&shared);
    }
    bool notified_through_context() const override { return through; }
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        context->build(members_per_unit);
    }
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override { ++told; }
    double cost() const override { return static_cast<double>(context->squares); }
};

// A plain context, which hears nothing itself.
struct TaQuietContext final : optimaru::SharedConstraintContext {};

struct TaQuietReader final : optimaru::GlobalConstraint<TaskAssignment> {
    TaQuietReader() : GlobalConstraint("quiet", 1.0, optimaru::Level::Soft) {}
    const char* shared_context_key() const override { return "ta.quiet"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaQuietContext>();
    }
    bool notified_through_context() const override { return true; }
    void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
    double cost() const override { return 0.0; }
};

// Adds a TaContextBalance and hands back the instance the objective keeps.
TaContextBalance& addBalance(optimaru::DecomposedObjective<TaskAssignment>& calc, std::string name,
                             bool through) {
    auto owned = std::make_unique<TaContextBalance>(std::move(name), through);
    TaContextBalance& kept = *owned;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(owned)));
    return kept;
}

void testContextHearsMemberChanges() {
    std::printf("== SharedConstraintContext::hears_member_changes ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    TaContextBalance& first = addBalance(calc, "first", true);
    TaContextBalance& second = addBalance(calc, "second", true);
    calc.rebuild(s);
    auto fresh = [&s] {
        optimaru::DecomposedObjective<TaskAssignment> other;
        other.emplace<TaJoinBalance>();
        other.rebuild(s);
        return other.score();
    };
    auto change = [&](int entity, int value) {
        calc.before_assign(entity);
        s.assignment[entity] = value;
        calc.after_assign(entity);
    };
    check(first.context == second.context, "the two globals share one context");
    std::mt19937_64 rng(11);
    bool agrees = true;
    int events = 0;
    for (int step = 0; step < 500; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        // The same value again is no change at all.
        if (worker != s.assignment[task])
            events += (s.assignment[task] >= 0 ? 1 : 0) + (worker >= 0 ? 1 : 0);
        change(task, worker);
        const Score once = fresh();
        if (!(calc.score() == Score{0, 2.0 * once.soft})) agrees = false;
    }
    check(agrees, "both globals read the context's total, equal to a fresh reset, 500 moves");
    check(first.context->heard == events,
          "the context hears each join and leave once, not once per global");
    check(first.told == 0 && second.told == 0, "the globals themselves are sent no change");

    // A rolled-back batched move: the context hears the inverse writes too.
    const Score before = calc.score();
    calc.begin_trial();
    calc.begin_batch();
    change(0, (s.assignment[0] + 1) % 4);
    change(1, (s.assignment[1] + 2) % 4);
    calc.end_batch();
    calc.begin_rollback();
    calc.begin_batch();
    change(1, (s.assignment[1] + 2) % 4);
    change(0, (s.assignment[0] + 3) % 4);
    calc.end_batch();
    calc.end_trial(false);
    check(calc.score() == before, "a rolled-back move restores the context's total");

    // Next to a global that is sent its changes, the context still hears each change once.
    optimaru::DecomposedObjective<TaskAssignment> mixed;
    TaContextBalance& listening = addBalance(mixed, "listening", false);
    TaContextBalance& through = addBalance(mixed, "through", true);
    mixed.rebuild(s);
    const int heardBefore = listening.context->heard;
    const int task = 2;
    const int target = (s.assignment[task] + 1) % 4;
    const int moved = (s.assignment[task] >= 0 ? 1 : 0) + 1;
    mixed.before_assign(task);
    s.assignment[task] = target;
    mixed.after_assign(task);
    check(listening.context->heard - heardBefore == moved && listening.told == moved &&
                  through.told == 0,
          "a global that answers false is still told of each unit, the context hears each "
          "change once");

    std::string refusal;
    try {
        optimaru::DecomposedObjective<TaskAssignment> quiet;
        quiet.emplace<TaQuietReader>();
        quiet.rebuild(s);
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("quiet: notified_through_context() needs a shared context") == 0,
          "a global notified through a context that hears nothing is refused at reset");

    refusal.clear();
    try {
        optimaru::DecomposedObjective<TaskAssignment> keyless;
        auto owned = std::make_unique<TaContextBalance>("keyless", true, nullptr);
        keyless.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(owned)));
        keyless.rebuild(s);
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("keyless: notified_through_context() needs a shared context") == 0,
          "... and so is one with no shared context at all");
}

// The same squared loads on optimaru::ContextGlobalConstraint: the base resets once per calculator
// reset and refuses another type under the key.
struct TaResetOnceLoads final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "ta.reset-once";
    std::vector<long> counts;
    long squares = 0;
    int builds = 0;
    std::vector<std::vector<int>> receivedMembers;
    void reset_once(const TaskAssignment&, const std::vector<std::vector<int>>& members_per_unit) {
        if (!claim_reset()) return;
        ++builds;
        receivedMembers = members_per_unit;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
};

struct TaResetOnceBalance final
    : optimaru::ContextGlobalConstraint<TaskAssignment, TaResetOnceLoads> {
    explicit TaResetOnceBalance(std::string name)
        : ContextGlobalConstraint(std::move(name), 1.0, optimaru::Level::Soft) {}
    const TaResetOnceLoads& loads() const { return context(); }
    double cost() const override { return static_cast<double>(context().squares); }
};

// A unit constraint that reads the same context, bound the checked way.
struct TaLoadsReader final : optimaru::UnitConstraint<TaskAssignment> {
    TaLoadsReader() : UnitConstraint("loads reader", 1.0, optimaru::Level::Soft) {}
    const TaResetOnceLoads* loads = nullptr;
    const char* shared_context_key() const override { return TaResetOnceLoads::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaResetOnceLoads>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        loads = &optimaru::shared_context_as<TaResetOnceLoads>(context);
    }
    double cost(const TaskAssignment&, int, const std::vector<int>& members) const override {
        return static_cast<double>(members.size());
    }
};

// A context that rebuilds from the solution alone, under the key of another type.
struct TaSolutionOnly final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "ta.reset-once";
    int builds = 0;
    void reset_once(const TaskAssignment&) {
        if (claim_reset()) ++builds;
    }
    bool hears_member_changes() const override { return true; }
};

struct TaSolutionOnlyReader final
    : optimaru::ContextGlobalConstraint<TaskAssignment, TaSolutionOnly> {
    TaSolutionOnlyReader() : ContextGlobalConstraint("solution-only", 1.0, optimaru::Level::Soft) {}
    int builds() const { return context().builds; }
    double cost() const override { return 0.0; }
};

void testContextGlobalConstraint() {
    std::printf("== optimaru::ContextGlobalConstraint / ResetOnceContext ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    auto first = std::make_unique<TaResetOnceBalance>("first");
    auto second = std::make_unique<TaResetOnceBalance>("second");
    const TaResetOnceBalance& a = *first;
    const TaResetOnceBalance& b = *second;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(first)));
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(second)));
    calc.rebuild(s);
    check(&a.loads() == &b.loads(), "the two globals share one context");
    check(a.loads().builds == 1, "the context is built once for both globals' resets");
    bool sameMembers = a.loads().receivedMembers.size() == 4;
    for (int t = 0; t < 6 && sameMembers; ++t) {
        const auto& members = a.loads().receivedMembers[s.assignment[t]];
        sameMembers = std::find(members.begin(), members.end(), t) != members.end();
    }
    check(sameMembers, "reset_once(solution, members) receives the objective's members");
    calc.rebuild(s);
    check(a.loads().builds == 2, "... and once again on the next calculator reset");

    auto fresh = [&s] {
        optimaru::DecomposedObjective<TaskAssignment> other;
        other.emplace<TaJoinBalance>();
        other.rebuild(s);
        return other.score();
    };
    std::mt19937_64 rng(17);
    bool agrees = true;
    for (int step = 0; step < 300; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        calc.before_assign(task);
        s.assignment[task] = worker;
        calc.after_assign(task);
        if (!(calc.score() == Score{0, 2.0 * fresh().soft})) agrees = false;
    }
    check(agrees, "both globals read the context's total, equal to a fresh reset, 300 moves");

    optimaru::DecomposedObjective<TaskAssignment> plain;
    auto reader = std::make_unique<TaSolutionOnlyReader>();
    const TaSolutionOnlyReader& kept = *reader;
    plain.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(reader)));
    plain.rebuild(s);
    check(kept.builds() == 1, "a context that resets from the solution alone is reset once");

    optimaru::DecomposedObjective<TaskAssignment> mixed;
    auto global = std::make_unique<TaResetOnceBalance>("global");
    auto unit = std::make_unique<TaLoadsReader>();
    const TaResetOnceBalance& keptGlobal = *global;
    const TaLoadsReader& keptUnit = *unit;
    mixed.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(global)));
    mixed.add(std::unique_ptr<optimaru::UnitConstraint<TaskAssignment>>(std::move(unit)));
    mixed.rebuild(s);
    check(keptUnit.loads == &keptGlobal.loads(),
          "a unit constraint bound by shared_context_as reads the global's context");

    std::string refusal;
    optimaru::DecomposedObjective<TaskAssignment> clash;
    clash.emplace<TaSolutionOnlyReader>();
    try {
        // The second component binds when it is added, and is refused there.
        clash.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(
                std::make_unique<TaResetOnceBalance>("clash")));
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("ta.reset-once: the shared context under this key is of another type") == 0,
          "a component whose context type differs under the same key is refused");

    TaResetOnceBalance direct("direct");
    bool thrown = false;
    try {
        direct.on_unit_changed(s, 0, {});
    } catch (const std::logic_error&) {
        thrown = true;
    }
    check(thrown, "on_unit_changed, which the objective never calls for it, throws");
}

void testDecomposedDeltaCalculator() {
    std::printf("== DecomposedObjective (delta path vs fallback vs recompute) ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    auto build = [&s](bool withDelta) {
        auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        calc->add(std::make_unique<TaConflict>(s, 2.0));
        if (withDelta) {
            calc->emplace<TaCost<true>>(1.0, /*exponent=*/1.0);
            calc->emplace<TaCost<true>>(0.5, /*exponent=*/2.0);  // shaped, still delta
        } else {
            calc->emplace<TaCost<false>>(1.0, 1.0);
            calc->emplace<TaCost<false>>(0.5, 2.0);
        }
        calc->emplace<TaBalance>(0.25);
        return calc;
    };

    auto delta = build(true);
    auto fallback = build(false);
    delta->rebuild(s);
    fallback->rebuild(s);

    std::mt19937_64 rng(42);
    bool scores_agree = true;
    bool totalsAgree = true;
    for (int step = 0; step < 3000; ++step) {
        const int t = static_cast<int>(rng() % 6);
        // Occasionally unassign, so join/leave of the -1 "unit" is exercised.
        const int w = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        delta->before_assign(t);
        fallback->before_assign(t);
        s.assignment[t] = w;
        delta->after_assign(t);
        fallback->after_assign(t);

        const Score ds = delta->score();
        if (!(ds == fallback->score())) scores_agree = false;
        auto fresh = build(true);
        fresh->rebuild(s);
        if (!(ds == fresh->score())) scores_agree = false;

        if (step % 500 == 0) {
            const auto a = delta->constraint_totals();
            const auto b = fresh->constraint_totals();
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::abs(a[i].cost - b[i].cost) > 1e-9) totalsAgree = false;
            }
        }
    }
    check(scores_agree, "delta path == full-re-cost fallback == fresh recompute, 3000 moves");
    check(totalsAgree, "constraintTotals stay exact on the delta path");

    // A rejected composite move: fallback constraints come back from their snapshot, delta and
    // global state from the inverse writes.
    const Score beforeTrial = fallback->score();
    const int old0 = s.assignment[0];
    const int old1 = s.assignment[1];
    auto change = [&](int entity, int value) {
        fallback->before_assign(entity);
        s.assignment[entity] = value;
        fallback->after_assign(entity);
    };
    fallback->begin_trial();
    fallback->begin_batch();
    change(0, (old0 + 1) % 4);
    change(1, (old1 + 2) % 4);
    fallback->end_batch();
    auto candidateFresh = build(false);
    candidateFresh->rebuild(s);
    check(fallback->score() == candidateFresh->score(),
          "batched composite move == fresh recompute");

    fallback->begin_rollback();
    fallback->begin_batch();
    change(1, old1);
    change(0, old0);
    fallback->end_batch();
    fallback->end_trial(false);
    check(fallback->score() == beforeTrial,
          "rejected composite move restores the exact pre-move score");

    // An all-delta assembly: the unit cells come back from the snapshot.
    const Score beforeDeltaTrial = delta->score();
    auto deltaChange = [&](int entity, int value) {
        delta->before_assign(entity);
        s.assignment[entity] = value;
        delta->after_assign(entity);
    };
    delta->begin_trial();
    delta->begin_batch();
    deltaChange(0, (old0 + 1) % 4);
    deltaChange(1, (old1 + 2) % 4);
    delta->end_batch();
    delta->begin_rollback();
    delta->begin_batch();
    deltaChange(1, old1);
    deltaChange(0, old0);
    delta->end_batch();
    delta->end_trial(false);
    check(delta->score() == beforeDeltaTrial,
          "all-delta rejected move restores the exact pre-move score");
}

// DecomposedObjective: sequence move previews. Every move kind on a three-route TSP must preview
// the score it gets when applied. A global without the preview contract must switch previews off
// for the whole assembly.
struct TspRouteLength final : optimaru::UnitConstraint<TspSolution> {
    TspRouteLength() : UnitConstraint("routeLength", 1.0, optimaru::Level::Soft) {}
    double cost(const TspSolution& s, int, const std::vector<int>& members) const override {
        return routeLength(s, members);
    }
};

// Longest route across the fleet, with the per-route lengths kept so a preview can take the maximum
// again.
struct TspLongestRoute final : optimaru::GlobalConstraint<TspSolution> {
    explicit TspLongestRoute(bool previews)
        : GlobalConstraint("longestRoute", 1.0, optimaru::Level::Soft), previews_(previews) {}
    void reset(const TspSolution& s, const std::vector<std::vector<int>>& members) override {
        lengths_.clear();
        for (const auto& m : members) lengths_.push_back(routeLength(s, m));
    }
    void on_unit_changed(const TspSolution& s, int unit, const std::vector<int>& members) override {
        lengths_[unit] = routeLength(s, members);
    }
    double cost() const override { return *std::max_element(lengths_.begin(), lengths_.end()); }
    bool supports_preview() const override { return previews_; }
    double preview_cost(const TspSolution& s, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        double longest = 0.0;
        for (std::size_t u = 0; u < lengths_.size(); ++u) {
            double length = lengths_[u];
            for (int i = 0; i < count; ++i)
                if (changes[i].unit == static_cast<int>(u))
                    length = routeLength(s, *changes[i].members);
            longest = std::max(longest, length);
        }
        return longest;
    }
    bool previews_;
    std::vector<double> lengths_;
};

// The piecewise form of the same two costs (UnitConstraint::piecewise_cost): per-route prefix sums
// of the legs, forward and reversed, in one shared context, so a preview is O(pieces).
struct TspSumsContext final : optimaru::SharedConstraintContext {
    const TspSolution* solution = nullptr;
    std::vector<std::vector<double>> cumDist,
            cumRevDist;  // internal legs, index k = first k cities
    int refreshes = 0;

    void prepare(const TspSolution& s) {
        if (solution == &s && preparedGeneration == generation) return;
        solution = &s;
        preparedGeneration = generation;
        cumDist.assign(s.routes.size(), {});
        cumRevDist.assign(s.routes.size(), {});
    }
    void on_list_changed(int list) override {
        if (solution == nullptr) return;
        ++refreshes;
        const std::vector<int>& route = solution->routes[static_cast<std::size_t>(list)];
        std::vector<double>& fwd = cumDist[static_cast<std::size_t>(list)];
        std::vector<double>& rev = cumRevDist[static_cast<std::size_t>(list)];
        fwd.assign(route.size() + 1, 0.0);
        rev.assign(route.size() + 1, 0.0);
        for (std::size_t k = 1; k < route.size(); ++k) {
            fwd[k + 1] = fwd[k] + dist(*solution, route[k - 1], route[k]);
            rev[k + 1] = rev[k] + dist(*solution, route[k], route[k - 1]);
        }
    }
    // Closed-tour length of a route made of `pieces`.
    double lengthOf(const optimaru::ListPiece* pieces, int count) const {
        double total = 0.0;
        int first = -1, previous = -1, cities = 0;
        for (int i = 0; i < count; ++i) {
            const optimaru::ListPiece& piece = pieces[i];
            if (piece.size() <= 0) continue;
            int head, tail;
            if (piece.detached()) {
                head = tail = piece.begin;
            } else {
                const std::vector<int>& route =
                        solution->routes[static_cast<std::size_t>(piece.list)];
                head = route[static_cast<std::size_t>(piece.reversed ? piece.end - 1
                                                                     : piece.begin)];
                tail = route[static_cast<std::size_t>(piece.reversed ? piece.begin
                                                                     : piece.end - 1)];
                const std::vector<double>& sums =
                        piece.reversed ? cumRevDist[piece.list] : cumDist[piece.list];
                total += sums[static_cast<std::size_t>(piece.end)] -
                         sums[static_cast<std::size_t>(piece.begin + 1)];
            }
            if (previous >= 0) total += dist(*solution, previous, head);
            if (first < 0) first = head;
            previous = tail;
            cities += piece.size();
        }
        if (cities < 2) return 0.0;
        return total + dist(*solution, previous, first);
    }
    std::uint64_t preparedGeneration = 0;
};

struct TspRouteLengthSums final : optimaru::UnitConstraint<TspSolution> {
    explicit TspRouteLengthSums(bool piecewise = true)
        : UnitConstraint("routeLength", 1.0, optimaru::Level::Soft), piecewise_(piecewise) {}
    const char* shared_context_key() const override { return "tsp.sums"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TspSumsContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& c) override {
        sums_ = static_cast<TspSumsContext*>(&c);
    }
    void on_reset(const TspSolution& s) override { sums_->prepare(s); }
    double cost(const TspSolution& s, int, const std::vector<int>& members) const override {
        ++costCalls;
        return routeLength(s, members);
    }
    bool supports_piecewise_preview() const override { return piecewise_; }
    bool piecewise_cost(const TspSolution&, int, const optimaru::ListPiece* pieces, int count,
                        double& out) const override {
        ++piecewiseCalls;
        out = sums_->lengthOf(pieces, count);
        return true;
    }
    bool piecewise_;
    TspSumsContext* sums_ = nullptr;
    mutable int costCalls = 0;
    mutable int piecewiseCalls = 0;
};

struct TspLongestRouteSums final : optimaru::GlobalConstraint<TspSolution> {
    TspLongestRouteSums() : GlobalConstraint("longestRoute", 1.0, optimaru::Level::Soft) {}
    const char* shared_context_key() const override { return "tsp.sums"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TspSumsContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& c) override {
        sums_ = static_cast<TspSumsContext*>(&c);
    }
    void reset(const TspSolution& s, const std::vector<std::vector<int>>& members) override {
        sums_->prepare(s);
        lengths_.clear();
        for (const auto& m : members) lengths_.push_back(routeLength(s, m));
    }
    void on_unit_changed(const TspSolution& s, int unit, const std::vector<int>& members) override {
        lengths_[unit] = routeLength(s, members);
    }
    double cost() const override { return *std::max_element(lengths_.begin(), lengths_.end()); }
    bool supports_preview() const override { return true; }
    double preview_cost(const TspSolution& s, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        ++materializedCalls;
        return longest(changes, count, [&](const optimaru::PreviewedUnit& c) {
            return routeLength(s, *c.members);
        });
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const TspSolution&, const optimaru::PreviewedUnit* changes,
                                int count, double& out) const override {
        ++piecewiseCalls;
        out = longest(changes, count, [&](const optimaru::PreviewedUnit& c) {
            return sums_->lengthOf(c.pieces, c.piece_count);
        });
        return true;
    }
    template <typename LengthOf>
    double longest(const optimaru::PreviewedUnit* changes, int count, LengthOf&& lengthOf) const {
        double result = 0.0;
        for (std::size_t u = 0; u < lengths_.size(); ++u) {
            double length = lengths_[u];
            for (int i = 0; i < count; ++i)
                if (changes[i].unit == static_cast<int>(u)) length = lengthOf(changes[i]);
            result = std::max(result, length);
        }
        return result;
    }
    TspSumsContext* sums_ = nullptr;
    std::vector<double> lengths_;
    mutable int materializedCalls = 0;
    mutable int piecewiseCalls = 0;
};

void testDecomposedPiecewisePreviews() {
    std::printf("== DecomposedObjective: piecewise sequence previews ==\n");
    TspSolution s = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) s.routes[c % 3].push_back(c);
    // The same seed with the piecewise contract on and off: both agree with the applied score, and
    // the piecewise run never calls cost() for a preview.
    struct Run {
        optimaru::testing::PreviewParity parity;
        int costCalls = 0, piecewiseUnit = 0, piecewiseGlobal = 0, materializedGlobal = 0;
    };
    auto run = [&](bool piecewise) {
        optimaru::DecomposedObjective<TspSolution> calculator;
        auto unitOwned = std::make_unique<TspRouteLengthSums>(piecewise);
        auto globalOwned = std::make_unique<TspLongestRouteSums>();
        TspRouteLengthSums* unit = unitOwned.get();
        TspLongestRouteSums* global = globalOwned.get();
        calculator.add(std::move(unitOwned));
        calculator.add(std::move(globalOwned));
        optimaru::Editor<TspSolution> editor(s, calculator);
        Run result;
        result.parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/23, 3000);
        result.costCalls = unit->costCalls;
        result.piecewiseUnit = unit->piecewiseCalls;
        result.piecewiseGlobal = global->piecewiseCalls;
        result.materializedGlobal = global->materializedCalls;
        return result;
    };
    {
        const Run on = run(true);
        const Run off = run(false);
        std::printf(
                "    %d moves checked, %d previewed, %d declined; %d piecewise unit answers, "
                "%d piecewise global answers, %d materialized global answers; cost() calls "
                "%d piecewise vs %d materialized\n",
                on.parity.checked, on.parity.previewed, on.parity.declined, on.piecewiseUnit,
                on.piecewiseGlobal, on.materializedGlobal, on.costCalls, off.costCalls);
        check(on.parity.all_equal() && on.parity.declined == 0 && on.parity.previewed > 1500,
              "piecewise unit + piecewise global: every preview equals the applied score");
        check(on.piecewiseUnit >= on.parity.previewed &&
                      on.piecewiseGlobal == on.parity.previewed && on.materializedGlobal == 0,
              "an all-piecewise assembly never materializes a candidate route");
        check(off.parity.all_equal() && off.parity.checked == on.parity.checked &&
                      off.costCalls - on.costCalls >= on.parity.previewed,
              "piecewise previews do not call cost(); the materialized path does, once per "
              "previewed list");
    }
    {
        // The shared context prepared by a global alone: the calculator must refresh it only after
        // every constraint's reset, so that it has the solution.
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        calculator.emplace<TspLongestRouteSums>();
        optimaru::Editor<TspSolution> editor(s, calculator);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/31, 1500);
        check(parity.all_equal() && parity.declined == 0 && parity.previewed > 500,
              "a context prepared by a global alone: every preview equals the applied score");
    }
    {
        // Piecewise unit beside a global that needs the written-out routes: each gets its own form.
        optimaru::DecomposedObjective<TspSolution> calculator;
        auto unitOwned = std::make_unique<TspRouteLengthSums>();
        TspRouteLengthSums* unit = unitOwned.get();
        calculator.add(std::move(unitOwned));
        calculator.emplace<TspLongestRoute>(/*previews=*/true);
        optimaru::Editor<TspSolution> editor(s, calculator);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/29, 2000);
        check(parity.all_equal() && parity.declined == 0 &&
                      unit->piecewiseCalls >= parity.previewed,
              "piecewise unit + materializing global: every preview equals the applied score");
    }
}

// Weight 0: a constraint that is off costs a move nothing. The costs of TaCost and TaJoinBalance,
// counting what the objective asks of them.
template <bool WithDelta>
struct TaCountedCost final : optimaru::UnitConstraint<TaskAssignment> {
    explicit TaCountedCost(double weight)
        : UnitConstraint(WithDelta ? "counted cost" : "counted cost (no delta)", weight,
                         optimaru::Level::Soft) {}
    double cost(const TaskAssignment& s, int unit, const std::vector<int>& members) const override {
        ++costCalls;
        double c = 0;
        for (int t : members) c += static_cast<double>(s.cost[t][unit]);
        return c;
    }
    bool supports_delta() const override { return WithDelta; }
    double delta_cost(const TaskAssignment& s, int unit, const std::vector<int>&,
                      int entity) const override {
        ++deltaCalls;
        return static_cast<double>(s.cost[entity][unit]);
    }
    mutable long costCalls = 0;
    mutable long deltaCalls = 0;
};

struct TaCountedBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaCountedBalance(const char* name, double weight, bool idle)
        : MemberChangeGlobalConstraint(name, weight, optimaru::Level::Soft), idle(idle) {}
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        ++resets;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        ++changes;
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
    double cost() const override { return static_cast<double>(squares); }
    bool idle_at_weight_zero() const override { return idle; }
    bool idle;
    std::vector<long> counts;
    long squares = 0;
    long resets = 0;
    long changes = 0;
};

// The balance without the member-change fast path: it is sent on_unit_changed, at a batch end for
// the units the batch touched.
struct TaCountedUnitBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    explicit TaCountedUnitBalance(double weight)
        : GlobalConstraint("idle unit balance", weight, optimaru::Level::Soft) {}
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        ++resets;
        counts.clear();
        for (const auto& m : members_per_unit) counts.push_back(static_cast<long>(m.size()));
    }
    void on_unit_changed(const TaskAssignment&, int unit,
                         const std::vector<int>& members) override {
        ++changes;
        counts[unit] = static_cast<long>(members.size());
    }
    double cost() const override {
        ++costCalls;
        double c = 0;
        for (long n : counts) c += static_cast<double>(n) * static_cast<double>(n);
        return c;
    }
    bool idle_at_weight_zero() const override { return true; }
    std::vector<long> counts;
    long resets = 0;
    long changes = 0;
    mutable long costCalls = 0;
};

void testWeightZeroIsLeftOutOfTheMoves() {
    std::printf("== DecomposedObjective: weight 0 is left out of the moves ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    struct Assembly {
        std::unique_ptr<optimaru::DecomposedObjective<TaskAssignment>> calc;
        TaCountedCost<true>* delta = nullptr;
        TaCountedCost<false>* recost = nullptr;
        TaCountedBalance* idle = nullptr;
        TaCountedBalance* notified = nullptr;
        TaCountedUnitBalance* idleUnit = nullptr;
    };
    // Three weighted constraints (a delta, a full re-cost, a global), with or without four picks at
    // weight 0 between them.
    auto build = [&s](bool withZeros) {
        Assembly a;
        a.calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        a.calc->add(std::make_unique<TaConflict>(s, 2.0));
        if (withZeros) {
            auto delta = std::make_unique<TaCountedCost<true>>(0.0);
            auto recost = std::make_unique<TaCountedCost<false>>(0.0);
            a.delta = delta.get();
            a.recost = recost.get();
            a.calc->add(std::move(delta));
            a.calc->add(std::move(recost));
        }
        a.calc->emplace<TaCost<false>>(0.5, /*exponent=*/2.0);
        if (withZeros) {
            auto idle = std::make_unique<TaCountedBalance>("idle balance", 0.0, true);
            auto notified = std::make_unique<TaCountedBalance>("notified balance", 0.0, false);
            auto idleUnit = std::make_unique<TaCountedUnitBalance>(0.0);
            a.idle = idle.get();
            a.notified = notified.get();
            a.idleUnit = idleUnit.get();
            a.calc->add(std::move(idle));
            a.calc->add(std::move(notified));
            a.calc->add(std::move(idleUnit));
        }
        a.calc->emplace<TaBalance>(0.25);
        a.calc->rebuild(s);
        return a;
    };
    Assembly zeros = build(true);
    Assembly plain = build(false);
    const long deltaCostsAtReset = zeros.delta->costCalls;
    const long recostCostsAtReset = zeros.recost->costCalls;
    check(deltaCostsAtReset > 0 && recostCostsAtReset > 0 && zeros.idle->resets == 1,
          "a reset costs every constraint, the ones at weight 0 included");

    auto change = [&](int entity, int value) {
        zeros.calc->before_assign(entity);
        plain.calc->before_assign(entity);
        s.assignment[entity] = value;
        zeros.calc->after_assign(entity);
        plain.calc->after_assign(entity);
    };
    std::mt19937_64 rng(11);
    bool same = true;
    for (int step = 0; step < 2000; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        change(task, worker);
        if (!(zeros.calc->score() == plain.calc->score())) same = false;
    }
    check(same, "the score is the weighted constraints' alone, bit for bit, 2000 moves");

    // A batched move and its rollback, which needs the trial snapshot.
    const Score before = zeros.calc->score();
    const int old0 = s.assignment[0];
    const int old1 = s.assignment[1];
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->begin_trial();
        calc->begin_batch();
    }
    change(0, (old0 + 2) % 4);
    change(1, (old1 + 3) % 4);
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) calc->end_batch();
    const bool batched = zeros.calc->score() == plain.calc->score();
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->begin_rollback();
        calc->begin_batch();
    }
    change(1, old1);
    change(0, old0);
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->end_batch();
        calc->end_trial(false);
    }
    check(batched && zeros.calc->score() == before && plain.calc->score() == before,
          "... through a batched move and its rollback too");

    check(zeros.delta->deltaCalls == 0 && zeros.delta->costCalls == deltaCostsAtReset &&
                  zeros.recost->deltaCalls == 0 && zeros.recost->costCalls == recostCostsAtReset,
          "no move asks a unit constraint at weight 0, with the delta contract or without");
    check(zeros.idle->changes == 0 && zeros.idle->resets == 1 && zeros.idleUnit->changes == 0 &&
                  zeros.idleUnit->resets == 1 && zeros.idleUnit->costCalls == 0,
          "... nor a global that is idle at weight 0, on the member-change path or the unit one, "
          "and no score asks its cost()");
    check(zeros.notified->changes > 0,
          "... while a global at weight 0 that is not idle is sent every change");

    // Every raw cost reported after those moves is the current assignment's.
    Assembly fresh = build(true);
    const auto reported = zeros.calc->constraint_costs();
    const auto expected = fresh.calc->constraint_costs();
    bool costsEqual = reported.size() == expected.size();
    for (std::size_t i = 0; costsEqual && i < reported.size(); ++i) {
        costsEqual = reported[i].name == expected[i].name &&
                     reported[i].unit_costs == expected[i].unit_costs;
    }
    check(costsEqual, "constraint_costs() reports the raw costs of the current assignment");
    check(zeros.delta->costCalls > deltaCostsAtReset &&
                  zeros.recost->costCalls > recostCostsAtReset && zeros.idle->resets == 2 &&
                  zeros.idleUnit->resets == 2,
          "... by costing there what the moves left out");
    const auto totals = zeros.calc->constraint_totals();
    const auto freshTotals = fresh.calc->constraint_totals();
    bool totalsEqual = totals.size() == freshTotals.size();
    for (std::size_t i = 0; totalsEqual && i < totals.size(); ++i) {
        totalsEqual = totals[i].cost == freshTotals[i].cost;
    }
    check(totalsEqual, "constraint_totals() agrees with a fresh reset");

    // A weight given later counts from the next reset on.
    zeros.delta->weight = 1.0;
    zeros.idle->weight = 1.0;
    zeros.calc->rebuild(s);
    change(0, (old0 + 1) % 4);
    check(zeros.delta->deltaCalls > 0 && zeros.idle->changes > 0,
          "with a weight again, both take part in the moves after the next reset");

    // Sequence shape: a list edit does not cost a unit constraint at weight 0 either.
    TspSolution tsp = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) tsp.routes[c % 3].push_back(c);
    TspRouteLengthSums* off = nullptr;
    auto buildRoutes = [&tsp, &off](optimaru::DecomposedObjective<TspSolution>& routes) {
        routes.emplace<TspRouteLength>();
        auto owned = std::make_unique<TspRouteLengthSums>(/*piecewise=*/false);
        owned->weight = 0.0;
        off = owned.get();
        routes.add(std::move(owned));
        routes.rebuild(tsp);
    };
    optimaru::DecomposedObjective<TspSolution> routes;
    buildRoutes(routes);
    TspRouteLengthSums* const offOfRoutes = off;
    const int costsAtReset = offOfRoutes->costCalls;
    // The last city of route 0 goes to the end of route 1: previewed, then applied.
    Score previewed{};
    const bool served =
            routes.preview_segment_move(0, static_cast<int>(tsp.routes[0].size()) - 1, 1, 1,
                                        static_cast<int>(tsp.routes[1].size()), previewed);
    routes.before_list_edit(0);
    routes.before_list_edit(1);
    tsp.routes[1].push_back(tsp.routes[0].back());
    tsp.routes[0].pop_back();
    routes.after_list_edit(0);
    routes.after_list_edit(1);
    optimaru::DecomposedObjective<TspSolution> freshRoutes;
    buildRoutes(freshRoutes);
    check(offOfRoutes->costCalls == costsAtReset && routes.score() == freshRoutes.score(),
          "a list edit leaves a unit constraint at weight 0 out as well");
    check(served && previewed == routes.score(), "... and so did the preview of that edit");
    check(routes.constraint_costs()[1].unit_costs == freshRoutes.constraint_costs()[1].unit_costs &&
                  offOfRoutes->costCalls == costsAtReset + 3,
          "... and constraint_costs() costs it on the current lists");
}

void testDecomposedListPreviews() {
    std::printf("== DecomposedObjective: sequence move previews ==\n");
    TspSolution s = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) s.routes[c % 3].push_back(c);

    auto run = [&](bool globalPreviews, int trials) {
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        calculator.emplace<TspLongestRoute>(globalPreviews);
        optimaru::Editor<TspSolution> editor(s, calculator);
        return optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/17, trials);
    };
    const optimaru::testing::PreviewParity served = run(true, 3000);
    std::printf("    %d moves checked, %d previewed, %d declined\n", served.checked,
                served.previewed, served.declined);
    check(served.all_equal() && served.declined == 0 && served.previewed > 1500,
          "unit + previewing global: every preview equals the applied score");
    const optimaru::testing::PreviewParity declined = run(false, 300);
    check(declined.previewed == 0 && declined.declined > 0,
          "a global without the preview contract declines every preview");
    {
        // has_previews(): false until the solution is set, false with a previewless global at a
        // non-zero weight, true once that global weighs nothing.
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        auto previewless = std::make_unique<TspLongestRoute>(/*previews=*/false);
        TspLongestRoute* global = previewless.get();
        calculator.add(std::move(previewless));
        check(!calculator.has_previews(), "supportsPreviews() is false before the solution is set");
        calculator.rebuild(s);
        check(!calculator.has_previews(),
              "supportsPreviews() is false with a weighted global that cannot preview");
        global->weight = 0.0;
        calculator.rebuild(s);
        check(calculator.has_previews(),
              "supportsPreviews() is true once that global weighs nothing");
    }
}

// ConstraintAssembly: restate the cost function by name. An edit must reach the right component,
// the result must score like the same assembly built by hand, and an unknown name must throw.
void testConstraintAssembly() {
    std::printf("== ConstraintAssembly (named, chained cost-function edits) ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    // The domain's "defaults", as a factory would return them.
    auto defaults = [&s] {
        optimaru::ConstraintAssembly<TaskAssignment> assembly;
        assembly.add(std::make_unique<TaConflict>(s, 2.0));
        assembly.emplace<TaCost<true>>(1.0, /*exponent=*/1.0);
        assembly.emplace<TaBalance>(0.25);
        return assembly;
    };

    check(defaults().size() == 3, "the factory hands back every default component");
    check(defaults().contains("conflict") && defaults().contains("balance"),
          "components are addressable by the names they carry");

    // Named edits == the same assembly built by hand, scored on one solution.
    auto scoreOf = [&s](optimaru::ConstraintAssembly<TaskAssignment> assembly) {
        optimaru::DecomposedObjective<TaskAssignment> calc;
        assembly.into(calc);
        calc.rebuild(s);
        return calc.score();
    };

    optimaru::ConstraintAssembly<TaskAssignment> byHand;
    byHand.add(std::make_unique<TaConflict>(s, 5.0));  // conflict re-weighted
    byHand.emplace<TaBalance>(0.25);                   // cost dropped
    check(scoreOf(defaults().weight("conflict", 5.0).drop("cost")) == scoreOf(std::move(byHand)),
          "weight() + drop() == the same assembly listed by hand");

    // only() keeps exactly what it names.
    auto isolated = defaults().only({"balance"});
    check(isolated.size() == 1 && isolated.contains("balance"),
          "only() keeps just the named components");

    // add() replaces by name rather than double-counting.
    auto replaced = defaults();
    replaced.add(std::make_unique<TaConflict>(s, 9.0));
    check(replaced.size() == 3, "add() of an existing name replaces instead of appending");

    // A level flip is a word, not a make_unique dance.
    auto flipped = defaults().soft("conflict");
    optimaru::DecomposedObjective<TaskAssignment> flippedCalc;
    flipped.into(flippedCalc);
    flippedCalc.rebuild(s);
    check(flippedCalc.score().hard == 0,
          "soft() empties the hard level of a formerly hard constraint");

    // Typos must not silently leave the cost function unchanged.
    int threw = 0;
    for (auto&& edit : {std::function<void()>([&] { defaults().weight("conflcit", 1.0); }),
                        std::function<void()>([&] { defaults().drop("nope"); }),
                        std::function<void()>([&] { defaults().only({"balance", "nope"}); })}) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == 3, "an unknown constraint name throws on weight/drop/only");

    // A name held several times is ambiguous, so every by-name edit and lookup throws.
    auto repeated = [&] { return defaults().add_instance(std::make_unique<TaConflict>(s, 3.0)); };
    check(repeated().size() == 4 && repeated().instance_count("conflict") == 2 &&
                  repeated().instance_count("cost") == 1 && repeated().instance_count("nope") == 0,
          "instance_count() counts the instances of a name");
    const std::vector<std::function<void()>> ambiguous = {
            [&] { repeated().weight("conflict", 0.0); },
            [&] { repeated().level("conflict", optimaru::Level::Soft); },
            [&] { repeated().hard("conflict"); },
            [&] { repeated().soft("conflict"); },
            [&] { repeated().exponent("conflict", 2.0); },
            [&] { repeated().offset("conflict", 1.0); },
            [&] { repeated().clip("conflict", false); },
            [&] { repeated().find("conflict"); },
            [&] { repeated().drop("conflict"); },
            [&] { repeated().add(std::make_unique<TaConflict>(s, 9.0)); },
    };
    threw = 0;
    for (const auto& edit : ambiguous) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == static_cast<int>(ambiguous.size()),
          "a by-name edit or lookup of a name held several times throws");

    // The instance overloads say which one (from 0, in the order added).
    check(repeated().find("conflict", 0)->weight == 2.0 &&
                  repeated().find("conflict", 1)->weight == 3.0 &&
                  repeated().find("conflict", 2) == nullptr &&
                  repeated().find("nope", 0) == nullptr,
          "find(name, instance) reads one instance, nullptr past the last");
    check(scoreOf(repeated().weight("conflict", 1, 0.0)) == scoreOf(defaults()),
          "weight(name, 1, 0) takes the second instance out of the score");
    check(scoreOf(repeated().weight("conflict", 0, 5.0).drop("conflict", 1)) ==
                  scoreOf(defaults().weight("conflict", 5.0)),
          "weight(name, 0, w) + drop(name, 1) == the single instance re-weighted");
    check(scoreOf(repeated().soft("conflict", 0).soft("conflict", 1)).hard == 0,
          "soft(name, instance) flips each instance");
    auto knobs = repeated()
                         .soft("conflict", 0)
                         .level("conflict", 1, optimaru::Level::Soft)
                         .hard("conflict", 1)
                         .clip("conflict", 1, false)
                         .exponent("conflict", 1, 2.0)
                         .offset("conflict", 0, 1.0);
    const optimaru::ConstraintMetadata& first = *knobs.find("conflict", 0);
    const optimaru::ConstraintMetadata& other = *knobs.find("conflict", 1);
    check(first.level == optimaru::Level::Soft && first.clip && first.exponent == 1.0 &&
                  first.offset == 1.0 && other.level == optimaru::Level::Hard && !other.clip &&
                  other.exponent == 2.0 && other.offset == 0.0,
          "level / hard / clip / exponent / offset by instance leave the other instance alone");
    auto second = repeated().drop("conflict", 0);
    check(second.instance_count("conflict") == 1 && second.find("conflict")->weight == 3.0,
          "after drop(name, 0) the name is unambiguous again and names the former second");
    auto none = repeated().drop_all("conflict");
    check(none.size() == 2 && !none.contains("conflict"), "drop_all() removes every instance");
    check(repeated().only({"conflict"}).size() == 2, "only() keeps every instance of a name");
    threw = 0;
    for (auto&& edit : {std::function<void()>([&] { repeated().weight("conflict", 2, 1.0); }),
                        std::function<void()>([&] { repeated().drop("conflict", 2); }),
                        std::function<void()>([&] { repeated().weight("nope", 0, 1.0); }),
                        std::function<void()>([&] { repeated().drop_all("nope"); })}) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == 4, "an instance or a name the assembly does not hold throws");

    // into() spends the assembly: the components moved out.
    auto spent = defaults();
    optimaru::DecomposedObjective<TaskAssignment> sink;
    spent.into(sink);
    check(spent.empty(), "into() leaves the assembly empty");
    std::printf("\n");
}

void testHardMediumSoftScore() {
    std::printf("== HardMediumSoftScore ==\n");
    using optimaru::HardMediumSoftScore;
    using optimaru::kNoLevelFloor;
    const optimaru::MediumFold fold = optimaru::MediumFold::into_soft(1e9);
    const double inf = std::numeric_limits<double>::infinity();

    check(HardMediumSoftScore{0, -1, 0} < HardMediumSoftScore{0, 0, -99} &&
                  HardMediumSoftScore{-1, 0, 0} < HardMediumSoftScore{0, -99, -99} &&
                  HardMediumSoftScore{0, 0, -2} < HardMediumSoftScore{0, 0, -1},
          "hard dominates medium, medium dominates soft");
    check(HardMediumSoftScore{0, -5, -7}.feasible() && !HardMediumSoftScore{-1, 0, 0}.feasible(),
          "feasible when hard >= 0");
    check(HardMediumSoftScore{-1, -20, -300}.str() == "-1hard/-20medium/-300soft", "str()");
    check(HardMediumSoftScore{0, 0, 0} < HardMediumSoftScore::unreachable(),
          "unreachable() is above the best score");

    const HardMediumSoftScore score{-2, -3, -45};
    const Score engine = optimaru::to_engine_score(fold, score);
    check(engine == Score{-2, -3e9 - 45}, "to_engine_score folds medium into soft");
    check(optimaru::from_engine_score(fold, engine) == score, "from_engine_score is its inverse");

    const Score firstFeasible =
            optimaru::to_engine_score_limit(fold, {0, kNoLevelFloor, kNoLevelFloor});
    check(firstFeasible == Score{0, -inf}, "a limit with no floor compares the hard level only");
    check(optimaru::to_engine_score(fold, {0, -9000000, -999999999}) >= firstFeasible &&
                  !(optimaru::to_engine_score(fold, {-1, 0, 0}) >= firstFeasible),
          "every feasible score reaches it, no infeasible one does");
    check(optimaru::to_engine_score_limit(fold, {0, kNoLevelFloor, 0}).soft == -inf &&
                  optimaru::to_engine_score_limit(fold, {0, 0, kNoLevelFloor}).soft == -inf,
          "no floor on either lower level lifts the whole soft side");
    check(optimaru::to_engine_score_limit(fold, score) == engine,
          "any other limit folds like a score");

    auto refused = [&engine](const optimaru::MediumFold& other) {
        try {
            optimaru::from_engine_score(other, engine);
        } catch (const std::logic_error&) {
            return true;
        }
        return false;
    };
    check(refused(optimaru::MediumFold::none()) &&
                  refused(optimaru::MediumFold::below_hard(1000)) &&
                  refused(optimaru::MediumFold::into_soft(1.5)) &&
                  refused(optimaru::MediumFold::into_soft(1e19)),
          "from_engine_score refuses a fold that is not into_soft with a whole-number unit");
    const HardMediumSoftScore softOnly{0, 0, -7};
    check(optimaru::from_engine_score(fold, optimaru::to_engine_score(fold, softOnly)) == softOnly,
          "... and decodes a score with no medium part");
}

// GlobalConstraint::raw_source: totals a shared context keeps current, read straight from it at
// score time.
struct TaSourceContext final : optimaru::SharedConstraintContext {
    static constexpr const char* kKey = "ta.sources";
    std::vector<std::int64_t> counts;
    std::int64_t squares = 0;  // sum of count^2
    std::int64_t used = 0;     // units with any member
    std::int64_t scaled = 0;   // squares * scale
    std::int64_t scale = 1;
    std::int64_t squares_after = 0, used_after = 0, scaled_after = 0;  // preview_moves
    int previews = 0;
    std::uint64_t built = ~std::uint64_t{0};
    void build(const std::vector<std::vector<int>>& members_per_unit) {
        if (built == generation) return;
        built = generation;
        counts.clear();
        squares = used = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<std::int64_t>(m.size()));
            squares += counts.back() * counts.back();
            used += counts.back() > 0 ? 1 : 0;
        }
        scaled = squares * scale;
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        const std::int64_t before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
        used += (counts[unit] > 0 ? 1 : 0) - (before > 0 ? 1 : 0);
        scaled = squares * scale;
    }
    void preview_moves(const optimaru::EntityMove* moves, int count) override {
        ++previews;
        std::vector<std::int64_t> after = counts;
        for (int i = 0; i < count; ++i) {
            if (moves[i].from_unit >= 0) --after[moves[i].from_unit];
            if (moves[i].to_unit >= 0) ++after[moves[i].to_unit];
        }
        squares_after = used_after = 0;
        for (const std::int64_t load : after) {
            squares_after += load * load;
            used_after += load > 0 ? 1 : 0;
        }
        scaled_after = squares_after * scale;
    }
    const std::int64_t& after(std::int64_t TaSourceContext::* term) const {
        return term == &TaSourceContext::squares ? squares_after
               : term == &TaSourceContext::used  ? used_after
                                                 : scaled_after;
    }
};

struct TaSourced final : optimaru::GlobalConstraint<TaskAssignment> {
    using Term = std::int64_t TaSourceContext::*;
    TaSourced(std::string name, double weight, optimaru::Level level, Term term, std::int64_t sign,
              bool sourced, std::int64_t scale = 1)
        : GlobalConstraint(std::move(name), weight, level),
          term(term),
          sign(sign),
          sourced(sourced),
          scale(scale) {}
    Term term;
    std::int64_t sign;
    bool sourced;
    std::int64_t scale;
    bool previewed = true;  // raw_source() names the previewed value as well
    TaSourceContext* context = nullptr;
    const char* shared_context_key() const override { return TaSourceContext::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        auto made = std::make_unique<TaSourceContext>();
        made->scale = scale;
        return made;
    }
    void bind_shared_context(optimaru::SharedConstraintContext& shared) override {
        context = static_cast<TaSourceContext*>(&shared);
    }
    bool notified_through_context() const override { return true; }
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        context->build(members_per_unit);
    }
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
    double cost() const override { return static_cast<double>(sign * (context->*term)); }
    RawSource raw_source() const override {
        if (!sourced) return {};
        return {&(context->*term), sign, previewed ? &context->after(term) : nullptr};
    }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const TaskAssignment& s, int entity, int from,
                               int to) const override {
        const optimaru::EntityMove move{entity, from, to};
        return batch_preview_cost(s, &move, 1);
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const TaskAssignment&, const optimaru::EntityMove* moves,
                              int count) const override {
        context->preview_moves(moves, count);
        return static_cast<double>(sign * context->after(term));
    }
};

// The same globals with and without raw sources, on one walk: the scores must be exactly equal.
struct TaSourceSpec {
    double weight;
    optimaru::Level level;
    TaSourced::Term term;
    std::int64_t sign;
    double exponent;
    bool unsourced = false;  // no raw source on either side
    bool asked = false;      // a source without a previewed value
};

bool sourcedScoresAgree(const std::vector<TaSourceSpec>& specs, std::int64_t scale,
                        std::uint64_t seed, const char* label) {
    TaskAssignment a = buildTaskInstance();
    for (int t = 0; t < 6; ++t) a.assignment[t] = t % 4;
    TaskAssignment b = a;
    optimaru::DecomposedObjective<TaskAssignment> plain;
    optimaru::DecomposedObjective<TaskAssignment> sourced;
    for (const TaSourceSpec& spec : specs) {
        for (const bool with_source : {false, true}) {
            auto made =
                    std::make_unique<TaSourced>("s", spec.weight, spec.level, spec.term, spec.sign,
                                                with_source && !spec.unsourced, scale);
            made->exponent = spec.exponent;
            made->previewed = !spec.asked;
            (with_source ? sourced : plain)
                    .add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(
                            std::move(made)));
        }
    }
    plain.rebuild(a);
    sourced.rebuild(b);
    auto set = [&](int task, int value) {
        plain.before_assign(task);
        a.assignment[task] = value;
        plain.after_assign(task);
        sourced.before_assign(task);
        b.assignment[task] = value;
        sourced.after_assign(task);
    };
    std::mt19937_64 rng(seed);
    bool agrees = plain.score() == sourced.score();
    // A change and a pair of changes, priced before they are made: the same on both sides, and
    // equal to the score afterwards.
    bool previews = true;
    auto preview = [&] {
        const int first = static_cast<int>(rng() % 6);
        const int second = (first + 1 + static_cast<int>(rng() % 5)) % 6;
        const optimaru::EntityChange changes[2] = {{first, static_cast<int>(rng() % 5) - 1},
                                                   {second, static_cast<int>(rng() % 5) - 1}};
        for (const int count : {1, 2}) {
            Score x, y;
            previews &= count == 1 ? plain.preview_change(first, changes[0].value, x) &&
                                             sourced.preview_change(first, changes[0].value, y)
                                   : plain.preview_batch(changes, 2, x) &&
                                             sourced.preview_batch(changes, 2, y);
            const int was[2] = {a.assignment[first], a.assignment[second]};
            for (int i = 0; i < count; ++i) set(changes[i].entity, changes[i].value);
            previews &= x == y && x == sourced.score();
            for (int i = 0; i < count; ++i) set(changes[i].entity, was[i]);
        }
    };
    for (int step = 0; step < 400; ++step) {
        const int task = static_cast<int>(rng() % 6);
        set(task, (rng() % 6 == 0) ? -1 : static_cast<int>(rng() % 4));
        // A move tried and rolled back now and then, as the search does.
        if (step % 7 == 0) {
            const int was = a.assignment[task];
            plain.begin_trial();
            sourced.begin_trial();
            set(task, (was + 1 + static_cast<int>(rng() % 3)) % 4);
            if (!(plain.score() == sourced.score())) agrees = false;
            plain.begin_rollback();
            sourced.begin_rollback();
            set(task, was);
            plain.end_trial(false);
            sourced.end_trial(false);
        }
        if (!(plain.score() == sourced.score())) agrees = false;
        preview();
    }
    check(agrees, label);
    check(previews, std::string(label) + " (previews)");
    return agrees;
}

void testRawSource() {
    std::printf("== GlobalConstraint::raw_source ==\n");
    using optimaru::Level;
    const TaSourced::Term squares = &TaSourceContext::squares;
    const TaSourced::Term used = &TaSourceContext::used;
    const TaSourced::Term scaled = &TaSourceContext::scaled;
    // Whole weights, no shaping: the integer sum of the values.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {5.0, Level::Soft, used, -1, 1.0}},
                       1, 1, "whole weights: the sourced score equals the per-global one");
    // A shaped term and a fractional weight: each source refreshed alone.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 2.0},
                        {0.25, Level::Soft, used, -1, 1.0}},
                       1, 2, "shaped and fractional weights: equal too");
    // Values past 2^31 leave the integer sum for the per-source one and come back to it.
    sourcedScoresAgree({{1.0, Level::Hard, used, 1, 1.0}, {3.0, Level::Soft, scaled, 1, 1.0}},
                       std::int64_t{1} << 29, 3, "large values: equal through both paths");

    // Beside a global without a source: whole contributions, then a fractional one that sends the
    // score to the ordered sum.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {4.0, Level::Soft, used, 1, 1.0, true}},
                       1, 4, "a global without a source next to the sources: equal");
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {0.3, Level::Soft, squares, 1, 1.0, true}},
                       1, 5, "... and with a fractional one: equal");
    // A source that names no previewed value is asked for its own preview.
    sourcedScoresAgree({{3.0, Level::Hard, used, -1, 1.0, false, true},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {5.0, Level::Soft, used, -1, 1.0, false, true}},
                       1, 6, "a source without a previewed value next to the others: equal");

    // shared_context: the context the globals share, or none.
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    auto made = std::make_unique<TaSourced>("s", 1.0, Level::Soft, squares, 1, true);
    TaSourced& kept = *made;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(made)));
    calc.rebuild(s);
    check(calc.shared_context<TaSourceContext>() == kept.context && kept.context != nullptr,
          "shared_context finds the context its key names");
    check(calc.shared_context<TaResetOnceLoads>() == nullptr,
          "and nothing for a key no global uses");

    // One call to the context prices a preview, however many globals read it.
    {
        optimaru::DecomposedObjective<TaskAssignment> two;
        two.emplace<TaSourced>("a", 1.0, Level::Hard, used, 1, true);
        two.emplace<TaSourced>("b", 1.0, Level::Soft, squares, 1, true);
        two.rebuild(s);
        TaSourceContext& context = *two.shared_context<TaSourceContext>();
        context.previews = 0;
        Score out;
#ifdef NDEBUG
        const int calls = 1;
#else
        const int calls = 3;  // an assert compares both globals' own previews
#endif
        check(two.preview_change(0, 1, out) && out == Score{-4, -12.0} && context.previews == calls,
              "a preview asks the context once");
    }

    // A sign other than 1 or -1 is refused at reset.
    struct BadSign final : optimaru::GlobalConstraint<TaskAssignment> {
        BadSign() : GlobalConstraint("bad", 1.0, optimaru::Level::Soft) {}
        std::int64_t value = 0;
        void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
        void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
        double cost() const override { return 0.0; }
        RawSource raw_source() const override { return {&value, 2}; }
    };
    optimaru::DecomposedObjective<TaskAssignment> bad;
    bad.emplace<BadSign>();
    bool refused = false;
    try {
        bad.rebuild(s);
    } catch (const std::logic_error&) {
        refused = true;
    }
    check(refused, "a raw_source sign of 2 is refused");
    // So is a previewed value that no context works out.
    struct NoContext final : optimaru::GlobalConstraint<TaskAssignment> {
        NoContext() : GlobalConstraint("alone", 1.0, optimaru::Level::Soft) {}
        std::int64_t value = 0;
        void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
        void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
        double cost() const override { return 0.0; }
        RawSource raw_source() const override { return {&value, 1, &value}; }
    };
    optimaru::DecomposedObjective<TaskAssignment> alone;
    alone.emplace<NoContext>();
    refused = false;
    try {
        alone.rebuild(s);
    } catch (const std::logic_error&) {
        refused = true;
    }
    check(refused, "a previewed value without a shared context is refused");
    std::printf("\n");
}

void testGeo() {
    std::printf("== haversine_meters, smallest_enclosing_radius ==\n");
    struct Place {
        double latitude;
        double longitude;
    };
    const auto radius = [](const std::vector<Place>& places) {
        return optimaru::smallest_enclosing_radius(places);
    };
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    constexpr double kEarthRadius = 6371000.0;
    const double pi = std::acos(-1.0);
    check(near(optimaru::haversine_meters(Place{0, 0}, Place{90, 0}), kEarthRadius * pi / 2) &&
                  near(optimaru::haversine_meters(Place{0, 0}, Place{0, 180}), kEarthRadius * pi),
          "from the equator to the pole and to the other side of the earth");
    check(radius({}) == 0.0 && radius({{1, 1}}) == 0.0 && radius({{1, 1}, {1, 1}}) == 0.0,
          "no places, one place and the same place twice have radius 0");
    const double hundredth = kEarthRadius * pi / 180 / 100;  // 0.01 degrees on the equator
    check(near(radius({{0, 0}, {0, 0.02}}), hundredth) &&
                  near(radius({{0, 0}, {0, 0.01}, {0, 0.02}}), hundredth),
          "half the distance of two places, also with a third between them");
    // The right angle is at (0, 0), so the longest side is the diameter.
    const double shrink = std::cos(0.02 / 3 * pi / 180);
    check(near(radius({{0, 0}, {0, 0.02}, {0.02, 0}}), std::hypot(hundredth * shrink, hundredth)),
          "half the longest side of a right triangle");
    std::printf("\n");
}

// unfairness: the rounding to six significant figures and running sums against a recompute.
void testFairness() {
    std::printf("== unfairness ==\n");
    using optimaru::unfairness;
    using optimaru::unfairness_from_aggregates;
    check(unfairness_from_aggregates(0, 0, 0) == 0.0, "no items is perfectly fair");
    check(unfairness(std::vector<int>{5}) == 0.0, "one item is perfectly fair");
    check(unfairness(std::vector<int>{4, 4, 4}) == 0.0, "an even load is perfectly fair");
    // sqrt(1 + 4 + 9 - 36 / 3) = sqrt(2), rounded to 6 significant figures.
    check(unfairness(std::vector<int>{1, 2, 3}) == 1.41421, "{1,2,3} gives 1.41421");
    check(unfairness_from_aggregates(6, 14, 3) == 1.41421, "the sums give what the list gives");
    check(unfairness(std::vector<long>{11, 11, 10, 10, 10, 10, 10}) == 1.19523,
          "{11,11,10,10,10,10,10} gives sqrt(10/7) = 1.19523");
    // Six significant figures above the point too: sqrt(500000^2 / 2) = 353553.39.
    check(unfairness(std::vector<std::int64_t>{0, 500000}) == 353553.0,
          "large loads keep six significant figures");
    check(unfairness(std::vector<std::int64_t>{0, 1}) == 0.707107, "{0,1} gives 0.707107");
    // A running total reaches the same double as a recompute.
    std::mt19937_64 rng(9);
    std::vector<int> loads(7, 0);
    std::int64_t sum = 0;
    std::int64_t sumOfSquares = 0;
    bool same = true;
    for (int step = 0; step < 500; ++step) {
        const std::size_t item = static_cast<std::size_t>(rng() % loads.size());
        const int change = rng() % 2 == 0 ? 1 : -1;
        if (loads[item] + change < 0) continue;
        sum += change;
        sumOfSquares += 2 * static_cast<std::int64_t>(loads[item]) * change + 1;
        loads[item] += change;
        same = same &&
               unfairness_from_aggregates(sum, sumOfSquares, static_cast<int>(loads.size())) ==
                       unfairness(loads);
    }
    check(same, "500 running updates match a recompute");
}

// RunRows: the cost kept from change() equals every row priced from scratch, a count that stays
// above 0 costs nothing, and a run cost receives the run's first position.
void testRunRows() {
    std::printf("== RunRows ==\n");
    optimaru::RunRows runs;
    runs.reset(3, 10);
    // Length 4 or more costs its length; a run that reaches the last position costs double, so a
    // wrong start shows.
    const auto cost = [&](int start, int length) -> std::int64_t {
        const std::int64_t base = length >= 4 ? length : 0;
        return start + length == runs.positions() ? 2 * base : base;
    };
    std::int64_t total = 0;
    total += runs.change(0, 2, +1, cost);
    total += runs.change(0, 3, +1, cost);
    total += runs.change(0, 5, +1, cost);
    check(total == 0, "three scattered positions cost nothing");
    total += runs.change(0, 4, +1, cost);
    check(total == 4, "filling the gap merges 2..5 into one run of 4");
    check(runs.change(0, 4, +1, cost) == 0,
          "a second member on an occupied position costs nothing");
    total += runs.change(0, 4, -1, cost);
    total += runs.change(0, 4, -1, cost);
    check(total == 0, "emptying it splits the run again");
    for (int position = 6; position < 10; ++position) total += runs.change(0, position, +1, cost);
    check(total == 10, "the run 5..9 reaches the last position and is charged double");

    std::mt19937_64 rng(13);
    runs.reset(4, 12);
    total = 0;
    int mismatches = 0;
    int flips = 0;
    for (int step = 0; step < 3000; ++step) {
        const int row = static_cast<int>(rng() % 4);
        const int position = static_cast<int>(rng() % 12);
        const int delta = runs.count(row, position) > 0 && rng() % 5 < 3 ? -1 : +1;
        const bool flips_now =
                (runs.count(row, position) > 0) != (runs.count(row, position) + delta > 0);
        flips += flips_now ? 1 : 0;
        total += runs.change(row, position, delta, cost);
        std::int64_t fresh = 0;
        for (int r = 0; r < 4; ++r) fresh += runs.row_cost(r, cost);
        if (fresh != total) ++mismatches;
    }
    // Each member holds one position of its row or none, and moves between them.
    optimaru::RunRows moves;
    moves.reset(4, 12);
    std::vector<int> held(24, -1);
    int previewMismatches = 0;
    int bothFlip = 0;
    for (int step = 0; step < 3000; ++step) {
        const int member = static_cast<int>(rng() % held.size());
        const int row = member % 4;
        const int from = held[member];
        const int to = static_cast<int>(rng() % 13) - 1;
        if (from >= 0 && to >= 0 && from != to && moves.count(row, from) == 1 &&
            moves.count(row, to) == 0) {
            ++bothFlip;
        }
        const std::int64_t previewed = moves.preview_move(row, from, to, cost);
        std::int64_t applied = 0;
        if (from >= 0) applied += moves.change(row, from, -1, cost);
        if (to >= 0) applied += moves.change(row, to, +1, cost);
        if (previewed != applied) ++previewMismatches;
        held[member] = to;
    }
    check(previewMismatches == 0, "3000 previewed moves cost what the leave and the join then do");
    check(bothFlip > 500, "many of them empty one position and fill another");
    check(flips > 500, "the walk turns positions occupied and empty");
    check(mismatches == 0, "3000 changes keep the total of every row priced from scratch");
    optimaru::RunRows filled;
    filled.reset(4, 12);
    for (int r = 0; r < 4; ++r)
        for (int position = 0; position < 12; ++position)
            filled.add(r, position, runs.count(r, position));
    std::int64_t refilled = 0;
    for (int r = 0; r < 4; ++r) refilled += filled.row_cost(r, cost);
    check(refilled == total, "rows filled with add() price like the walk's total");
    std::printf("\n");
}

// OccupancyGrid: the pair total kept from joins and leaves equals the overlap over every pair of
// members in one row, with runs clipped to the grid.
void testOccupancyGrid() {
    std::printf("== OccupancyGrid ==\n");
    struct Member {
        int row = 0;
        int first = 0;
        int end = 0;
        bool in = false;
    };
    optimaru::OccupancyGrid grid;
    grid.reset(3, 12);
    std::vector<Member> members(16);
    std::mt19937_64 rng(5);
    std::int64_t total = 0;
    int mismatches = 0;
    for (int step = 0; step < 4000; ++step) {
        Member& m = members[rng() % members.size()];
        if (m.in) {
            total -= grid.leave(m.row, m.first, m.end);
            m.in = false;
        } else {
            m.row = static_cast<int>(rng() % 3);
            m.first = static_cast<int>(rng() % 12);
            m.end = m.first + 1 + static_cast<int>(rng() % 4);
            if (m.end > 12) m.end = 12;
            total += grid.join(m.row, m.first, m.end);
            m.in = true;
        }
        std::int64_t pairs = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                const Member& x = members[a];
                const Member& y = members[b];
                if (!x.in || !y.in || x.row != y.row) continue;
                pairs += std::max(0, std::min(x.end, y.end) - std::max(x.first, y.first));
            }
        }
        if (pairs != total) ++mismatches;
    }
    check(mismatches == 0, "4000 joins and leaves keep the pair total");

    optimaru::OccupancyGrid clipped;
    clipped.reset(1, 4);
    check(clipped.join(0, -2, 2) == 0 && clipped.count(0, 0) == 1 && clipped.count(0, 1) == 1,
          "a run starting before the grid covers its first cells");
    check(clipped.join(0, 1, 9) == 1 && clipped.count(0, 3) == 1,
          "a run ending past the grid covers its last cells");
    check(clipped.sum(0, 0, 4) == 5 && clipped.leave(0, 1, 9) == 1 && clipped.sum(0, 0, 4) == 2,
          "a leave mirrors its join");
    check(clipped.join(0, 5, 9) == 0 && clipped.join(0, -6, 0) == 0 && clipped.sum(0, 0, 4) == 2 &&
                  clipped.leave(0, 5, 9) == 0,
          "a run wholly outside the grid covers nothing");
    std::printf("\n");
}

}  // namespace

int main() {
    testScoresAgree();
    testDecomposedDeltaCalculator();
    testMemberChangeGlobalConstraint();
    testMemberMovedHook();
    testContextHearsMemberChanges();
    testRawSource();
    testContextGlobalConstraint();
    testOccupancyGrid();
    testRunRows();
    testFairness();
    testGeo();
    testWeightZeroIsLeftOutOfTheMoves();
    testDecomposedListPreviews();
    testDecomposedPiecewisePreviews();
    testConstraintAssembly();
    testHardMediumSoftScore();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
