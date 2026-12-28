// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_CONSTRUCT_CONSTRUCTION_EXTENSION_HPP
#define OPTIMARU_CONSTRUCT_CONSTRUCTION_EXTENSION_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/construct/cheapest_insertion.hpp"
#include "optimaru/construct/construction.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/stop/stop_state.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Constructions of your own (docs/build-extensions.md, "Constructions of your own")
// ---------------------------------------------------------------------------
// A use case or a plugin adds construction heuristics to a solution type
// without changing an engine file: it implements ConstructionExtension for
// the solution type and registers it with register_construction_extension.
// When ConstructionSettings::portfolio is not Off, every solve puts the use
// case's own construction (Solver::set_construction, else the built-in one)
// first in a ConstructionPortfolio, hands the portfolio to every registered
// extension, and then
//   Rotate: start i of a multi-start run uses entry i mod n (one start: 0);
//   Best:   every start runs every entry on the same start, each within what
//           is left of the budget (ConstructionSettings::portfolio_seconds),
//           and keeps the best (the earlier entry on ties).
// With portfolio Off, the default, nothing here runs and a solve is the same,
// draw for draw, whether or not an extension is registered.

// What an extension fills: named constructions, in the order added.
template <typename Solution>
class ConstructionPortfolio {
public:
    struct Entry {
        std::string name;
        ConstructionFn<Solution> fn;
    };

    // A construction: it places what the solution has unplaced, through the
    // editor, like Solver::set_construction's. Every start of a multi-start
    // run calls its own copy of `fn` at the same time, so what it refers to
    // by reference or pointer must be safe to use concurrently. It asks
    // settings.stop_requested (when set) every so often and returns when it
    // answers true; what it left unplaced is then placed by the built-in
    // construction (also after entry 0, which is told to stop only by a stop
    // request or the time limit, never by the portfolio's budget). That
    // completion gets the solve's nearby lists and its stop request and time
    // limit, but not the budget: told to stop, it places the rest without a
    // scan (Construction::run), so a candidate an entry left mostly unplaced
    // costs no more than the time the solve has.
    void add(std::string name, ConstructionFn<Solution> fn) {
        entries_.push_back({std::move(name), std::move(fn)});
    }

    // A repair offered as a construction: `make` makes a fresh repair for
    // every run (it is called on every start's thread at once), whose
    // recreate() gets every element (sequence) or entity (assignment) the
    // solution has unplaced, as after a ruin of everything; with nothing
    // placed by the caller, that is all of them. Its RepairContext holds a
    // GreedyRepair, which places nothing into the unassigned list
    // (construction_pool), and an ElementIndex built for this run, the solve's
    // nearby lists and its stop request. One heuristic written as a
    // RepairOperator so serves both as a repair (Solver::add_repair_operator)
    // and as a construction.
    void add_repair(std::string name,
                    std::function<std::unique_ptr<RepairOperator<Solution>>()> make) {
        add(std::move(name),
            [make = std::move(make)](Editor<Solution>& editor, const ConstructionSettings& settings,
                                     std::uint64_t seed) {
                run_repair_as_construction(*make(), editor, settings, seed);
            });
    }

    // The same with a default-constructible repair type.
    template <typename Repair>
    void add_repair(std::string name) {
        static_assert(std::is_base_of_v<RepairOperator<Solution>, Repair>,
                      "a repair derives from optimaru::RepairOperator<Solution>");
        add_repair(std::move(name), [] { return std::make_unique<Repair>(); });
    }

    std::size_t size() const { return entries_.size(); }
    const std::vector<Entry>& entries() const { return entries_; }
    const Entry& operator[](std::size_t i) const { return entries_[i]; }

    // Runs `repair` on everything the solution has unplaced.
    static void run_repair_as_construction(RepairOperator<Solution>& repair,
                                           Editor<Solution>& editor,
                                           const ConstructionSettings& settings,
                                           std::uint64_t seed) {
        using Traits = SolutionTraits<Solution>;
        Solution& solution = editor.solution();
        ElementIndex<Solution> index;
        std::vector<int> unplaced;
        int pool = -1;
        if constexpr (Traits::shape == Shape::Sequence) {
            index.build(solution);
            pool = optimaru::construction_pool(solution, settings);
            // An element in the unassigned list (`pool`) counts as placed:
            // only a caller's warm start has one there.
            const int n = Traits::element_count(solution);
            for (int e = 0; e < n; ++e) {
                if (index.list_of(e) < 0) unplaced.push_back(e);
            }
        } else {
            const int n = Traits::entity_count(solution);
            for (int e = 0; e < n; ++e) {
                if (Traits::value_of(solution, e) < 0 && !entity_is_pinned<Traits>(solution, e))
                    unplaced.push_back(e);
            }
        }
        if (unplaced.empty()) return;
        static const Neighborhoods kNoNeighbours;
        static const RuinRecreateSettings kDefaultRepair;
        const Neighborhoods& nearby = settings.nearby ? *settings.nearby : kNoNeighbours;
        const RuinRecreateSettings& lns =
                settings.solve ? settings.solve->ruin_recreate : kDefaultRepair;
        GreedyRepair<Solution> greedy(index, nearby, lns, pool);
        RepairContext<Solution> ctx{editor, index, nearby, greedy,
                                    settings.stop_requested ? &settings.stop_requested : nullptr};
        std::mt19937_64 rng(seed);
        repair.recreate(ctx, std::move(unplaced), rng);
    }

private:
    std::vector<Entry> entries_;
};

