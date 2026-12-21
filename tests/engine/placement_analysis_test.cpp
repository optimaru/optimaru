// optimaru placement analysis (analysis/placement_analysis.hpp), against brute
// force on two toy domains:
//   (a) assignment shape: six tasks on four workers. recommend_values and
//       explain_values against every value scored on a fresh objective.
//   (b) sequence shape: ten cities on three routes plus an unassigned pool.
//       recommend_places for one element and for an ordered pair, and
//       explain_places, against every place scored on a fresh objective, on
//       an objective that serves previews and on one that does not (a global
//       without preview), with and without the pool.
// Every call must leave the solution as it found it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "optimaru/analysis/placement_analysis.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/testing/check.hpp"

using optimaru::Level;
using optimaru::Score;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

bool same(const Score& a, const Score& b) { return optimaru::scores_agree(a, b); }

bool sameTotals(const std::vector<optimaru::ConstraintTotal>& a,
                const std::vector<optimaru::ConstraintTotal>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].name != b[i].name || std::fabs(a[i].cost - b[i].cost) > 1e-9) return false;
    }
    return true;
}

// --- (a) assignment shape ---------------------------------------------------

struct Tasks {
    int workerCount = 4;
    std::vector<std::vector<long>> cost{
            {7, 3, 9, 4}, {2, 8, 5, 6}, {6, 4, 3, 8}, {5, 9, 2, 7}, {8, 2, 6, 3}, {4, 6, 7, 2},
    };
    std::vector<std::pair<int, int>> conflicts{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {0, 5}};
    std::vector<int> assignment{0, 0, 2, 1, -1, 3};
};

}  // namespace

template <>
struct optimaru::SolutionTraits<Tasks> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const Tasks& s) { return static_cast<int>(s.assignment.size()); }
    static int value_count(const Tasks& s) { return s.workerCount; }
    static int value_of(const Tasks& s, int e) { return s.assignment[e]; }
    static void assign(Tasks& s, int e, int v) { s.assignment[e] = v; }
};

namespace {

struct ConflictCost final : optimaru::UnitConstraint<Tasks> {
    ConflictCost() : optimaru::UnitConstraint<Tasks>("conflictCost", 1.0, Level::Hard) {}
    double cost(const Tasks& s, int, const std::vector<int>& members) const override {
        double c = 0;
        for (std::size_t a = 0; a < members.size(); ++a)
            for (std::size_t b = a + 1; b < members.size(); ++b)
                for (auto [x, y] : s.conflicts)
                    if ((members[a] == x && members[b] == y) ||
                        (members[a] == y && members[b] == x))
                        c += 1;
        return c;
    }
};

struct TaskCost final : optimaru::UnitConstraint<Tasks> {
    TaskCost() : optimaru::UnitConstraint<Tasks>("taskCost", 1.0, Level::Soft) {}
    double cost(const Tasks& s, int unit, const std::vector<int>& members) const override {
        double c = 0;
        for (int t : members) c += static_cast<double>(s.cost[t][unit]);
        return c;
    }
};

// Soft global: workers left idle, 2.5 each.
struct IdleWorkers final : optimaru::GlobalConstraint<Tasks> {
    IdleWorkers() : optimaru::GlobalConstraint<Tasks>("idleWorkers", 2.5, Level::Soft) {}
    std::vector<int> counts;
    void reset(const Tasks&, const std::vector<std::vector<int>>& members) override {
        counts.clear();
        for (const auto& m : members) counts.push_back(static_cast<int>(m.size()));
    }
    void on_unit_changed(const Tasks&, int unit, const std::vector<int>& members) override {
        counts[unit] = static_cast<int>(members.size());
    }
    double cost() const override {
        double idle = 0;
        for (int n : counts) idle += n == 0 ? 1.0 : 0.0;
        return idle;
    }
};

void fillTasks(optimaru::DecomposedObjective<Tasks>& objective) {
    optimaru::ConstraintAssembly<Tasks> assembly;
    assembly.emplace<ConflictCost>();
    assembly.emplace<TaskCost>();
    assembly.emplace<IdleWorkers>();
    assembly.into(objective);
}

struct Fresh {
    Score score;
    std::vector<optimaru::ConstraintTotal> totals;
};

template <typename Solution, typename Fill>
Fresh freshScore(Solution s, Fill fill) {
    optimaru::DecomposedObjective<Solution> objective;
    fill(objective);
    objective.rebuild(s);
    Fresh out;
    out.score = objective.score();
    out.totals = objective.constraint_totals();
    return out;
}

void testAssignment() {
    Tasks tasks;
    const Tasks original = tasks;
    const int n = static_cast<int>(tasks.assignment.size());
    for (int e = 0; e < n; ++e) {
        // Brute force: every value on a fresh objective, best first, ties by value.
        std::vector<std::pair<Score, int>> brute;
        for (int v = 0; v < tasks.workerCount; ++v) {
            Tasks copy = tasks;
            copy.assignment[e] = v;
            brute.emplace_back(freshScore(copy, fillTasks).score, v);
        }
        std::stable_sort(brute.begin(), brute.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first; });

        optimaru::DecomposedObjective<Tasks> objective;
        fillTasks(objective);
        const auto result = optimaru::recommend_values(objective, tasks, e, 3);
        check(same(result.current, freshScore(tasks, fillTasks).score),
              "assignment: current score of entity " + std::to_string(e));
        check(result.options.size() == 3, "assignment: top 3 kept");
        for (std::size_t k = 0; k < result.options.size(); ++k) {
            const auto& option = result.options[k];
            check(option.value == brute[k].second && same(option.score, brute[k].first),
                  "assignment: option " + std::to_string(k) + " of entity " + std::to_string(e) +
                          " is the brute-force one");
            Tasks applied = tasks;
            applied.assignment[e] = option.value;
            check(sameTotals(option.totals, freshScore(applied, fillTasks).totals),
                  "assignment: totals of an option are those of the applied value");
        }
        check(tasks.assignment == original.assignment, "assignment: recommend changes nothing");
    }

