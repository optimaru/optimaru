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

// Constructions of your own (docs/build-extensions.md, "Constructions of your own"). A use case or
// a plugin implements ConstructionExtension for the solution type and registers it with
// register_construction_extension. With ConstructionSettings::portfolio on, a solve collects the
// use case's own construction (entry 0) and the registered ones in a ConstructionPortfolio, and
// then
//   Rotate: start i of a multi-start run uses entry i mod n;
//   Best:   every start runs every entry within the budget (portfolio_seconds) and keeps the best
//   (the earlier entry on ties).
// With the portfolio Off, the default, nothing here runs.

// What an extension fills: named constructions, in the order added.
template <typename Solution>
class ConstructionPortfolio {
public:
    struct Entry {
        std::string name;
        ConstructionFn<Solution> fn;
    };

    // A construction: places what the solution has unplaced, through the editor. Every start calls
    // its own copy of `fn` at the same time, so what it refers to must be safe to use concurrently.
    // It asks settings.stop_requested (when set) every so often and returns when it is true; the
    // built-in construction then places the rest, without a scan once the solve's own time is up.
    void add(std::string name, ConstructionFn<Solution> fn) {
        entries_.push_back({std::move(name), std::move(fn)});
    }

    // A repair as a construction: `make` makes a fresh repair for every run (on every start's
    // thread at once), whose recreate() gets everything the solution has unplaced. Its
    // RepairContext holds a GreedyRepair that places nothing into the unassigned list, a fresh
    // ElementIndex, the nearby lists and the stop request.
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
            // An element in the unassigned list counts as placed: only a caller's warm start has
            // one there.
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
    // Adds this extension's constructions for a solve of `problem` (read-only here). Called once
    // per solve on that solve's thread; the starts of a multi-start run call it at the same time,
    // so it must not write to shared state. If it throws, the solve throws.
    virtual void add_constructions(ConstructionPortfolio<Solution>& portfolio,
                                   const Solution& problem) = 0;
};

// The extensions registered for one solution type, in registration order. Registration happens at
// load time, before any solve; solves only read it.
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

// Registers Extension (default-constructible, derived from ConstructionExtension<Solution>) at load
// time:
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

// Unplaces every non-pinned entity (assignment) or every element, the unassigned list's too
// (sequence, which has no pinning).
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

// Runs the construction portfolio of one start (nothing with the portfolio Off).
//
//   own          entry 0: the use case's construction (empty: the built-in one)
//   built        the use case built the start before Solver::solve
//   (ConstructionSettings::prebuilt):
//                entry 0 completes it, the others start with everything unplaced. false: the
//                solution
//                holds nothing placed (nothing_placed)
//   nearby       the solve's nearby lists (may be empty)
//   interrupted  whether the solve was asked to stop or reached its time limit (empty: never)
//
// Best runs as many entries as fit in the budget, which depends on the clock, so unlike Rotate it
// is not reproducible for a seed. Whatever an entry leaves unplaced, the built-in construction
// places. Never call it on a caller's warm start: it would replace what the caller placed.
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
    // Entry 0 and the completion of every entry stop only for a stop request or the time limit, not
    // for the portfolio's budget, so that every candidate is complete.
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

    // What every entry after the first starts from: the solution as given, or (built) with
    // everything unplaced.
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