template <typename Solution>
class ConstructionExtension {
public:
    using SolutionType = Solution;
    virtual ~ConstructionExtension() = default;
    // Adds this extension's constructions to `portfolio`, for a solve of
    // `problem` (its start, read-only here: usually nothing placed). Called
    // once per solve with a portfolio on, on that solve's thread; the starts
    // of a multi-start run call it at the same time, so it must not write to
    // state the starts share. If it throws, the solve throws.
    virtual void add_constructions(ConstructionPortfolio<Solution>& portfolio,
                                   const Solution& problem) = 0;
};

// The extensions registered for one solution type, in registration order.
// Registration happens while the program or the extension module loads
// (register_construction_extension), before any solve; solves only read it.
template <typename Solution>
class ConstructionExtensions {
public:
    static void add(std::unique_ptr<ConstructionExtension<Solution>> extension) {
        list().push_back(std::move(extension));
    }
    static bool empty() { return list().empty(); }
    static std::size_t size() { return list().size(); }
    static void add_constructions(ConstructionPortfolio<Solution>& portfolio,
                                  const Solution& problem) {
        for (const auto& extension : list()) extension->add_constructions(portfolio, problem);
    }
    // For tests: forget every registration. Not thread-safe: never during a solve.
    static void clear() { list().clear(); }

private:
    static std::vector<std::unique_ptr<ConstructionExtension<Solution>>>& list() {
        static std::vector<std::unique_ptr<ConstructionExtension<Solution>>> extensions;
        return extensions;
    }
};

// Registers Extension (default-constructible, derived from
// ConstructionExtension<Solution>) and returns true, so that a header can
// register at load time with one line:
//
//   inline const bool registered =
//           optimaru::register_construction_extension<MyConstructions>();
template <typename Extension>
bool register_construction_extension() {
    using Solution = typename Extension::SolutionType;
    static_assert(
            std::is_base_of_v<ConstructionExtension<Solution>, Extension>,
            "a construction extension derives from optimaru::ConstructionExtension<Solution>");
    ConstructionExtensions<Solution>::add(std::make_unique<Extension>());
    return true;
}

// The wall time a Best portfolio may take per start.
inline std::chrono::steady_clock::duration construction_portfolio_budget(const Settings& settings) {
    const double seconds =
            settings.construction.portfolio_seconds > 0.0
                    ? settings.construction.portfolio_seconds
                    : ConstructionSettings::kDefaultPortfolioShare *
                              std::chrono::duration<double>(settings.stop.time_limit).count();
    return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(seconds));
}

namespace detail {

// Unplaces every non-pinned entity (assignment) or every element (sequence:
// the unassigned list's too; the sequence shape has no pinning, and should it
// get one, this is where it has to be kept).
template <typename Solution>
void unplace_all(Editor<Solution>& editor) {
    using Traits = SolutionTraits<Solution>;
    Solution& solution = editor.solution();
    if constexpr (Traits::shape == Shape::Assignment) {
        editor.begin_batch();
        const int n = Traits::entity_count(solution);
        for (int e = 0; e < n; ++e) {
            if (Traits::value_of(solution, e) >= 0 && !entity_is_pinned<Traits>(solution, e))
                editor.assign(e, -1);
        }
        editor.end_batch();
    } else {
        const int lists = Traits::list_count(solution);
        for (int l = 0; l < lists; ++l) {
            for (int p = Traits::list_size(solution, l) - 1; p >= 0; --p) editor.remove(l, p);
        }
    }
}

}  // namespace detail