    // explain: the best OTHER value of a placed entity, the best value of an
    // unplaced one; rows ranked best change first.
    std::vector<int> entities(n);
    for (int e = 0; e < n; ++e) entities[e] = e;
    optimaru::DecomposedObjective<Tasks> objective;
    fillTasks(objective);
    const auto explained = optimaru::explain_values(objective, tasks, entities);
    check(explained.placed.size() == 5 && explained.unplaced.size() == 1,
          "assignment: five placed entities and one unplaced");
    for (const auto& row : explained.placed) {
        Score best;
        bool any = false;
        for (int v = 0; v < tasks.workerCount; ++v) {
            if (v == tasks.assignment[row.unit]) continue;
            Tasks copy = tasks;
            copy.assignment[row.unit] = v;
            const Score s = freshScore(copy, fillTasks).score;
            if (!any || s > best) best = s;
            any = true;
        }
        check(row.has_change && row.change.value != tasks.assignment[row.unit] &&
                      same(row.change.score, best),
              "assignment: explain moves entity " + std::to_string(row.unit) +
                      " to its best other value");
    }
    for (std::size_t k = 1; k < explained.placed.size(); ++k) {
        check(!(explained.placed[k].change.score > explained.placed[k - 1].change.score),
              "assignment: explain ranks the best change first");
    }
    check(explained.unplaced.front().unit == 4 &&
                  explained.unplaced.front().change.value ==
                          optimaru::recommend_values(objective, tasks, 4, 1).options[0].value,
          "assignment: an unplaced entity gets its recommended value");
    check(tasks.assignment == original.assignment, "assignment: explain changes nothing");
}

// --- (b) sequence shape -----------------------------------------------------

struct Routes {
    std::vector<std::pair<int, int>> city{{1, 2},  {3, 1},  {-2, 4},  {5, 5}, {-1, -3},
                                          {2, -2}, {4, -1}, {-3, -1}, {0, 5}, {6, 2}};
    std::vector<int> demand{3, 4, 2, 5, 3, 2, 4, 3, 2, 3};
    int capacity = 10;
    // Three routes and the pool (list 3). Elements 0 and 1 are a pair: 0
    // must come before 1, in one route.
    std::vector<std::vector<int>> lists{{2, 8, 3}, {0, 6, 1, 5}, {4, 7}, {9}};
    int pool = 3;
};

}  // namespace

