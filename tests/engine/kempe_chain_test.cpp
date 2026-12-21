// optimaru::KempeChainMove, the generic Kempe chain move of the assignment shape, on
// graph colouring (hard: -1 per edge whose ends share a colour; soft: a cost per node
// and colour):
//   (a) the component equals a brute-force search from the same entity and values,
//       and the move changes exactly its members, a <-> b
//   (b) from a proper colouring, every swap keeps the colouring proper
//   (c) undo restores every value and the score exactly
//   (d) the incremental score equals a full recompute after every apply and undo
//       (ScoreChecks::Full)
//   (e) the size cap and pinned entities are honoured; exchangeable() and
//       draw_partner() are obeyed; a relation that appends other values,
//       duplicates and the entity itself gives the same components; nothing
//       movable (all pinned, all unassigned) means no move and no change
//   (e') draw_partner() with the drawn entity is preferred to the form without
//       it; admit() refuses an entity before anything is applied
//   (f) a stop request ends a dense search, counted on the entries examined
//   (g) a solve with the move registered, under ScoreChecks::Full
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/small/kempe_chain.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/testing/check.hpp"

using optimaru::Score;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

struct Colouring {
    int colours = 0;
    std::vector<std::vector<int>> adjacent;  // [node] -> nodes
    std::vector<std::vector<long>> cost;     // [node][colour]
    std::vector<int> colour;                 // decision; -1 = none
    std::vector<char> pinned;                // empty = none
};

}  // namespace

template <>
struct optimaru::SolutionTraits<Colouring> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const Colouring& s) { return static_cast<int>(s.colour.size()); }
    static int value_count(const Colouring& s) { return s.colours; }
    static int value_of(const Colouring& s, int e) { return s.colour[e]; }
    static void assign(Colouring& s, int e, int v) { s.colour[e] = v; }
    static bool is_pinned(const Colouring& s, int e) { return !s.pinned.empty() && s.pinned[e]; }
};