// Runs the construction portfolio of one start (settings.construction.portfolio
// not Off; with Off it returns at once and changes nothing).
//
//   own        the use case's construction, entry 0 (empty: the built-in one);
//   built      true when the use case built the start itself, before
//              Solver::solve (ConstructionSettings::prebuilt): entry 0 then
//              completes what it left (a no-op on a complete start) and the
//              other entries start from it with every non-pinned value
//              (assignment) or every element (sequence) unplaced. false: the
//              solution holds nothing placed (nothing_placed), and every
//              entry starts from it;
//   nearby     the solve's nearby lists (may be empty);
//   interrupted whether the solve was asked to stop or reached its time
//              limit (empty: never).
//
// Rotate runs entry settings.construction.start mod n, so a single start, or
// start 0, is exactly what the solve does with the portfolio Off. Best runs
// every entry from the same start, while the budget
// (construction_portfolio_budget) lasts, and keeps the best score (the
// earlier entry on ties); how many entries that is depends on the clock, so
// Best is not reproducible for a seed the way Rotate is. Whatever an entry
// leaves unplaced, the built-in construction places, so that every candidate
// is complete; it stops scanning on a stop request or the time limit (not on
// the budget) and then places the rest without a scan. The built-in entry 0
// heeds them the same way, so a solve whose time runs out in the construction
// ends near its limit (with the portfolio Off the built-in construction has
// no stop request and runs to the end, as before).
// Never call it on a caller's warm start: it would replace what the caller placed.
template <typename Solution>
void run_construction_portfolio(Editor<Solution>& editor, const Settings& settings,
                                const Neighborhoods& nearby, const ConstructionFn<Solution>& own,
                                bool built, const std::function<bool()>& interrupted = {}) {
    using Snapshot = SolutionSnapshot<Solution>;
    const ConstructionSettings& base = settings.construction;
    if (base.portfolio == ConstructionPortfolioMode::Off) return;
    ConstructionPortfolio<Solution> portfolio;
    if (own) {
        portfolio.add("own", own);
    } else {
        portfolio.add("builtin", [](Editor<Solution>& e, const ConstructionSettings& s,
                                    std::uint64_t) { Construction<Solution>::run(e, s); });
    }
    ConstructionExtensions<Solution>::add_constructions(portfolio, editor.solution());
    const std::size_t n = portfolio.size();
    const std::uint64_t seed = settings.run.seed;

    const bool best_mode = base.portfolio == ConstructionPortfolioMode::Best;
    const auto deadline = StopClock::now() + construction_portfolio_budget(settings);
    // Entry 0 is what the solve would run: only a stop request or the time
    // limit tell it to stop, never the portfolio's budget. Every entry may
    // stop early; the built-in construction then places what it left, so that
    // every candidate is complete (a no-op on a complete solution). That
    // completion gets entry 0's settings: the nearby lists and the stop
    // request and time limit, not the budget (a spent budget must not leave a
    // candidate incomplete, and a slow completion must not outlast the solve).
    ConstructionSettings first_settings = base;
    first_settings.solve = &settings;
    first_settings.nearby = &nearby;
    first_settings.stop_requested = [&interrupted] { return interrupted && interrupted(); };
    ConstructionSettings run_settings = first_settings;
    run_settings.stop_requested = [&interrupted, best_mode, deadline] {
        return (interrupted && interrupted()) || (best_mode && StopClock::now() >= deadline);
    };
    const auto run_entry = [&](std::size_t i) {
        portfolio[i].fn(editor, i == 0 ? first_settings : run_settings, seed);
        Construction<Solution>::run(editor, first_settings);
    };

    // The start every entry after the first begins from: the solution as
    // given, or (built) the same with everything unplaced.
    std::unique_ptr<Snapshot> given;
    if (!built && best_mode) given = std::make_unique<Snapshot>(Snapshot::take(editor.solution()));
    const auto reset = [&] {
        if (built) {
            detail::unplace_all(editor);
        } else if (given) {
            Snapshot::restore(editor, *given);
        }
    };

    if (!best_mode) {
        const std::size_t pick = base.start < 0 ? 0 : static_cast<std::size_t>(base.start) % n;
        if (pick != 0 && built) reset();
        run_entry(pick);
        return;
    }

    // Best. Entry 0 first, always in full: it is what the solve would run.
    run_entry(0);
    if (n == 1) return;
    Snapshot best = Snapshot::take(editor.solution());
    Score best_score = editor.score();
    std::size_t best_index = 0;
    std::size_t last = 0;
    for (std::size_t i = 1; i < n && !run_settings.stop_requested(); ++i) {
        reset();
        run_entry(i);
        last = i;
        const Score score = editor.score();
        if (score > best_score) {
            best_score = score;
            best_index = i;
            Snapshot::capture(best, editor.solution());
        }
    }
    if (best_index != last) Snapshot::restore(editor, best);
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_CONSTRUCTION_EXTENSION_HPP
