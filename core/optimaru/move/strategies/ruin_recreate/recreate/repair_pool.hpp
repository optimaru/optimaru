// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_POOL_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_POOL_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/custom/contract_check.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/select/schemes.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Custom repair operators
// ---------------------------------------------------------------------------
// What a custom repair works with: the score editor, the engine's element
// index (sequence shape), the nearby lists, the engine's own repair and the
// solver's stop condition.
//
//  - Sequence shape: write through `index` (insert_at, remove_at, ...), not
//    the editor's list calls, so the index stays in step with the lists; the
//    ruin and the engine's repair do the same. A rejected ruin and recreate
//    move reindexes only the lists it puts back, so a repair that writes past
//    the index leaves it stale.
//  - `greedy` is the engine's repair. greedy.excluded_list_for(e) is the list
//    element e must not go to (Settings::unassigned_list, lifted for an
//    element the ruin took out of it); greedy.insert_cheapest(...) or
//    greedy.recreate(...) place what a custom repair leaves.
//  - `stop_requested` as in OperatorContext (nullptr: none).
template <typename Solution>
struct RepairContext {
    Editor<Solution>& editor;
    ElementIndex<Solution>& index;
    const Neighborhoods& nearby;
    GreedyRepair<Solution>& greedy;
    const std::function<bool()>* stop_requested = nullptr;
};

// A custom repair operator, registered with Solver::add_repair_operator(). It
// joins the engine's greedy / regret-k recreate under an adaptive selection of
// its own, the way a custom ruin joins the built-in ruins: every ruin and
// recreate of the search (the destroy-repair move, the iterated local search,
// the stagnation kick) draws a ruin from the ruin pool and a repair from the
// repair pool, and credits both with the outcome. Any ruin, built-in or
// custom, can so be paired with any repair.
//
// Contract: recreate() gets the elements (sequence) or entities (assignment)
// the ruin has just unassigned, duplicate-free, and puts every one of them
// back (an entity to a value, an element into a list it may go to), through
// `ctx`. An entity that had no value before the ruin may be among them and gets
// one like the others, as it does from the greedy repair. Its draws go through
// `rng`. The caller undoes the whole ruin and recreate when the acceptor
// rejects it, so a repair keeps no undo log.
// When ctx.stop_requested answers true, a repair finishes at once with
// ctx.greedy.recreate(...) on what it has not placed yet: it never leaves a
// ruined element unplaced. That every one is back and that the index was kept
// is checked after every repair under ScoreChecks::Full, and without it the
// first times that each repair of a move library runs (FirstLooks):
// std::logic_error, by broken_contract(). The repair of a paired move is not
// looked at by itself: the move is, like every other
// (move/custom/contract_check.hpp).
template <typename Solution>
class RepairOperator {
public:
    virtual ~RepairOperator() = default;
    virtual const char* name() const = 0;
    virtual void recreate(RepairContext<Solution>& ctx, std::vector<int> ruined,
                          std::mt19937_64& rng) = 0;
};

// A repair of the caller's; `library`: added by a move library
// (move/custom/move_library.hpp).
template <typename Solution>
struct CustomRepair {
    std::unique_ptr<RepairOperator<Solution>> op;
    bool library;
};

// The repairs of one solve: the engine's greedy repair, then the caller's. With
// no custom repair nothing is drawn and nothing is learnt, so a solve is the
// same draw for draw as one without the pool.
template <typename Solution>
class RepairPool {
    using Traits = SolutionTraits<Solution>;

public:
    RepairPool(GreedyRepair<Solution>& greedy, ElementIndex<Solution>& index,
               const Neighborhoods& nearby, const RuinRecreateSettings& lns,
               const std::vector<CustomRepair<Solution>>& custom)
        : greedy_(greedy), index_(index), nearby_(nearby), lns_(lns), custom_(custom) {
        selector_ = make_selector();
    }

    RepairPool(const RepairPool&) = delete;
    RepairPool& operator=(const RepairPool&) = delete;