namespace {

class ColouringObjective final : public optimaru::Objective<Colouring> {
public:
    void rebuild(Colouring& s) override {
        s_ = &s;
        clashes_ = 0;
        cost_ = 0;
        for (int x = 0; x < static_cast<int>(s.colour.size()); ++x) {
            if (s.colour[x] < 0) continue;
            cost_ += s.cost[x][s.colour[x]];
            for (int y : s.adjacent[x])
                if (y < x && s.colour[y] == s.colour[x]) ++clashes_;
        }
    }
    void before_assign(int x) override { delta(x, -1); }
    void after_assign(int x) override { delta(x, +1); }
    Score score() override { return {-clashes_, -static_cast<double>(cost_)}; }

private:
    void delta(int x, int sign) {
        const int c = s_->colour[x];
        if (c < 0) return;
        cost_ += sign * s_->cost[x][c];
        for (int y : s_->adjacent[x])
            if (s_->colour[y] == c) clashes_ += sign;
    }
    Colouring* s_ = nullptr;
    std::int64_t clashes_ = 0;
    long cost_ = 0;
};

// Two nodes conflict when an edge joins them. `loose` appends every neighbour,
// whatever its colour; `messy` also appends each one twice and the node itself.
// The move must skip what does not hold the value and what it has seen.
struct EdgeRelation : optimaru::KempeRelation<Colouring> {
    bool loose = false;
    bool messy = false;
    void neighbours(const Colouring& s, int x, int value, std::vector<int>& out) const {
        if (messy) out.push_back(x);
        for (int y : s.adjacent[x]) {
            if (!loose && !messy && s.colour[y] != value) continue;
            out.push_back(y);
            if (messy) out.push_back(y);
        }
        if (messy) out.push_back(x);
    }
};

// The second value proposed by the relation: colours pair up as {0, 1}, {2, 3},
// ..., and a node only trades within its pair. exchangeable() refuses everything,
// so a move that asked it would never happen.
struct PairedColours : EdgeRelation {
    bool exchangeable(const Colouring&, int, int) const { return false; }
    int draw_partner(const Colouring& s, int a, std::mt19937_64&) const {
        const int b = a ^ 1;
        return b < s.colours ? b : -1;
    }
};

struct RefusingPartner : EdgeRelation {
    int draw_partner(const Colouring&, int, std::mt19937_64&) const { return -1; }
};

// Colour 0 is out of play: it is never exchanged.
struct KeepColourZero : EdgeRelation {
    bool exchangeable(const Colouring&, int a, int b) const { return a != 0 && b != 0; }
};

// The second value from the drawn entity: node x trades colour a for a ^ 1 when
// x is even, and refuses when it is odd. It records the entity and value it was
// asked about. The three-argument form is there too and must not be used.
struct EntityPartner : EdgeRelation {
    mutable int askedEntity = -1;
    mutable int askedValue = -1;
    int draw_partner(const Colouring& s, int x, int a, std::mt19937_64&) const {
        askedEntity = x;
        askedValue = a;
        const int b = a ^ 1;
        return x % 2 == 0 && b < s.colours ? b : -1;
    }
    int draw_partner(const Colouring&, int, std::mt19937_64&) const { return -1; }
};

// Nodes divisible by 3 never move, and no node goes to colour 0: admit() says so
// for every entity the search reaches. It records any call whose value or other
// value was not the entity's own colour and the pair's other one.
struct AdmitSome : EdgeRelation {
    mutable bool consistent = true;
    mutable int calls = 0;
    bool admit(const Colouring& s, int x, int value, int other) const {
        ++calls;
        consistent &= s.colour[x] == value && value != other;
        return x % 3 != 0 && other != 0;
    }
};

struct NothingExchanges {
    void neighbours(const Colouring&, int, int, std::vector<int>&) const {}
    bool exchangeable(const Colouring&, int, int) const { return false; }
};

// A random graph, properly coloured greedily with max degree + 1 colours.
Colouring randomGraph(int n, double density, unsigned seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    Colouring s;
    s.adjacent.assign(n, {});
    for (int x = 0; x < n; ++x)
        for (int y = x + 1; y < n; ++y)
            if (unit(rng) < density) {
                s.adjacent[x].push_back(y);
                s.adjacent[y].push_back(x);
            }
    std::size_t degree = 0;
    for (const auto& a : s.adjacent) degree = std::max(degree, a.size());
    s.colours = static_cast<int>(degree) + 1;
    s.cost.assign(n, std::vector<long>(s.colours));
    for (auto& row : s.cost)
        for (long& c : row) c = static_cast<long>(rng() % 10);
    s.colour.assign(n, -1);
    for (int x = 0; x < n; ++x) {
        std::vector<char> used(s.colours, 0);
        for (int y : s.adjacent[x])
            if (s.colour[y] >= 0) used[s.colour[y]] = 1;
        int c = 0;
        while (used[c]) ++c;
        s.colour[x] = c;
    }
    return s;
}

// A path 0 - 1 - ... - (n-1), coloured 0, 1, 0, 1, ...: every Kempe chain is the
// whole path.
Colouring path(int n) {
    Colouring s;
    s.colours = 2;
    s.adjacent.assign(n, {});
    for (int x = 0; x + 1 < n; ++x) {
        s.adjacent[x].push_back(x + 1);
        s.adjacent[x + 1].push_back(x);
    }
    s.cost.assign(n, std::vector<long>(2, 0));
    for (int x = 0; x < n; ++x) s.colour.push_back(x % 2);
    return s;
}

// The component by brute force: every node reachable from `start` along edges
// whose ends hold a and b.
std::set<int> bruteComponent(const Colouring& s, int start, int a, int b) {
    std::set<int> seen{start};
    std::vector<int> stack{start};
    while (!stack.empty()) {
        const int x = stack.back();
        stack.pop_back();
        const int other = s.colour[x] == a ? b : a;
        for (int y : s.adjacent[x])
            if (s.colour[y] == other && seen.insert(y).second) stack.push_back(y);
    }
    return seen;
}

bool proper(const Colouring& s) {
    for (int x = 0; x < static_cast<int>(s.colour.size()); ++x)
        for (int y : s.adjacent[x])
            if (s.colour[x] == s.colour[y]) return false;
    return true;
}

// Drives a move by hand on an editor that checks every score against a full
// recompute.
template <typename Relation>
struct Bench {
    Colouring& s;
    ColouringObjective objective;
    optimaru::Editor<Colouring> editor;
    optimaru::Neighborhoods nearby;
    std::vector<int> noLists;
    optimaru::OperatorContext<Colouring> ctx;
    optimaru::KempeChainMove<Colouring, Relation> move;
    std::mt19937_64 rng;
    std::vector<int> touched;
    bool mismatch = false;

