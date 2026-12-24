// Move libraries (move/custom/move_library.hpp): moves built apart from the engine and loaded into
// a running program, here with the platform's loader, from the libraries that CMake builds of
// move_library/*.cpp and names on the command line:
//   (a) every engine asks a library for its moves once, before its first solve, whatever the
//       number of starts, with the solution it is about to solve; the moves search, live as long
//       as the engine and end with it
//   (b) the library share: that part of all steps, the rest drawn as without a library; 0 and 1;
//       with no library nothing is set aside
//   (c) a library built from other headers, for another solution type, with another layout or on
//       another runtime is refused before it is called, by solve() and by solve_multistart(); so
//       are settings no solve can use
//   (d) what a library throws reaches the caller of the solve as the same kind of error, and the
//       engine has none of its moves
//   (e) the sequence shape, and a move that only names lists and what they hold (ListBatchMove)
// and what a move of the caller is held to (move/custom/contract_check.hpp), a library's or not:
//   (f) under ScoreChecks::Full each promise of the contract, broken by a move, or a repair, of
//       its own
//   (g) in a build with OPTIMARU_CHECK_WRITES, as this one and every library are, a write out of
//       range throws before anything is written
//   (h) and without Full a library's moves and repairs: the first steps of each, everything they
//       propose and every write
#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "move_library/model.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/move/custom/contract_check.hpp"
#include "optimaru/move/custom/list_batch_move.hpp"
#include "optimaru/move/custom/move_library.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/move_table.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/testing/check.hpp"

using optimaru::EntityChange;
using optimaru::ListChange;
using optimaru::MoveLibrary;
using optimaru::MoveOperator;
using optimaru::OperatorContext;
using optimaru::Score;
using optimaru::ScoreChecks;
using optimaru::Settings;
using optimaru::Solver;
using optimaru::testing::check;
using optimaru::testing::failures;
using toy::Levels;
using toy::Lines;

namespace {

// --- the two problems --------------------------------------------------------

class LevelsObjective : public optimaru::Objective<Levels> {
public:
    void rebuild(Levels& s) override {
        s_ = &s;
        cost_ = 0;
        for (int e = 0; e < static_cast<int>(s.value.size()); ++e) cost_ += cost(e);
    }
    void before_assign(int e) override { cost_ -= cost(e); }
    void after_assign(int e) override { cost_ += cost(e); }
    Score score() override { return {0, -static_cast<double>(cost_)}; }

private:
    long cost(int e) const {
        const auto i = static_cast<std::size_t>(e);
        return s_->value[i] < 0 ? 0 : std::labs(static_cast<long>(s_->value[i]) - s_->target[i]);
    }
    Levels* s_ = nullptr;
    long cost_ = 0;
};

// One that stops hearing of changes when it is told to: its score is wrong from the next one on.
class DeafObjective final : public LevelsObjective {
public:
    explicit DeafObjective(const bool& deaf) : deaf_(deaf) {}
    void before_assign(int e) override {
        if (!deaf_) LevelsObjective::before_assign(e);
    }
    void after_assign(int e) override {
        if (!deaf_) LevelsObjective::after_assign(e);
    }

private:
    const bool& deaf_;
};

class LinesObjective final : public optimaru::Objective<Lines> {
public:
    void rebuild(Lines& s) override {
        s_ = &s;
        cost_ = 0;
        for (const auto& list : s.lists) cost_ += cost(list);
    }
    void before_list_edit(int l) override { cost_ -= cost(s_->lists[static_cast<std::size_t>(l)]); }
    void after_list_edit(int l) override { cost_ += cost(s_->lists[static_cast<std::size_t>(l)]); }
    Score score() override { return {0, -static_cast<double>(cost_)}; }

private:
    long cost(const std::vector<int>& list) const {
        long sum = 0;
        for (std::size_t p = 1; p < list.size(); ++p) {
            sum += std::labs(static_cast<long>(s_->place[static_cast<std::size_t>(list[p])]) -
                             s_->place[static_cast<std::size_t>(list[p - 1])]);
        }
        return sum;
    }
    Lines* s_ = nullptr;
    long cost_ = 0;
};

Levels some_levels(int entities = 40, int values = 50) {
    std::mt19937_64 rng(5);
    Levels s;
    s.values = values;
    for (int e = 0; e < entities; ++e) {
        s.target.push_back(optimaru::random_index(rng, values));
        s.value.push_back(optimaru::random_index(rng, values));
    }
    return s;
}

Lines some_lines(int elements = 30, int lists = 3) {
    std::mt19937_64 rng(6);
    Lines s;
    s.lists.resize(static_cast<std::size_t>(lists));
    for (int x = 0; x < elements; ++x) {
        s.place.push_back(optimaru::random_index(rng, 1000));
        s.lists[static_cast<std::size_t>(x % lists)].push_back(x);
    }
    return s;
}

// A search of so many steps: hill climbing with the small moves and the caller's.
Settings steps(std::int64_t count) {
    Settings settings;
    settings.stop.time_limit = std::chrono::minutes(5);
    settings.stop.step_limit = count;
    settings.perturbation.enabled = false;
    settings.acceptance.rule = optimaru::AcceptanceRule::HillClimbing;
    return settings;
}

// --- the libraries -----------------------------------------------------------

struct Loaded {
    const MoveLibrary* library = nullptr;
    long (*count)(int) = nullptr;  // levels_library.cpp's counters
};

Loaded load(const char* path) {
    void* handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        std::printf("cannot load %s: %s\n", path, dlerror());
        std::exit(1);
    }
    Loaded loaded;
    const auto entry =
            reinterpret_cast<const MoveLibrary* (*)()>(dlsym(handle, "optimaru_move_library"));
    if (entry == nullptr) {
        std::printf("%s exports no optimaru_move_library\n", path);
        std::exit(1);
    }
    loaded.library = entry();
    loaded.count = reinterpret_cast<long (*)(int)>(dlsym(handle, "levels_library_count"));
    return loaded;
}

enum Count { kEngines, kProposed, kKept, kRuined, kRepaired, kDestroyed };

// --- helpers -----------------------------------------------------------------