template <>
struct optimaru::SolutionTraits<Routes> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const Routes& s) { return static_cast<int>(s.lists.size()); }
    static int element_count(const Routes& s) { return static_cast<int>(s.city.size()); }
    static int list_size(const Routes& s, int l) { return static_cast<int>(s.lists[l].size()); }
    static int element_at(const Routes& s, int l, int p) { return s.lists[l][p]; }
    static void insert_element(Routes& s, int l, int p, int e) {
        s.lists[l].insert(s.lists[l].begin() + p, e);
    }
    static int remove_element(Routes& s, int l, int p) {
        const int e = s.lists[l][p];
        s.lists[l].erase(s.lists[l].begin() + p);
        return e;
    }
    static void reverse_segment(Routes& s, int l, int first, int last) {
        std::reverse(s.lists[l].begin() + first, s.lists[l].begin() + last + 1);
    }
};

namespace {

struct Distance final : optimaru::UnitConstraint<Routes> {
    Distance() : optimaru::UnitConstraint<Routes>("distance", 1.0, Level::Soft) {}
    double cost(const Routes& s, int unit, const std::vector<int>& members) const override {
        if (unit == s.pool) return 0.0;
        double total = 0;
        std::pair<int, int> at{0, 0};
        for (int e : members) {
            total += std::hypot(s.city[e].first - at.first, s.city[e].second - at.second);
            at = s.city[e];
        }
        return total + std::hypot(at.first, at.second);
    }
};

struct Capacity final : optimaru::UnitConstraint<Routes> {
    Capacity() : optimaru::UnitConstraint<Routes>("capacity", 1.0, Level::Hard) {}
    double cost(const Routes& s, int unit, const std::vector<int>& members) const override {
        if (unit == s.pool) return 0.0;
        int load = 0;
        for (int e : members) load += s.demand[e];
        return std::max(0, load - s.capacity);
    }
};

// Hard: the pair (0, 1) apart, or out of order.
struct PairOrder final : optimaru::UnitConstraint<Routes> {
    PairOrder() : optimaru::UnitConstraint<Routes>("pairOrder", 1.0, Level::Hard) {}
    double cost(const Routes& s, int unit, const std::vector<int>& members) const override {
        if (unit == s.pool) return 0.0;
        const auto first = std::find(members.begin(), members.end(), 0);
        const auto second = std::find(members.begin(), members.end(), 1);
        const bool hasFirst = first != members.end();
        const bool hasSecond = second != members.end();
        if (hasFirst != hasSecond) return 1.0;
        return hasFirst && second < first ? 1.0 : 0.0;
    }
};

// Soft: 50 per pooled element.
struct Pooled final : optimaru::UnitConstraint<Routes> {
    Pooled() : optimaru::UnitConstraint<Routes>("pooled", 50.0, Level::Soft) {}
    double cost(const Routes& s, int unit, const std::vector<int>& members) const override {
        return unit == s.pool ? static_cast<double>(members.size()) : 0.0;
    }
};

// Soft global without preview (turns the objective's previews off): routes used.
struct UsedRoutes final : optimaru::GlobalConstraint<Routes> {
    UsedRoutes() : optimaru::GlobalConstraint<Routes>("usedRoutes", 3.0, Level::Soft) {}
    std::vector<int> sizes;
    int pool = 3;
    void reset(const Routes& s, const std::vector<std::vector<int>>& members) override {
        pool = s.pool;
        sizes.clear();
        for (const auto& m : members) sizes.push_back(static_cast<int>(m.size()));
    }
    void on_unit_changed(const Routes&, int unit, const std::vector<int>& members) override {
        sizes[unit] = static_cast<int>(members.size());
    }
    double cost() const override {
        double used = 0;
        for (std::size_t l = 0; l < sizes.size(); ++l)
            used += static_cast<int>(l) != pool && sizes[l] > 0 ? 1.0 : 0.0;
        return used;
    }
};

void fillRoutes(optimaru::DecomposedObjective<Routes>& objective, bool global) {
    optimaru::ConstraintAssembly<Routes> assembly;
    assembly.emplace<Distance>();
    assembly.emplace<Capacity>();
    assembly.emplace<PairOrder>();
    assembly.emplace<Pooled>();
    if (global) assembly.emplace<UsedRoutes>();
    assembly.into(objective);
}

// Every place of `unit` (taken out first) in every list but the pool, on a
// fresh objective: (score, list, first, second), best first, ties in scan order.
struct Place {
    Score score;
    int list, first, second;
};

std::vector<Place> brutePlaces(Routes s, const std::vector<int>& unit, bool global) {
    for (int e : unit) {
        for (auto& list : s.lists) list.erase(std::remove(list.begin(), list.end(), e), list.end());
    }
    const auto fill = [global](auto& objective) { fillRoutes(objective, global); };
    std::vector<Place> places;
    for (int l = 0; l < static_cast<int>(s.lists.size()); ++l) {
        if (l == s.pool) continue;
        const int size = static_cast<int>(s.lists[l].size());
        for (int i = 0; i <= size; ++i) {
            if (unit.size() == 1) {
                Routes copy = s;
                copy.lists[l].insert(copy.lists[l].begin() + i, unit[0]);
                places.push_back({freshScore(copy, fill).score, l, i, -1});
                continue;
            }
            for (int j = i + 1; j <= size + 1; ++j) {
                Routes copy = s;
                copy.lists[l].insert(copy.lists[l].begin() + i, unit[0]);
                copy.lists[l].insert(copy.lists[l].begin() + j, unit[1]);
                places.push_back({freshScore(copy, fill).score, l, i, j});
            }
        }
    }
    std::stable_sort(places.begin(), places.end(),
                     [](const Place& a, const Place& b) { return a.score > b.score; });
    return places;
}

void checkRecommend(Routes& routes, const std::vector<int>& unit, bool global,
                    const std::string& label) {
    const Routes original = routes;
    const std::vector<Place> brute = brutePlaces(routes, unit, global);
    optimaru::DecomposedObjective<Routes> objective;
    fillRoutes(objective, global);
    const int top = static_cast<int>(brute.size());  // every place
    const auto result = optimaru::recommend_places(objective, routes, unit, top, routes.pool);
    check(result.options.size() == brute.size(), label + ": every place scored");
    bool matches = result.options.size() == brute.size();
    bool parity = true;
    for (std::size_t k = 0; matches && k < brute.size(); ++k) {
        const auto& option = result.options[k];
        matches = option.list == brute[k].list && option.positions[0] == brute[k].first &&
                  (unit.size() == 1 || option.positions[1] == brute[k].second) &&
                  same(option.score, brute[k].score);
        // Parity: applying the option gives its score and its totals.
        Routes applied = routes;
        for (int e : unit) {
            for (auto& list : applied.lists)
                list.erase(std::remove(list.begin(), list.end(), e), list.end());
        }
        for (std::size_t m = 0; m < unit.size(); ++m) {
            auto& list = applied.lists[option.list];
            list.insert(list.begin() + option.positions[m], unit[m]);
        }
        const Fresh fresh =
                freshScore(applied, [global](auto& objective) { fillRoutes(objective, global); });
        parity = parity && same(fresh.score, option.score) &&
                 sameTotals(fresh.totals, option.totals);
    }
    check(matches, label + ": the places in brute-force order");
    check(parity, label + ": applying an option gives its score and totals");
    check(routes.lists == original.lists, label + ": recommend changes nothing");
}

void testSequence() {
    for (bool global : {false, true}) {
        const std::string label = global ? "sequence (no previews)" : "sequence (previews)";
        Routes routes;
        {
            optimaru::DecomposedObjective<Routes> objective;
            fillRoutes(objective, global);
            objective.rebuild(routes);
            check(objective.has_previews() == !global, label + ": preview path as intended");
        }
        for (int e : {2, 5, 9})
            checkRecommend(routes, {e}, global, label + " element " + std::to_string(e));
        checkRecommend(routes, {0, 1}, global, label + " pair");

        // explain: a placed unit's row is the score with it pooled; the pooled
        // element's row is its best place.
        const Routes original = routes;
        const std::vector<std::vector<int>> units{{0, 1}, {2}, {3}, {4}, {5}, {6}, {7}, {8}, {9}};
        optimaru::DecomposedObjective<Routes> objective;
        fillRoutes(objective, global);
        const auto explained = optimaru::explain_places(objective, routes, units, routes.pool);
        check(explained.placed.size() == 8 && explained.unplaced.size() == 1,
              label + ": eight placed units, one pooled");
        bool removal = true;
        for (const auto& row : explained.placed) {
            Routes copy = routes;
            for (int e : units[row.unit]) {
                for (auto& list : copy.lists)
                    list.erase(std::remove(list.begin(), list.end(), e), list.end());
                copy.lists[copy.pool].push_back(e);
            }
            const Fresh fresh =
                    freshScore(copy, [global](auto& objective) { fillRoutes(objective, global); });
            removal = removal && row.has_change && same(row.change.score, fresh.score) &&
                      sameTotals(row.change.totals, fresh.totals);
        }
        check(removal, label + ": a placed unit's row is the solution with it pooled");
        const auto& pooled = explained.unplaced.front();
        const std::vector<Place> best = brutePlaces(routes, {9}, global);
        check(units[pooled.unit] == std::vector<int>{9} && pooled.has_change &&
                      pooled.change.list == best.front().list &&
                      pooled.change.positions[0] == best.front().first &&
                      same(pooled.change.score, best.front().score),
              label + ": the pooled element gets its best place");
        check(routes.lists == original.lists, label + ": explain changes nothing");

        // Without a pool, a taken-out element is in no list.
        Routes nopool;
        nopool.pool = -1;
        nopool.lists.pop_back();
        nopool.lists[2].push_back(9);
        optimaru::DecomposedObjective<Routes> plain;
        fillRoutes(plain, global);
        const auto bare = optimaru::explain_places(plain, nopool, {{9}}, -1);
        Routes without = nopool;
        without.lists[2].pop_back();
        check(bare.placed.size() == 1 &&
                      same(bare.placed.front().change.score,
                           freshScore(without, [global](auto& o) { fillRoutes(o, global); }).score),
              label + ": without a pool a taken-out element is in no list");
    }

    // A unit of three is refused.
    Routes routes;
    optimaru::DecomposedObjective<Routes> objective;
    fillRoutes(objective, false);
    bool refused = false;
    try {
        optimaru::recommend_places(objective, routes, {2, 3, 4}, 1, routes.pool);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "sequence: a unit of three elements is refused");
}

}  // namespace