    Bench(Colouring& solution, Relation relation, optimaru::KempeChainSettings settings,
          unsigned seed)
        : s(solution),
          editor(solution, objective, optimaru::ScoreChecks::Full),
          ctx{editor, nearby, noLists, noLists},
          move(std::move(relation), settings),
          rng(seed) {}

    bool apply() {
        touched.clear();
        return move.apply(ctx, rng, touched);
    }
    void undo() { move.undo_last(ctx); }
    Score score() {
        try {
            return editor.score();
        } catch (const optimaru::ScoreMismatchError&) {
            mismatch = true;
            return {};
        }
    }
};

enum class Mode { exact, loose, messy };

void testComponentsAndUndo(Mode mode) {
    std::printf("== Kempe chain on a random graph%s ==\n",
                mode == Mode::exact   ? ""
                : mode == Mode::loose ? " (loose relation)"
                                      : " (relation with other values, duplicates and itself)");
    const bool loose = mode == Mode::loose;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        Colouring s = randomGraph(40, 0.15, seed);
        check(proper(s), "the greedy colouring is proper");
        EdgeRelation relation;
        relation.loose = loose;
        relation.messy = mode == Mode::messy;
        Bench<EdgeRelation> bench(s, relation, {40, 8}, seed);
        int applied = 0, componentOk = 0, changesOk = 0, undoOk = 0, properOk = 0, sizes = 0;
        for (int step = 0; step < 3000; ++step) {
            const Colouring before = s;
            const Score scoreBefore = bench.score();
            if (!bench.apply()) {
                if (s.colour == before.colour) ++undoOk;  // a refusal changes nothing
                ++changesOk, ++componentOk, ++properOk;
                continue;
            }
            ++applied;
            const auto& members = bench.move.last_component();
            sizes += static_cast<int>(members.size());
            const int start = members[0];
            const int a = before.colour[start];
            const int b = s.colour[start];
            const std::set<int> expected = bruteComponent(before, start, a, b);
            const std::set<int> got(members.begin(), members.end());
            if (got == expected && got.size() == members.size() &&
                std::set<int>(bench.touched.begin(), bench.touched.end()) == got)
                ++componentOk;
            bool changes = true;
            for (int x = 0; x < static_cast<int>(s.colour.size()); ++x) {
                const int want = !got.count(x) ? before.colour[x] : before.colour[x] == a ? b : a;
                if (s.colour[x] != want) changes = false;
            }
            if (changes) ++changesOk;
            if (proper(s)) ++properOk;
            bench.score();
            if (step % 2 == 0) {  // undo every other move, keep the rest
                bench.undo();
                if (s.colour == before.colour && bench.score() == scoreBefore) ++undoOk;
            } else {
                ++undoOk;
            }
        }
        check(applied > 1000, "most draws are applied (" + std::to_string(applied) + ")");
        check(sizes > applied, "some components hold more than the drawn entity");
        check(componentOk == 3000, "every component equals the brute-force one");
        check(changesOk == 3000, "a move changes exactly its component, a <-> b");
        check(properOk == 3000, "the colouring stays proper");
        check(undoOk == 3000, "undo restores every value and the score");
        check(!bench.mismatch, "incremental score equals a full recompute throughout");
    }
}