template <typename Expected>
std::string message_of(const std::function<void()>& run) {
    try {
        run();
    } catch (const Expected& error) {
        return error.what();
    } catch (const std::exception& error) {
        return std::string("(another exception) ") + error.what();
    }
    return "(no exception)";
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void check_message(const std::string& message, const std::string& part) {
    check(contains(message, part), ("\"" + part + "\" in: " + message).c_str());
}

// Draws one step in so many as a move that changes nothing, and counts itself.
class Idle final : public MoveOperator<Levels> {
public:
    explicit Idle(long& drawn) : drawn_(drawn) {}
    const char* name() const override { return "idle"; }
    bool apply(OperatorContext<Levels>&, std::mt19937_64&, std::vector<int>&) override {
        ++drawn_;
        return false;
    }
    void undo_last(OperatorContext<Levels>&) override {}

private:
    long& drawn_;
};

// --- (a) every engine asks once ----------------------------------------------

void test_engines(const Loaded& levels) {
    const Levels start = some_levels();
    LevelsObjective objective;

    Settings settings = steps(2000);
    settings.custom_moves.libraries = {levels.library};
    settings.custom_moves.library_share = 0.5;
    const long engines = levels.count(kEngines), proposed = levels.count(kProposed),
               kept = levels.count(kKept), ruined = levels.count(kRuined),
               repaired = levels.count(kRepaired), destroyed = levels.count(kDestroyed);
    {
        Solver<Levels> solver(settings);
        Levels solution = start;
        const Score score = solver.solve(solution, objective);
        check(score == Score{0, 0.0}, "the library's move takes every entity to its target");
        check(levels.count(kEngines) == engines + 1, "one engine, one call");
        check(levels.count(kProposed) > proposed && levels.count(kKept) > kept,
              "its single move is drawn, and hears the outcome");
        check(levels.count(kRuined) > ruined && levels.count(kRepaired) > repaired,
              "its paired move is drawn");
        solver.solve(solution, objective);
        check(levels.count(kEngines) == engines + 1,
              "a second solve of the engine: no second call");
        Levels another = start;
        check_message(message_of<std::logic_error>([&] { solver.solve(another, objective); }),
                      "make another Solver to solve another one");
        check(another.value == start.value, "another solution is refused untouched");
        check(levels.count(kDestroyed) == destroyed, "the moves live as long as the engine");
    }
    check(levels.count(kDestroyed) == destroyed + 1, "and end with it");

    // Every start of a multi-start run is an engine of its own.
    settings.run.parallel_starts = 4;
    Solver<Levels> starts(settings);
    Levels solution = start;
    const Score score =
            starts.solve_multistart(solution, [] { return std::make_unique<LevelsObjective>(); });
    check(score == Score{0, 0.0}, "four starts with the library");
    check(levels.count(kEngines) == engines + 5, "each start asks for moves of its own");

    // A ruin and a repair for the pools of the engine's own ruin and recreate.
    Settings pools = steps(200);
    setenv("LEVELS_LIBRARY_POOLS", "1", 1);
    pools.custom_moves.libraries = {levels.library};
    pools.custom_moves.library_share = 0.0;  // none of its own moves is drawn
    pools.strategies.ruin_recreate_weight = 1.0;
    const long pool_ruins = levels.count(kRuined), pool_repairs = levels.count(kRepaired);
    Solver<Levels> pool_solver(pools);
    solution = start;
    pool_solver.solve(solution, objective);
    unsetenv("LEVELS_LIBRARY_POOLS");
    check(levels.count(kRuined) > pool_ruins && levels.count(kRepaired) > pool_repairs,
          "a library's ruin and repair join the pools");

    // The same library twice: two sets of moves.
    Settings twice = steps(10);
    twice.custom_moves.libraries = {levels.library, levels.library};
    const long before_twice = levels.count(kEngines);
    Solver<Levels> twice_solver(twice);
    solution = start;
    twice_solver.solve(solution, objective);
    check(levels.count(kEngines) == before_twice + 2, "libraries are asked in turn");
}

// --- (b) the share -----------------------------------------------------------

void test_share(const Loaded& levels) {
    const Levels start = some_levels();
    LevelsObjective objective;

    // The table's shares: what the libraries take is taken off every other entry alike.
    long unused = 0;
    Idle own(unused), first(unused), second(unused);
    Settings settings;
    settings.custom_moves.share = 0.4;
    optimaru::StrategyShares<Levels> none;
    const auto kinds = optimaru::MoveMixSampler<Levels>::kinds(settings.moves, start);
    const optimaru::MoveTable<Levels> without(settings, none, {{&own, 1.0}}, kinds);
    const optimaru::MoveTable<Levels> with(
            settings, none, {{&own, 1.0}, {&first, 1.0, true}, {&second, 3.0, true}}, kinds);
    double library = 0.0;
    bool scaled = with.entries().size() == without.entries().size() + 2;
    for (std::size_t i = 0; i < with.entries().size(); ++i) {
        const auto& entry = with.entries()[i];
        for (int stage = 0; stage < 2; ++stage) {
            if (entry.library) {
                library += entry.share[stage] / 2;
                continue;
            }
            scaled = scaled && std::fabs(entry.share[stage] -
                                         0.9 * without.entries()[i].share[stage]) < 1e-15;
        }
    }
    check(std::fabs(library - 0.1) < 1e-15, "the libraries' moves have the library share");
    check(scaled, "every other entry keeps nine tenths of its own");
    const auto& entries = with.entries();
    check(std::fabs(entries.back().share[0] - 0.075) < 1e-15 &&
                  std::fabs(entries[entries.size() - 2].share[0] - 0.025) < 1e-15,
          "divided by the weights");

    // Nothing is set aside without a library, or for one whose moves weigh nothing.
    settings.custom_moves.library_share = 0.7;
    const optimaru::MoveTable<Levels> ignored(settings, none, {{&own, 1.0}, {&first, 0.0, true}},
                                              kinds);
    bool same = ignored.entries().size() == without.entries().size();
    for (std::size_t i = 0; same && i < without.entries().size(); ++i) {
        same = ignored.entries()[i].share[0] == without.entries()[i].share[0] &&
               ignored.entries()[i].share[1] == without.entries()[i].share[1];
    }
    check(same, "no library's move, no share");

    // Weights whose sum is no number would leave these moves, or the table, without a share.
    for (bool library_moves : {true, false}) {
        const auto weigh = [&](double weight) {
            return message_of<std::invalid_argument>([&] {
                optimaru::MoveTable<Levels>(
                        settings, none,
                        {{&first, weight, library_moves}, {&second, weight, library_moves}}, kinds);
            });
        };
        check(weigh(1e307) == "(no exception)", "large weights");
        check_message(weigh(1e308),
                      "the weights of the custom moves must add up to a finite number");
    }

    // The seeded search: share 0 is the search without the library, bit for bit.
    const auto solve = [&](double share, bool library_on, Score& score) {
        Settings run = steps(3000);
        if (library_on) run.custom_moves.libraries = {levels.library};
        run.custom_moves.library_share = share;
        Solver<Levels> solver(run);
        Levels solution = start;
        score = solver.solve(solution, objective);
        return solution.value;
    };
    Score plain, zero, other;
    const std::vector<int> plain_values = solve(0.1, false, plain);
    check(solve(0.9, false, other) == plain_values && other == plain,
          "the share means nothing without a library");
    const long proposed = levels.count(kProposed);
    check(solve(0.0, true, zero) == plain_values && zero == plain,
          "share 0 leaves the library's moves out");
    check(levels.count(kProposed) == proposed, "none was drawn");
    Score all;
    Settings only = steps(2000);
    only.custom_moves.libraries = {levels.library};
    only.custom_moves.library_share = 1.0;
    long drawn = 0;
    Solver<Levels> solver(only);
    solver.add_move_operator(std::make_unique<Idle>(drawn));
    Levels solution = start;
    all = solver.solve(solution, objective);
    check(drawn == 0 && all == Score{0, 0.0}, "share 1 leaves every other move out");

    // A share that is no number is refused before anything is touched.
    Settings nan = steps(10);
    nan.custom_moves.library_share = std::nan("");
    check_message(message_of<std::invalid_argument>([&] {
                      Solver<Levels> refused(nan);
                      Levels untouched = start;
                      refused.solve(untouched, objective);
                  }),
                  "custom_moves.library_share must be a finite number");
}

// --- (c) what is refused -----------------------------------------------------

template <typename Solution, typename Objective>
std::string refusal(const MoveLibrary* library, Solution solution, int starts) {
    Settings settings = steps(10);
    settings.run.parallel_starts = starts;
    settings.custom_moves.libraries = {library};
    return message_of<std::invalid_argument>([&] {
        Solver<Solution> solver(settings);
        if (starts == 1) {
            Objective objective;
            solver.solve(solution, objective);
        } else {
            solver.solve_multistart(solution, [] { return std::make_unique<Objective>(); });
        }
    });
}

void test_refusals(const Loaded& levels, const Loaded& other_headers) {
    const long engines = levels.count(kEngines);
    const auto refused = [&](const std::function<void(MoveLibrary&)>& change,
                             const std::string& part) {
        MoveLibrary changed = *levels.library;
        change(changed);
        for (int starts : {1, 2}) {
            check_message(refusal<Levels, LevelsObjective>(&changed, some_levels(), starts), part);
        }
    };
    check_message(refusal<Levels, LevelsObjective>(nullptr, some_levels(), 1),
                  "not a move library");
    refused([](MoveLibrary& l) { l.magic = 1; }, "not a move library");
    refused([](MoveLibrary& l) { l.version += 1; },
            "has version 2 of the library interface and this engine version 1");
    refused([](MoveLibrary& l) { l.build = "stdlib=other;headers=older"; },
            "it was built as \"stdlib=other;headers=older\" and");
    refused([](MoveLibrary& l) { l.build = "stdlib=other;headers=older"; },
            "build it again for this installation");
    refused([](MoveLibrary& l) { l.build = "stdlib=other;headers=unset"; },
            "build it with a compiler that has this engine's standard library");
    refused([](MoveLibrary& l) { l.layout += 1; }, "changes the layout of the engine's types");
    refused([](MoveLibrary& l) { l.runtime = [](std::uintptr_t* a) { a[0] = a[1] = a[2] = 1; }; },
            "another copy of the C++ runtime");
    refused(
            [](MoveLibrary& l) {
                l.runtime = [](std::uintptr_t* a) {
                    OPTIMARU_MOVE_LIBRARY_RUNTIME(a);
                    a[1] = 1;
                };
            },
            "allocation functions of its own");
    // Another solution type, named as the source spells it.
    check_message(refusal<Lines, LinesObjective>(levels.library, some_lines(), 1),
                  "(for toy::Levels) cannot be used: this solve searches a toy::Lines");
    check_message(refusal<Lines, LinesObjective>(levels.library, some_lines(), 3),
                  "another solution type");
    Settings settings = steps(10);
    settings.custom_moves.libraries = {levels.library};
    settings.custom_moves.share = std::nan("");
    Levels solution = some_levels();
    LevelsObjective objective;
    check_message(message_of<std::invalid_argument>(
                          [&] { Solver<Levels>(settings).solve(solution, objective); }),
                  "custom_moves.share must be a finite number");
    check(levels.count(kEngines) == engines, "a refused library is never called");

    // One that was really built from other headers (its OPTIMARU_HEADERS_ID).
    const std::string stale =
            refusal<Levels, LevelsObjective>(other_headers.library, some_levels(), 1);
    check_message(stale, "headers=another_version");
    check_message(stale, "build it again for this installation");
    check_message(stale, "levels_library.cpp");
}

// --- (d) a library that throws -----------------------------------------------

void test_failures(const Loaded& levels) {
    const auto fail = [&](const char* how, int starts) {
        setenv("LEVELS_LIBRARY_FAILS", how, 1);
        Settings settings = steps(10);
        settings.run.parallel_starts = starts;
        settings.custom_moves.libraries = {levels.library};
        Solver<Levels> solver(settings);
        Levels solution = some_levels();
        const std::vector<int> values = solution.value;
        const auto solve = [&]() -> std::string {
            try {
                solver.solve_multistart(solution,
                                        [] { return std::make_unique<LevelsObjective>(); });
            } catch (const std::invalid_argument& error) {
                return std::string("invalid_argument: ") + error.what();
            } catch (const std::runtime_error& error) {
                return std::string("runtime_error: ") + error.what();
            }
            return "(no exception)";
        };
        const std::string message = solve();
        check(solve() == message, "a library that failed is asked again by the next solve");
        unsetenv("LEVELS_LIBRARY_FAILS");
        check(solution.value == values, "a library that fails leaves the solution as it was");
        return message;
    };
    for (int starts : {1, 3}) {
        const std::string argument = fail("argument", starts);
        check_message(argument, "invalid_argument: the move library ");
        check_message(argument, " did not add its moves: an argument it does not take");
        check_message(fail("runtime", starts), "runtime_error: the move library ");
        check_message(fail("other", starts), "it threw something that is not a std::exception");
    }
}

// --- (e) the sequence shape --------------------------------------------------

void test_lines(const Loaded& lines) {
    LinesObjective objective;
    std::vector<std::vector<int>> found[2];
    for (ScoreChecks checks : {ScoreChecks::Off, ScoreChecks::Full}) {
        Settings settings = steps(3000);
        settings.run.score_checks = checks;
        settings.custom_moves.libraries = {lines.library};
        settings.custom_moves.library_share = 1.0;
        Lines solution = some_lines();
        objective.rebuild(solution);
        const Score before = objective.score();
        Solver<Lines> solver(settings);
        const Score score = solver.solve(solution, objective);
        objective.rebuild(solution);
        check(score > before && score == objective.score(), "a list move of a library searches");
        std::vector<int> places(solution.place.size(), 0);
        for (const auto& list : solution.lists)
            for (int x : list) ++places[static_cast<std::size_t>(x)];
        bool once = true;
        for (int n : places) once = once && n == 1;
        check(once, "every element is still in one place");
        found[checks == ScoreChecks::Full] = solution.lists;
    }
    check(found[0] == found[1], "the checks do not change the search");
}

// A list move that proposes what it is given.
class ListProposal final : public optimaru::ListBatchMove<Lines> {
public:
    explicit ListProposal(std::vector<ListChange> changes) : changes_(std::move(changes)) {}
    const char* name() const override { return "list_proposal"; }
    bool propose(const Lines&, std::mt19937_64&, std::vector<ListChange>& changes) override {
        changes = changes_;
        return true;
    }

private:
    std::vector<ListChange> changes_;
};

// What a ListBatchMove writes, reports and takes back, without a search around it.
void test_list_batch() {
    Lines lines;
    lines.place = {0, 10, 20, 30, 40, 50, 60, 70};
    lines.lists = {{0, 1, 2, 3, 4}, {5, 6, 7}};
    const std::vector<std::vector<int>> start = lines.lists;
    LinesObjective objective;
    optimaru::Editor<Lines> editor(lines, objective);
    const Score score = editor.score();
    const optimaru::Neighborhoods nearby;
    const std::vector<int> none;
    OperatorContext<Lines> ctx{editor, nearby, none, none};
    std::mt19937_64 rng(1);
    // The elements a move of these changes reports, each once and in order.
    const auto moved = [&](const std::vector<ListChange>& changes) {
        ListProposal move(changes);
        std::vector<int> elements;
        check(move.apply(ctx, rng, elements) == !changes.empty(), "no change is no move");
        std::vector<std::vector<int>> wanted = start;
        for (const ListChange& change : changes) {
            wanted[static_cast<std::size_t>(change.list)] = change.elements;
        }
        check(lines.lists == wanted, "the lists hold what was proposed");
        const Score made = editor.score();
        editor.rebuild();
        check(made == editor.score(), "and the score follows");
        if (!changes.empty()) move.undo_last(ctx);
        check(lines.lists == start && editor.score() == score, "undone");
        std::sort(elements.begin(), elements.end());
        elements.erase(std::unique(elements.begin(), elements.end()), elements.end());
        return elements;
    };
    using Elements = std::vector<int>;
    check(moved({}) == Elements{}, "nothing proposed");
    check(moved({{0, {0, 1, 2, 3, 4}}}) == Elements{}, "a list that stays as it is");
    check(moved({{0, {0, 3, 2, 1, 4}}}) == Elements{1, 2, 3}, "a run turned round");
    check(moved({{0, {0, 1, 3, 4}}, {1, {5, 2, 6, 7}}}) == Elements{2}, "one to another list");
    check(moved({{1, {5, 6, 3, 4}}, {0, {0, 1, 2, 7}}}) == Elements{3, 4, 7}, "ends exchanged");
    check(moved({{0, {}}, {1, {5, 6, 7, 0, 1, 2, 3, 4}}}) == Elements{0, 1, 2, 3, 4},
          "a list emptied");
}

// --- (f), (g) what a move is held to -----------------------------------------

// A move made of three functions, for one broken promise each.
template <typename Solution>
class Scripted final : public MoveOperator<Solution> {
public:
    using Context = OperatorContext<Solution>;
    std::function<bool(Context&)> on_apply = [](Context&) { return false; };
    std::function<void(Context&)> on_undo = [](Context&) {};
    std::function<bool(Score&)> on_preview = [](Score&) { return false; };
    std::function<void(Context&)> on_apply_previewed = [](Context&) {};
    bool unassigns = false;

    const char* name() const override { return "scripted"; }
    bool apply(Context& ctx, std::mt19937_64&, std::vector<int>&) override { return on_apply(ctx); }
    void undo_last(Context& ctx) override { on_undo(ctx); }
    bool previewed(Score& score) const override { return on_preview(score); }
    void apply_previewed(Context& ctx) override { on_apply_previewed(ctx); }
    bool may_unassign() const override { return unassigns; }
};

// A batch move that proposes what it is given.
class Proposal final : public optimaru::BatchMove<Levels> {
public:
    explicit Proposal(std::vector<EntityChange> changes) : changes_(std::move(changes)) {}
    const char* name() const override { return "proposal"; }
    bool propose(const Levels&, std::mt19937_64&, std::vector<EntityChange>& changes) override {
        changes = changes_;
        return true;
    }

private:
    std::vector<EntityChange> changes_;
};

template <typename Objective, typename Solution, typename Expected = std::logic_error>
std::string solve_with(std::unique_ptr<MoveOperator<Solution>> move, Solution solution) {
    Settings settings = steps(50);
    settings.run.score_checks = ScoreChecks::Full;
    settings.moves = {};  // the caller's move alone
    settings.custom_moves.share = 1.0;
    Solver<Solution> solver(settings);
    solver.add_move_operator(std::move(move), 1e9);
    Objective objective;
    return message_of<Expected>([&] { solver.solve(solution, objective); });
}

template <typename Solution, typename Objective>
std::string broken(Solution solution, const std::function<void(Scripted<Solution>&)>& script) {
    auto move = std::make_unique<Scripted<Solution>>();
    script(*move);
    return solve_with<Objective, Solution>(std::move(move), std::move(solution));
}

// A repair of the engine's pools made of a function.
template <typename Solution>
class ScriptedRepair final : public optimaru::RepairOperator<Solution> {
public:
    using Context = optimaru::RepairContext<Solution>;
    using Script = std::function<void(Context&, const std::vector<int>&)>;
    explicit ScriptedRepair(Script script) : script_(std::move(script)) {}
    const char* name() const override { return "scripted_repair"; }
    void recreate(Context& ctx, std::vector<int> ruined, std::mt19937_64&) override {
        script_(ctx, ruined);
    }

private:
    Script script_;
};

// A search that ruins and recreates in every step, with that repair beside the engine's own.
template <typename Objective, typename Solution, typename Expected = std::logic_error>
std::string repair_with(Solution solution, typename ScriptedRepair<Solution>::Script script) {
    Settings settings = steps(50);
    settings.run.score_checks = ScoreChecks::Full;
    settings.strategies.ruin_recreate_weight = 1.0;
    Solver<Solution> solver(settings);
    solver.add_repair_operator(std::make_unique<ScriptedRepair<Solution>>(std::move(script)));
    Objective objective;
    return message_of<Expected>([&] { solver.solve(solution, objective); });
}

// A search that kicks after every step, whose objective goes deaf when what `add` puts into it
// says.
std::string kicks_with(Levels solution, const std::function<void(Solver<Levels>&, bool&)>& add) {
    Settings settings = steps(50);
    settings.run.score_checks = ScoreChecks::Full;
    settings.custom_moves.share = 1.0;
    settings.perturbation.enabled = true;
    settings.perturbation.unimproved_step_trigger = 1;
    settings.perturbation.polish_steps = 5;
    Solver<Levels> solver(settings);
    bool deaf = false;
    add(solver, deaf);
    DeafObjective objective(deaf);
    return message_of<optimaru::ScoreMismatchError>([&] { solver.solve(solution, objective); });
}

void test_contract() {
    using LevelsMove = Scripted<Levels>;
    using LinesMove = Scripted<Lines>;
    Levels four;
    four.values = 9;
    four.target = {4, 4, 4, 4};
    four.value = {4, 4, 4, 4};
    four.pinned = {0, 0, 0, 1};
    const auto levels = [&](const std::function<void(LevelsMove&)>& script) {
        return broken<Levels, LevelsObjective>(four, script);
    };
    const auto lines = [](const std::function<void(LinesMove&)>& script) {
        Lines start;
        start.place = {0, 1, 2, 3, 4, 5};
        start.lists = {{0, 1, 2}, {3, 4, 5}};
        return broken<Lines, LinesObjective>(start, script);
    };

    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(1, 6);
                          return false;
                      };
                  }),
                  "the move scripted broke its contract: it returned false from apply() with the "
                  "solution changed (entity 1 held value 4 and now holds 6)");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(2, 5);
                          return true;
                      };
                      m.on_preview = [](Score& score) {
                          score = {0, -1.0};
                          return true;
                      };
                  }),
                  "previewed a score with the solution changed (entity 2 held value 4 and now "
                  "holds 5)");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, 8);
                          ctx.editor.assign(1, 8);
                          return true;
                      };
                      m.on_undo = [](auto& ctx) { ctx.editor.assign(0, 4); };
                  }),
                  "did not restore the solution in undo_last() (entity 1 held value 4 and now "
                  "holds 8)");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, -1);
                          return true;
                      };
                  }),
                  "left entity 0 without a value");
    // A move that is about leaving entities out says so.
    check(levels([](LevelsMove& m) {
              m.unassigns = true;
              m.on_apply = [](auto& ctx) {
                  if (ctx.editor.solution().value[0] < 0) return false;
                  ctx.editor.assign(0, -1);
                  return true;
              };
              m.on_undo = [](auto& ctx) { ctx.editor.assign(0, 4); };
          }) == "(no exception)",
          "a move that may unassign does");
    {  // An entity without a value takes that of another: as many have one as before.
        Levels open = four;
        open.value[0] = -1;
        LevelsObjective objective;
        objective.rebuild(open);
        optimaru::Editor<Levels> editor(open, objective, ScoreChecks::Full);
        optimaru::MoveContractCheck<Levels> contract(editor);
        const LevelsMove move;
        contract.before_apply(move, 0, false);
        editor.assign(0, 4);
        editor.assign(1, -1);
        contract.after_apply(true, false);
        contract.before_apply(move, 0, false);
        editor.assign(0, -1);
        check_message(message_of<std::logic_error>([&] { contract.after_apply(true, false); }),
                      "it left entity 0 without a value (a MoveOperator or BatchMove that is "
                      "about leaving some out says so in may_unassign())");
    }
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(3, 5);
                          return true;
                      };
                  }),
                  "moved the pinned entity 3");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto&) { return true; };
                      m.on_preview = [](Score& score) {
                          score = {0, 5.0};  // better than anything there is
                          return true;
                      };
                      m.on_apply_previewed = [](auto& ctx) { ctx.editor.assign(0, 5); };
                  }),
                  "previewed the score 0hard/5soft and made a move that scores 0hard/-1soft");
    // The same move, honest.
    check(levels([](LevelsMove& m) {
              m.on_apply = [](auto&) { return true; };
              m.on_preview = [](Score& score) {
                  score = {0, -1.0};
                  return true;
              };
              m.on_apply_previewed = [](auto& ctx) { ctx.editor.assign(0, 5); };
          }) == "(no exception)",
          "a preview that says what it makes");

    const auto proposes = [&](std::vector<EntityChange> changes) {
        return solve_with<LevelsObjective, Levels>(std::make_unique<Proposal>(std::move(changes)),
                                                   four);
    };
    check(proposes({{0, 5}, {1, 3}}) == "(no exception)", "a batch that keeps its contract");
    check_message(proposes({{0, 5}, {1, 5}, {0, 6}}),
                  "the move proposal broke its contract: it proposed entity 0 twice");
    check_message(proposes({{4, 5}}), "proposed entity 4 of 4 (numbered from 0)");
    check_message(proposes({{-1, 5}}), "proposed entity -1 of 4");
    check_message(proposes({{2, 9}}), "proposed value 9 of 9 (numbered from 0) for entity 2");
    check_message(proposes({{2, -2}}), "proposed value -2 of 9");
    check_message(proposes({{3, 5}}), "proposed the pinned entity 3");
    check_message(proposes({{0, 5}, {2, -1}}), "proposed to leave entity 2 without a value");

    const auto proposes_lists = [](std::vector<ListChange> changes) {
        Lines start;
        start.place = {0, 1, 2, 3, 4, 5};
        start.lists = {{0, 1, 2}, {3, 4, 5}};
        return solve_with<LinesObjective, Lines>(std::make_unique<ListProposal>(std::move(changes)),
                                                 start);
    };
    check(proposes_lists({{0, {2, 1}}, {1, {3, 0, 4, 5}}}) == "(no exception)",
          "a list move that keeps its contract");
    check_message(proposes_lists({{0, {2, 1, 0}}, {1, {3, 4, 5}}, {0, {0, 1, 2}}}),
                  "the move list_proposal broke its contract: it proposed list 0 twice");
    check_message(proposes_lists({{2, {}}}), "proposed list 2 of 2 (numbered from 0)");
    check_message(proposes_lists({{-1, {}}}), "proposed list -1 of 2");
    check_message(proposes_lists({{1, {3, 4, 6}}}), "proposed element 6 of 6 (numbered from 0)");
    check_message(proposes_lists({{1, {3, -1, 5}}}), "proposed element -1 of 6");
    check_message(proposes_lists({{1, {3, 5}}}), "proposed to leave element 4 out of every list");
    check_message(proposes_lists({{1, {3, 4, 5, 4}}}), "proposed element 4 in two places");
    check_message(proposes_lists({{0, {0, 1, 2, 4}}}),
                  "proposed element 4 and not list 1, which holds it (a move names every list "
                  "that changes)");
    check_message(proposes_lists({{0, {0, 1}}, {1, {3, 4, 5, 1}}}),
                  "proposed element 1 in two places");

    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.remove(0, 1);
                          return true;
                      };
                  }),
                  "left element 1 out of every list");
    // A list has no place for an element that is left out, so a move may not leave one out.
    check_message(lines([](LinesMove& m) {
                      m.unassigns = true;
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.remove(0, 1);
                          return true;
                      };
                  }),
                  "left element 1 out of every list");
    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.insert(1, 0, 2);
                          return true;
                      };
                  }),
                  "put element 2 in two places");
    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.reverse(0, 0, 1);
                          ctx.editor.solution().lists[0][2] = 6;
                          return true;
                      };
                  }),
                  "put element 6 of 6 (numbered from 0) in list 0");
    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.reverse(1, 0, 2);
                          return false;
                      };
                  }),
                  "returned false from apply() with the solution changed (list 1 differs)");
    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.insert(1, 0, ctx.editor.remove(0, 0));
                          return true;
                      };
                      m.on_undo = [](auto& ctx) {
                          ctx.editor.insert(0, 1, ctx.editor.remove(1, 0));
                      };
                  }),
                  "did not restore the solution in undo_last() (list 0 differs)");

    // Past the editor: which list, and of the entities how many. Where the editor has as many
    // writes as there are changes, the score shows it, with the move's name.
    check_message(lines([](LinesMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.reverse(0, 0, 2);
                          std::swap(ctx.editor.solution().lists[1][0],
                                    ctx.editor.solution().lists[1][2]);
                          return true;
                      };
                  }),
                  "it wrote to list 1 without ctx.editor (a move that writes to a list itself does "
                  "so between begin_list_edit() and end_list_edit())");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, 5);
                          ctx.editor.solution().value[1] = 5;
                          return true;
                      };
                  }),
                  "it wrote to the solution without ctx.editor (entities changed: 2, writes "
                  "through it: 1)");
    check_message(levels([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, 5);
                          ctx.editor.score();  // work of the move, and no write
                          ctx.editor.count_work(3);
                          ctx.editor.solution().value[1] = 5;
                          return true;
                      };
                  }),
                  "(entities changed: 2, writes through it: 1)");
    const auto score_shows = [&](const std::function<void(LevelsMove&)>& script) {
        auto move = std::make_unique<LevelsMove>();
        script(*move);
        return solve_with<LevelsObjective, Levels, optimaru::ScoreMismatchError>(std::move(move),
                                                                                 four);
    };
    const std::string named =
            "in a step of the move scripted, whose every write has to go through ctx.editor";
    check_message(score_shows([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, 5);
                          ctx.editor.assign(0, 6);
                          ctx.editor.solution().value[1] = 5;
                          return true;
                      };
                  }),
                  named);
    check_message(score_shows([](LevelsMove& m) {
                      m.on_apply = [](auto& ctx) {
                          ctx.editor.assign(0, 5);
                          return true;
                      };
                      m.on_undo = [](auto& ctx) { ctx.editor.solution().value[0] = 4; };
                  }),
                  named);

    // So does a repair's. What the engine writes after a move or a repair is not theirs: here the
    // objective is wrong from the end of theirs on, and a kick or its polish is what shows it.
    check_message(repair_with<LevelsObjective, Levels, optimaru::ScoreMismatchError>(
                          four,
                          [](auto& ctx, const auto& ruined) {
                              for (int e : ruined) ctx.editor.assign(e, 4);
                              ctx.editor.solution().value[3] = 5;
                          }),
                  "in a step of the repair scripted_repair, whose every write has to go through "
                  "ctx.editor");
    const std::string after_move = kicks_with(four, [](Solver<Levels>& solver, bool& deaf) {
        auto move = std::make_unique<LevelsMove>();
        move->on_apply = [](auto& ctx) {
            ctx.editor.assign(0, 5);
            return true;
        };
        move->on_undo = [&deaf](auto& ctx) {
            ctx.editor.assign(0, 4);
            deaf = true;
        };
        solver.add_move_operator(std::move(move), 1e9);
    });
    const std::string after_repair = kicks_with(four, [](Solver<Levels>& solver, bool& deaf) {
        solver.add_repair_operator(
                std::make_unique<ScriptedRepair<Levels>>([&deaf](auto& ctx, const auto& ruined) {
                    for (int e : ruined) ctx.editor.assign(e, 4);
                    deaf = true;
                }));
    });
    for (const std::string& message : {after_move, after_repair}) {
        check_message(message, "Score corruption: ");
        check(!contains(message, "in a step of"), "which names nobody");
    }

    // A repair in the engine's pools puts back all it got, through the index.
    const auto repairs_levels = [&](ScriptedRepair<Levels>::Script script) {
        return repair_with<LevelsObjective, Levels>(four, std::move(script));
    };
    const auto repairs_lines = [](ScriptedRepair<Lines>::Script script) {
        return repair_with<LinesObjective, Lines>(some_lines(), std::move(script));
    };
    check(repairs_levels([](auto& ctx, const auto& ruined) {
              for (int e : ruined) ctx.editor.assign(e, 4);
          }) == "(no exception)",
          "a repair that keeps its contract");
    const std::string idle = repairs_levels([](auto&, const auto&) {});
    check_message(idle, "the repair scripted_repair broke its contract: it got ");
    check_message(idle, " to put back and placed 0");
    check(repairs_lines([](auto& ctx, const auto& ruined) {
              for (int x : ruined) ctx.index.insert_at(ctx.editor, 1, 0, x);
          }) == "(no exception)",
          "a list repair that keeps its contract");
    check_message(repairs_lines([](auto& ctx, const auto& ruined) {
                      for (int x : ruined) ctx.index.insert_at(ctx.editor, 1, 0, x);
                      ctx.index.remove_at(ctx.editor, 1, 0);
                  }),
                  " to put back and placed ");
    check_message(repairs_lines([](auto& ctx, const auto& ruined) {
                      for (int x : ruined) ctx.editor.insert(1, 0, x);
                  }),
                  " past the element index (RepairContext::index)");

    // All it got: an entity that had no value before the ruin is among them, and gets one from the
    // engine's repair too.
    {
        const optimaru::RuinRecreateSettings settings;
        const optimaru::Neighborhoods nearby;
        optimaru::ElementIndex<Levels> index;
        optimaru::GreedyRepair<Levels> greedy(index, nearby, settings);
        std::vector<optimaru::CustomRepair<Levels>> custom;
        custom.push_back({std::make_unique<ScriptedRepair<Levels>>(
                                  [](auto& ctx, const auto&) { ctx.editor.assign(1, 4); }),
                          false});
        optimaru::RepairPool<Levels> pool(greedy, index, nearby, settings, custom);
        const auto recreated = [&](int drawn, int& first) {
            Levels open = four;
            open.value[0] = -1;
            LevelsObjective costs;
            optimaru::Editor<Levels> editor(open, costs, ScoreChecks::Full);
            std::mt19937_64 rng(1);
            greedy.ruin(editor, {0, 1});
            const std::string message = message_of<std::logic_error>(
                    [&] { pool.recreate(drawn, editor, {0, 1}, rng); });
            first = open.value[0];
            return message;
        };
        int first = -1;
        check(recreated(0, first) == "(no exception)" && first == 4,
              "the greedy repair gives a value to an entity that had none");
        check_message(recreated(1, first),
                      "the repair scripted_repair broke its contract: it got 2 to put back and "
                      "placed 1");
    }

    // Out of range: before anything is written, in every write of the editor, and before the
    // objective reads what a move wrote to a list by itself.
    const auto levels_write = [&](const std::function<void(optimaru::Editor<Levels>&)>& write) {
        return levels([&](LevelsMove& m) {
            m.on_apply = [write](auto& ctx) {
                write(ctx.editor);
                return true;
            };
        });
    };
    const auto lines_write = [&](const std::function<void(optimaru::Editor<Lines>&)>& write) {
        return lines([&](LinesMove& m) {
            m.on_apply = [write](auto& ctx) {
                write(ctx.editor);
                return true;
            };
        });
    };
    check_message(levels_write([](auto& e) { e.assign(4, 0); }),
                  "the move scripted broke its contract: it wrote entity 4 of 4 (numbered from 0)");
    check_message(levels_write([](auto& e) { e.assign(-1, 0); }), "it wrote entity -1 of 4");
    check_message(levels_write([](auto& e) { e.assign(0, 9); }), "it wrote value 9 of 9");
    check_message(levels_write([](auto& e) { e.assign(0, -2); }), "it wrote value -2 of 9");
    check_message(lines_write([](auto& e) { e.remove(2, 0); }), "it wrote list 2 of 2");
    check_message(lines_write([](auto& e) { e.remove(0, 3); }), "it wrote position 3 of 3");
    check_message(lines_write([](auto& e) { e.insert(0, 4, 1); }), "it wrote position 4 of 4");
    check_message(lines_write([](auto& e) { e.insert(0, 0, 6); }), "it wrote element 6 of 6");
    check_message(lines_write([](auto& e) { e.reverse(0, 1, 3); }), "it wrote position 3 of 3");
    check_message(lines_write([](auto& e) { e.reverse(0, 0, -2); }), "it wrote position -2 of 3");
    check_message(lines_write([](auto& e) { e.begin_list_edit(-1); }), "it wrote list -1 of 2");
    check_message(lines_write([](auto& e) {
                      e.begin_list_edit(0);
                      e.solution().lists[0][1] = 6;
                      e.end_list_edit(0);
                  }),
                  "it wrote element 6 of 6");
    check_message(repairs_levels([](auto& ctx, const auto& ruined) {
                      for (int e : ruined) ctx.editor.assign(e, 9);
                  }),
                  "the repair scripted_repair broke its contract: it wrote value 9 of 9");

    // The solution is what it was, and what is in range goes through, an empty segment too.
    Levels values = some_levels();
    LevelsObjective value_costs;
    optimaru::Editor<Levels> value_editor(values, value_costs);
    const std::vector<int> value_before = values.value;
    message_of<std::logic_error>([&] { value_editor.assign(0, values.values); });
    check(values.value == value_before, "a refused value is not written");
    Lines lines_now = some_lines();
    lines_now.lists.emplace_back();
    LinesObjective line_costs;
    optimaru::Editor<Lines> line_editor(lines_now, line_costs);
    const auto lists_before = lines_now.lists;
    message_of<std::logic_error>([&] { line_editor.insert(0, 0, 99); });
    line_editor.reverse(static_cast<int>(lists_before.size()) - 1, 0, -1);
    check(lines_now.lists == lists_before, "nor is an element, and an empty list can be reversed");
}