// Value rules: values folded onto a canonical one are ranked once, and never
// offered as an entity's "other" value; an unplaced value lists the entity as
// unplaced and is not its best place.
void testValueRules() {
    Tasks tasks;
    const Tasks original = tasks;
    const int n = static_cast<int>(tasks.assignment.size());
    optimaru::ValueRules folded;
    folded.canonical = [](int, int v) { return v % 2; };
    {
        optimaru::DecomposedObjective<Tasks> objective;
        fillTasks(objective);
        const auto result = optimaru::recommend_values(objective, tasks, 0, 10, folded);
        check(result.options.size() == 2 && result.options[0].value < 2 &&
                      result.options[1].value < 2 &&
                      result.options[0].value != result.options[1].value,
              "rules: each canonical value ranked once");
    }
    {
        Tasks aliased = tasks;
        aliased.assignment[0] = 2;  // the same choice as 0
        optimaru::DecomposedObjective<Tasks> objective;
        fillTasks(objective);
        std::vector<int> entities{0};
        const auto explained = optimaru::explain_values(objective, aliased, entities, folded);
        check(explained.placed.size() == 1 && explained.placed[0].has_change &&
                      explained.placed[0].change.value == 1,
              "rules: the other value is never an alias of the current one");
    }
    optimaru::ValueRules unplaced;
    const int none = tasks.workerCount - 1;
    unplaced.unplaced = [none](int, int v) { return v == none; };
    Tasks parked = tasks;
    parked.assignment[1] = none;
    std::vector<int> entities(n);
    for (int e = 0; e < n; ++e) entities[e] = e;
    optimaru::DecomposedObjective<Tasks> objective;
    fillTasks(objective);
    const auto explained = optimaru::explain_values(objective, parked, entities, unplaced);
    bool listed = false;
    for (const auto& row : explained.unplaced) {
        if (row.unit != 1) continue;
        listed = row.has_change && row.change.value >= 0 && row.change.value != none;
    }
    check(listed, "rules: an entity at an unplaced value is unplaced, its best place a real one");
    for (const auto& row : explained.placed) {
        check(parked.assignment[row.unit] != none, "rules: no placed row at an unplaced value");
    }
    check(tasks.assignment == original.assignment, "rules: nothing changed");
}

int main() {
    testAssignment();
    testValueRules();
    testSequence();
    if (failures > 0) {
        std::printf("%d placement analysis check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("placement analysis: all checks passed\n");
    return EXIT_SUCCESS;
}