void testCap() {
    std::printf("== Kempe chain: the size cap ==\n");
    {
        Colouring s = path(10);
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {9, 8}, 1);
        int refused = 0;
        for (int i = 0; i < 50; ++i) refused += bench.apply() ? 0 : 1;
        check(refused == 50, "a chain of 10 is refused under a cap of 9");
        check(s.colour == path(10).colour, "a refused move changes nothing");
    }
    {
        Colouring s = path(10);
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {10, 8}, 1);
        check(bench.apply() && bench.move.last_component().size() == 10,
              "a chain of 10 is swapped under a cap of 10");
        bool flipped = true;
        for (int x = 0; x < 10; ++x) flipped = flipped && s.colour[x] == 1 - x % 2;
        check(flipped, "the whole path changes colour");
        bench.undo();
        check(s.colour == path(10).colour, "undo restores the path");
        check(!bench.mismatch, "incremental score equals a full recompute");
    }
    {
        Colouring s = path(10);
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {1, 8}, 1);
        check(!bench.apply(), "a cap of 1 refuses an entity with a conflicting neighbour");
    }
    bool threw = false;
    try {
        optimaru::KempeChainMove<Colouring, EdgeRelation> bad(EdgeRelation{}, {0, 8});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "a cap below 1 is refused");
}

void testPinning() {
    std::printf("== Kempe chain: pinned entities ==\n");
    {
        Colouring s = path(10);
        s.pinned.assign(10, 0);
        s.pinned[9] = 1;
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {64, 8}, 2);
        int refused = 0;
        for (int i = 0; i < 50; ++i) refused += bench.apply() ? 0 : 1;
        check(refused == 50, "a chain that reaches a pinned entity is refused");
        check(s.colour == path(10).colour, "nothing changes");
    }
    {
        Colouring s = randomGraph(40, 0.15, 7);
        s.pinned.assign(40, 0);
        for (int x = 0; x < 40; x += 5) s.pinned[x] = 1;
        const std::vector<int> start = s.colour;
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {40, 8}, 3);
        int applied = 0, refused = 0;
        bool pinnedKept = true, noPinnedMember = true;
        for (int i = 0; i < 3000; ++i) {
            if (bench.apply()) {
                ++applied;
                for (int x : bench.move.last_component()) noPinnedMember &= s.pinned[x] == 0;
            } else {
                ++refused;
            }
            for (int x = 0; x < 40; x += 5) pinnedKept &= s.colour[x] == start[x];
        }
        check(applied > 0 && refused > 0, "some chains swap, some reach a pin");
        check(pinnedKept, "no pinned entity ever changes");
        check(noPinnedMember, "no swapped component holds a pinned entity");
        check(proper(s), "the colouring stays proper");
        check(!bench.mismatch, "incremental score equals a full recompute");
    }
}

void testExchangeable() {
    std::printf("== Kempe chain: exchangeable values ==\n");
    {
        Colouring s = randomGraph(40, 0.15, 5);
        const std::vector<int> start = s.colour;
        Bench<KeepColourZero> bench(s, KeepColourZero{}, {40, 8}, 4);
        int applied = 0;
        bool zeroKept = true;
        for (int i = 0; i < 2000; ++i) {
            applied += bench.apply() ? 1 : 0;
            for (int x = 0; x < 40; ++x) zeroKept &= (s.colour[x] == 0) == (start[x] == 0);
        }
        check(applied > 0, "other values still exchange");
        check(zeroKept, "nothing enters or leaves a value the relation keeps out");
    }
    {
        Colouring s = randomGraph(20, 0.2, 6);
        const std::vector<int> start = s.colour;
        Bench<NothingExchanges> bench(s, NothingExchanges{}, {40, 8}, 5);
        int applied = 0;
        for (int i = 0; i < 100; ++i) applied += bench.apply() ? 1 : 0;
        check(applied == 0 && s.colour == start, "no exchangeable pair: no move, no change");
    }
}

