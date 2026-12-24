// A move library for toy::Levels (move_library_test.cpp loads it): one of every kind of
// registration, and counters the test reads through a second exported function.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "model.hpp"

namespace {

using optimaru::EntityChange;
using optimaru::OperatorContext;
using optimaru::RepairContext;
using toy::Levels;

std::atomic<long> engines{0}, proposed{0}, kept{0}, ruined{0}, repaired{0}, destroyed{0};

// Sends one entity to its target: every proposal that changes something improves.
class ToTarget final : public optimaru::BatchMove<Levels> {
public:
    explicit ToTarget(const Levels& levels) : levels_(levels) {}
    ~ToTarget() override { ++destroyed; }
    const char* name() const override { return "to_target"; }
    bool propose(const Levels& now, std::mt19937_64& rng,
                 std::vector<EntityChange>& changes) override {
        const int e = optimaru::random_index(rng, static_cast<int>(now.value.size()));
        if (optimaru::entity_is_pinned<optimaru::SolutionTraits<Levels>>(now, e)) return false;
        // The problem data of the solution the library was asked for: still the engine's.
        const int target = levels_.target[static_cast<std::size_t>(e)];
        if (now.value[static_cast<std::size_t>(e)] == target) return false;
        ++proposed;
        changes.push_back({e, target});
        return true;
    }
    void outcome(optimaru::MoveOutcome result) override {
        if (result != optimaru::MoveOutcome::Rejected) ++kept;
    }

private:
    const Levels& levels_;
};

// Finds nothing to do, however often it is asked.
std::atomic<long> asked{0};
class FindsNothing final : public optimaru::MoveOperator<Levels> {
public:
    const char* name() const override { return "finds_nothing"; }
    bool apply(OperatorContext<Levels>&, std::mt19937_64&, std::vector<int>&) override {
        ++asked;
        return false;
    }
    void undo_last(OperatorContext<Levels>&) override {}
};

// Three moves and a repair that do what none may: at once, or after so many steps without a fault,
// its own or the ones of the move above.
class LeavesOut final : public optimaru::MoveOperator<Levels> {
public:
    explicit LeavesOut(long after = 0) : after_(after) {}
    const char* name() const override { return "leaves_out"; }
    bool apply(OperatorContext<Levels>& ctx, std::mt19937_64&, std::vector<int>&) override {
        if (asked < after_) return false;
        ctx.editor.assign(1, -1);
        return true;
    }
    void undo_last(OperatorContext<Levels>&) override {}

private:
    long after_;
};
constexpr int kStepsWithoutFault = 30000;
class ProposesTwice final : public optimaru::BatchMove<Levels> {
public:
    const char* name() const override { return "proposes_twice"; }
    bool propose(const Levels& now, std::mt19937_64&, std::vector<EntityChange>& changes) override {
        changes.push_back({0, now.value[0]});
        if (++steps_ > kStepsWithoutFault) changes.push_back({0, 1});
        return true;
    }

private:
    int steps_ = 0;
};
class WritesPastTheEnd final : public optimaru::MoveOperator<Levels> {
public:
    const char* name() const override { return "writes_past_the_end"; }
    bool apply(OperatorContext<Levels>& ctx, std::mt19937_64&, std::vector<int>&) override {
        if (++steps_ > kStepsWithoutFault) ctx.editor.assign(0, ctx.editor.solution().values);
        return false;
    }
    void undo_last(OperatorContext<Levels>&) override {}

private:
    int steps_ = 0;
};

class PutsNothingBack final : public optimaru::RepairOperator<Levels> {
public:
    const char* name() const override { return "puts_nothing_back"; }
    void recreate(RepairContext<Levels>&, std::vector<int>, std::mt19937_64&) override {}
};

class FirstEntities final : public optimaru::RuinOperator<Levels> {
public:
    const char* name() const override { return "first_entities"; }
    std::vector<int> select_ruin_set(OperatorContext<Levels>& ctx, int count,
                                     std::mt19937_64&) override {
        ++ruined;
        std::vector<int> set;
        const Levels& now = ctx.editor.solution();
        for (int e = 0; e < static_cast<int>(now.value.size()); ++e) {
            if (static_cast<int>(set.size()) == count) break;
            if (!optimaru::entity_is_pinned<optimaru::SolutionTraits<Levels>>(now, e)) {
                set.push_back(e);
            }
        }
        return set;
    }
};

class Greedy final : public optimaru::RepairOperator<Levels> {
public:
    const char* name() const override { return "greedy_again"; }
    void recreate(RepairContext<Levels>& ctx, std::vector<int> set, std::mt19937_64& rng) override {
        ++repaired;
        ctx.greedy.recreate(ctx.editor, std::move(set), rng);
    }
};

}  // namespace

// What the test asks of the library: the counters, in the order they are declared.
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT long levels_library_count(int which) {
    const std::atomic<long>* const counters[] = {&engines, &proposed, &kept,
                                                 &ruined,  &repaired, &destroyed};
    return counters[which]->load();
}

OPTIMARU_MOVE_LIBRARY(toy::Levels, moves, levels) {
    if (const char* breaks = std::getenv("LEVELS_LIBRARY_BREAKS")) {
        if (*breaks == 'l') moves.add_move_operator(std::make_unique<LeavesOut>());
        if (*breaks == 's') {
            asked = 0;
            moves.add_move_operator(std::make_unique<FindsNothing>());
            moves.add_move_operator(std::make_unique<LeavesOut>(kStepsWithoutFault), 0.001);
        }
        if (*breaks == 'p') moves.add_move_operator(std::make_unique<ProposesTwice>());
        if (*breaks == 'w') moves.add_move_operator(std::make_unique<WritesPastTheEnd>());
        if (*breaks == 'r') moves.add_repair_operator(std::make_unique<PutsNothingBack>());
        return;
    }
    // The test's way to make the library fail.
    if (const char* fail = std::getenv("LEVELS_LIBRARY_FAILS")) {
        moves.add_move_operator(std::make_unique<ToTarget>(levels));
        if (*fail == 'a') throw std::invalid_argument("an argument it does not take");
        if (*fail == 'r') throw std::runtime_error("something it could not read");
        throw 7;
    }
    ++engines;
    moves.add_move_operator(std::make_unique<ToTarget>(levels), 3.0);
    moves.add_ruin_recreate_move("pair", std::make_unique<FirstEntities>(),
                                 std::make_unique<Greedy>(), optimaru::RuinSize::up_to(3));
    if (std::getenv("LEVELS_LIBRARY_POOLS")) {
        moves.add_ruin_operator(std::make_unique<FirstEntities>());
        moves.add_repair_operator(std::make_unique<Greedy>());
    }
}