// --- (h) a library's moves without ScoreChecks::Full -------------------------

void test_library_checks(const Loaded& levels) {
    const auto breaks = [&](const char* how, ScoreChecks checks) {
        setenv("LEVELS_LIBRARY_BREAKS", how, 1);
        Settings settings = steps(40000);
        settings.run.score_checks = checks;
        settings.custom_moves.libraries = {levels.library};
        settings.custom_moves.library_share = 1.0;
        settings.strategies.ruin_recreate_weight = 1.0;  // for its repair, which is no move
        Solver<Levels> solver(settings);
        Levels solution = some_levels();
        LevelsObjective objective;
        const std::string message =
                message_of<std::logic_error>([&] { solver.solve(solution, objective); });
        unsetenv("LEVELS_LIBRARY_BREAKS");
        return message;
    };
    for (ScoreChecks checks : {ScoreChecks::Off, ScoreChecks::Full}) {
        check_message(breaks("leaves out", checks),
                      "the move leaves_out broke its contract: it left entity 1 without a value");
        check_message(breaks("repairs nothing", checks),
                      "the repair puts_nothing_back broke its contract: it got ");
        // One step in a thousand, after 30000 steps of the move beside it.
        check_message(breaks("seldom leaves out", checks),
                      "the move leaves_out broke its contract: it left entity 1 without a value");
    }
    // What a library's move proposes and writes is looked at in every step, also long after the
    // first ones, whose looks at the whole solution are over by then.
    check_message(breaks("proposes twice", ScoreChecks::Off),
                  "the move proposes_twice broke its contract: it proposed entity 0 twice");
    check_message(breaks("writes past the end", ScoreChecks::Off),
                  "the move writes_past_the_end broke its contract: it wrote value 50 of 50");

    // How long the first steps are: until a move, or a repair, has had a million variables looked
    // at, whatever the others have had. Not the moves and repairs that the program itself adds.
    Levels solution = some_levels(999);
    LevelsObjective objective;
    optimaru::Editor<Levels> editor(solution, objective);
    const Scripted<Levels> move;
    const int value = solution.value[0];
    const auto looked = [&](optimaru::MoveContractCheck<Levels>& contract, std::size_t entry,
                            bool library) {
        contract.before_apply(move, entry, library);
        editor.assign(0, value == 0 ? 1 : 0);
        const std::string message =
                message_of<std::logic_error>([&] { contract.after_apply(false, false); });
        editor.assign(0, value);
        return message != "(no exception)";
    };
    optimaru::MoveContractCheck<Levels> contract(editor);
    int checked = 0;
    for (int step = 0; step < 1500; ++step) checked += looked(contract, 7, true);
    check(checked == 1000, "the first thousand steps on a thousand variables");
    check(looked(contract, 8, true) && looked(contract, 6, true),
          "each move has first steps of its own");
    check(!looked(contract, 5, false), "not the moves of the program");
    {
        const optimaru::RuinRecreateSettings lns;
        const optimaru::Neighborhoods nearby;
        optimaru::ElementIndex<Levels> index;
        optimaru::GreedyRepair<Levels> greedy(index, nearby, lns);
        std::vector<optimaru::CustomRepair<Levels>> custom;
        for (const bool library : {true, true, false}) {
            custom.push_back({std::make_unique<ScriptedRepair<Levels>>([](auto&, const auto&) {}),
                              library});  // puts nothing back
        }
        optimaru::RepairPool<Levels> pool(greedy, index, nearby, lns, custom);
        std::mt19937_64 rng(1);
        const auto told = [&](int drawn) {
            greedy.ruin(editor, {0});
            const std::string message =
                    message_of<std::logic_error>([&] { pool.recreate(drawn, editor, {0}, rng); });
            editor.assign(0, value);
            return message != "(no exception)";
        };
        checked = 0;
        for (int step = 0; step < 1500; ++step) checked += told(1);
        check(checked == 1000, "the first thousand times that a repair runs");
        check(told(2), "each repair has first times of its own");
        check(!told(3), "not the repairs of the program");
    }
    Settings settings = steps(50);
    settings.strategies.ruin_recreate_weight = 1.0;
    Solver<Levels> solver(settings);
    int repairs = 0;
    solver.add_repair_operator(std::make_unique<ScriptedRepair<Levels>>(
            [&](auto&, const auto&) { ++repairs; }));  // puts nothing back
    solver.solve(solution, objective);
    check(repairs > 0, "not its repairs");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::printf("usage: %s <levels library> <lines library> <library of other headers>\n",
                    argv[0]);
        return 1;
    }
    const Loaded levels = load(argv[1]);
    const Loaded lines = load(argv[2]);
    const Loaded other_headers = load(argv[3]);
    test_engines(levels);
    test_share(levels);
    test_refusals(levels, other_headers);
    test_failures(levels);
    test_lines(lines);
    test_list_batch();
    test_contract();
    test_library_checks(levels);
    if (failures) {
        std::printf("FAILED\n");
        return 1;
    }
    std::printf("ALL PASSED\n");
    return 0;
}