void testNothingMovable() {
    std::printf("== Kempe chain: nothing movable ==\n");
    const std::vector<int> sentinel{-7, -8};
    {
        Colouring s = randomGraph(20, 0.2, 8);
        s.pinned.assign(20, 1);
        const std::vector<int> start = s.colour;
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {40, 8}, 9);
        int applied = 0;
        bool untouched = true;
        for (int i = 0; i < 100; ++i) {
            bench.touched = sentinel;
            applied += bench.move.apply(bench.ctx, bench.rng, bench.touched) ? 1 : 0;
            untouched &= bench.touched == sentinel;
        }
        check(applied == 0, "all pinned: apply() returns false");
        check(untouched && s.colour == start, "all pinned: entities and values unchanged");
    }
    {
        Colouring s = randomGraph(20, 0.2, 9);
        s.colour.assign(20, -1);
        Bench<EdgeRelation> bench(s, EdgeRelation{}, {40, 8}, 10);
        int applied = 0;
        bool untouched = true;
        for (int i = 0; i < 100; ++i) {
            bench.touched = sentinel;
            applied += bench.move.apply(bench.ctx, bench.rng, bench.touched) ? 1 : 0;
            untouched &= bench.touched == sentinel;
        }
        check(applied == 0, "all unassigned: apply() returns false");
        check(untouched && s.colour == std::vector<int>(20, -1),
              "all unassigned: entities and values unchanged");
    }
}

void testDrawPartner() {
    std::printf("== Kempe chain: draw_partner ==\n");
    {
        Colouring s = randomGraph(40, 0.15, 12);
        const std::vector<int> start = s.colour;
        Bench<PairedColours> bench(s, PairedColours{}, {40, 8}, 13);
        int applied = 0;
        bool inPair = true;
        for (int i = 0; i < 2000; ++i) {
            applied += bench.apply() ? 1 : 0;
            for (int x = 0; x < 40; ++x) inPair &= (s.colour[x] >> 1) == (start[x] >> 1);
        }
        check(applied > 1000, "the proposed value is used, exchangeable() is not asked");
        check(inPair, "every node stays in its pair of colours");
        check(proper(s), "the colouring stays proper");
        check(!bench.mismatch, "incremental score equals a full recompute");
    }
    {
        Colouring s = randomGraph(20, 0.2, 14);
        const std::vector<int> start = s.colour;
        Bench<RefusingPartner> bench(s, RefusingPartner{}, {40, 8}, 15);
        int applied = 0;
        for (int i = 0; i < 100; ++i) applied += bench.apply() ? 1 : 0;
        check(applied == 0 && s.colour == start, "draw_partner -1: no move, no change");
    }
}