    GreedyRepair<Solution>& greedy() { return greedy_; }
    // The greedy repair and every custom one.
    std::size_t size() const { return 1 + custom_.size(); }

    // A selection of its own over the same repairs, for a caller whose
    // outcomes would otherwise retrain the shared one (the iterated local
    // search keeps its ruin weights apart for the same reason). nullptr with
    // no custom repair.
    std::unique_ptr<OperatorSelectionScheme> make_selector() const {
        if (custom_.empty()) return nullptr;
        return make_operator_selection_scheme(lns_, size());
    }
    OperatorSelectionScheme* selector() { return selector_.get(); }

    // The repair to use: 0 is the greedy one. Draws only with a custom repair.
    int select(OperatorSelectionScheme* selector, std::mt19937_64& rng) {
        return selector == nullptr ? 0 : selector->select(rng);
    }

    // Recreates `ruined` with repair `drawn` (select()).
    void recreate(int drawn, Editor<Solution>& editor, std::vector<int> ruined,
                  std::mt19937_64& rng, const std::function<bool()>* stop_requested = nullptr) {
        if (drawn <= 0) {
            greedy_.recreate(editor, std::move(ruined), rng);
            return;
        }
        RepairContext<Solution> ctx{editor, index_, nearby_, greedy_, stop_requested};
        const std::size_t which = static_cast<std::size_t>(drawn - 1);
        const auto& [repair, library] = custom_[which];
        const bool full = editor.score_checks() == ScoreChecks::Full;
        editor.written_by(repair->name(), "repair");
        if (full || (library && first_.look(which, editor.solution()))) {
            const int given = static_cast<int>(ruined.size());
            const int placed = placed_count(editor.solution());
            repair->recreate(ctx, std::move(ruined), rng);
            require_contract(*repair, editor.solution(), given,
                             placed_count(editor.solution()) - placed);
            if (full) editor.score();  // a write past the editor is told while the name is known
        } else {
            repair->recreate(ctx, std::move(ruined), rng);
        }
        editor.written_by(nullptr);
    }

    // Credits repair `drawn` with an outcome (nothing with no custom repair).
    static void update(OperatorSelectionScheme* selector, int drawn, MoveOutcome outcome) {
        if (selector != nullptr && drawn >= 0) selector->update(drawn, outcome);
    }

private:
    // What a repair promises. The score shows neither an element left out nor
    // one the index does not know of, and the steps after it would look for
    // both where they are not.
    void require_contract(const RepairOperator<Solution>& repair, const Solution& solution,
                          int given, int placed) const {
        if (placed != given) {
            broken_contract(repair.name(),
                            "got " + std::to_string(given) + " to put back and placed " +
                                    std::to_string(placed),
                            "repair");
        }
        if constexpr (Traits::shape == Shape::Sequence) {
            for (int l = 0; l < Traits::list_count(solution); ++l) {
                for (int p = 0; p < Traits::list_size(solution, l); ++p) {
                    const int e = Traits::element_at(solution, l, p);
                    if (index_.list_of(e) == l && index_.position_of(e) == p) continue;
                    broken_contract(repair.name(),
                                    "wrote element " + std::to_string(e) +
                                            " past the element index (RepairContext::index)",
                                    "repair");
                }
            }
        }
    }
    static int placed_count(const Solution& solution) {
        int count = 0;
        if constexpr (Traits::shape == Shape::Assignment) {
            for (int e = 0; e < Traits::entity_count(solution); ++e) {
                count += Traits::value_of(solution, e) >= 0;
            }
        } else {
            for (int l = 0; l < Traits::list_count(solution); ++l) {
                count += Traits::list_size(solution, l);
            }
        }
        return count;
    }

    GreedyRepair<Solution>& greedy_;
    ElementIndex<Solution>& index_;
    const Neighborhoods& nearby_;
    const RuinRecreateSettings& lns_;
    const std::vector<CustomRepair<Solution>>& custom_;  // the solver's, whole before a search
    FirstLooks first_;
    std::unique_ptr<OperatorSelectionScheme> selector_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_POOL_HPP