void testEntityPartnerAndAdmit() {
    std::printf("== Kempe chain: draw_partner with the entity, admit ==\n");
    {
        Colouring s = randomGraph(40, 0.15, 21);
        const std::vector<int> start = s.colour;
        Bench<EntityPartner> bench(s, EntityPartner{}, {40, 8}, 22);
        int applied = 0;
        bool askedRight = true, inPair = true;
        for (int i = 0; i < 2000; ++i) {
            const std::vector<int> before = s.colour;
            const bool ok = bench.apply();
            applied += ok ? 1 : 0;
            if (ok) {
                const int first = bench.move.last_component().front();
                const auto& r = bench.move.relation();
                askedRight &=
                        r.askedEntity == first && r.askedValue == before[first] && first % 2 == 0;
            }
            for (int x = 0; x < 40; ++x) inPair &= (s.colour[x] >> 1) == (start[x] >> 1);
        }
        check(applied > 500, "the entity form proposes the value, the other form is not used");
        check(askedRight, "it is asked about the drawn entity and its value");
        check(inPair && proper(s), "every node stays in its pair, the colouring stays proper");
        check(!bench.mismatch, "incremental score equals a full recompute");
    }
    {
        Colouring s = randomGraph(40, 0.15, 23);
        const std::vector<int> start = s.colour;
        Bench<AdmitSome> bench(s, AdmitSome{}, {40, 8}, 24);
        int applied = 0, refused = 0;
        bool kept = true, unchangedOnRefusal = true;
        for (int i = 0; i < 3000; ++i) {
            const std::vector<int> before = s.colour;
            if (bench.apply()) {
                ++applied;
            } else {
                ++refused;
                unchangedOnRefusal &= s.colour == before;
            }
            for (int x = 0; x < 40; ++x) {
                kept &= x % 3 != 0 || s.colour[x] == start[x];
                kept &= s.colour[x] != 0 || start[x] == 0;
            }
        }
        check(applied > 0 && refused > 0, "some chains swap, some are not admitted");
        check(kept, "a node not admitted never moves, no node moves to colour 0");
        check(unchangedOnRefusal, "a refused step changes nothing");
        check(bench.move.relation().calls > 0 && bench.move.relation().consistent,
              "admit() gets the entity's colour and the other one");
        check(proper(s) && !bench.mismatch, "the colouring stays proper, scores match");
    }
}

// Two groups of 40 joined completely: every chain is all 80 nodes and the search
// reads 80 * 40 entries, past the throttle's interval.
void testThrottle() {
    std::printf("== Kempe chain: the stop condition ==\n");
    const int half = 40;
    Colouring s;
    s.colours = 2;
    s.adjacent.assign(2 * half, {});
    for (int x = 0; x < half; ++x)
        for (int y = half; y < 2 * half; ++y) {
            s.adjacent[x].push_back(y);
            s.adjacent[y].push_back(x);
        }
    s.cost.assign(2 * half, std::vector<long>(2, 0));
    for (int x = 0; x < 2 * half; ++x) s.colour.push_back(x < half ? 0 : 1);
    const std::vector<int> start = s.colour;
    Bench<EdgeRelation> bench(s, EdgeRelation{}, {1000, 8}, 16);
    int asked = 0;
    bool stop = true;
    const std::function<bool()> stopRequested = [&] {
        ++asked;
        return stop;
    };
    bench.ctx.stop_requested = &stopRequested;
    check(!bench.apply(), "a stop request ends a dense search");
    check(asked == 1 && s.colour == start, "the stop condition is read, nothing changes");
    stop = false;
    check(bench.apply() && bench.move.last_component().size() == 80,
          "without a stop request the whole chain swaps");
    check(asked >= 2, "the stop condition is read on the dense search");
}

void testSolve() {
    std::printf("== Kempe chain: a solve with the move ==\n");
    Colouring s = randomGraph(60, 0.1, 11);
    s.colour.assign(60, -1);
    optimaru::Settings config;
    config.stop.step_limit = 20000;
    config.run.seed = 5;
    config.run.score_checks = optimaru::ScoreChecks::Full;
    config.custom_moves.share = 0.5;
    optimaru::Solver<Colouring> solver(config);
    solver.add_move_operator(
            std::make_unique<optimaru::KempeChainMove<Colouring, EdgeRelation>>(EdgeRelation{}));
    ColouringObjective objective;
    bool ok = true;
    try {
        solver.solve(s, objective);
    } catch (const optimaru::ScoreMismatchError&) {
        ok = false;
    }
    check(ok, "no score mismatch under ScoreChecks::Full");
    check(proper(s), "the solve ends with a proper colouring");
}

}  // namespace

int main() {
    testComponentsAndUndo(Mode::exact);
    testComponentsAndUndo(Mode::loose);
    testComponentsAndUndo(Mode::messy);
    testNothingMovable();
    testDrawPartner();
    testEntityPartnerAndAdmit();
    testThrottle();
    testCap();
    testPinning();
    testExchangeable();
    testSolve();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
