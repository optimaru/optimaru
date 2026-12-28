#include "op/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "op/model/layout.hpp"
#include "op/constraints.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/move/custom/operators.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("op/ext/moves.hpp")
#include "op/ext/moves.hpp"
#endif

namespace op {

namespace {

// Moves whole orders between trolleys, which the built-in moves of single picks hardly ever reach.
// An order on one more trolley costs 1000, and the source keeps its pair until the last pick
// leaves, so late acceptance rejects the steps in between. In three tiers:
//
//  1. Gather a random split order on one trolley: the holder with the most of it
//     that has room, else any other trolley with room for all of it, else its
//     smallest holder is folded into its largest.
//  2. With no order to gather: move a whole order to another trolley, or swap two.
//  3. Else relocate a single pick.
//
// Every pick goes to its cheapest position. Tiers 1 and 2 check the buckets beforehand, in O(1),
// from the constraints' shared table.
class OrderConsolidateMove final : public optimaru::MoveOperator<OrderPickingSolution> {
public:
    // `loads` is the calculator's context and lives as long as the calculator.
    explicit OrderConsolidateMove(const detail::TrolleyLoads* loads) : loads_(loads) {}

    const char* name() const override { return "orderConsolidate"; }

    bool apply(optimaru::OperatorContext<OrderPickingSolution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        OrderPickingSolution& s = ctx.editor.solution();
        const int orderCount = static_cast<int>(s.orders.size());

        loads_->settle();
        candidates_.clear();
        for (int o = 0; o < orderCount; ++o) {
            if (loads_->trolleysOf(o) > 1) candidates_.push_back(o);
        }
        // A few random split orders, then the moves of whole orders.
        for (int attempt = 0; attempt < 4 && !candidates_.empty(); ++attempt) {
            const std::size_t pick = rng() % candidates_.size();
            const int order = candidates_[pick];
            candidates_[pick] = candidates_.back();
            candidates_.pop_back();
            if (tryConsolidate(ctx, rng, entities, order)) return true;
        }
        if (orderMoveFallback(ctx, rng, entities)) return true;
        return relocateFallback(ctx, rng, entities);
    }

    void undo_last(optimaru::OperatorContext<OrderPickingSolution>& ctx) override {
        OrderPickingSolution& s = ctx.editor.solution();
        for (const auto& [trolley, list] : saved_) {
            ctx.editor.begin_list_edit(trolley);
            s.trolleys[trolley].pickTaskIndices = list;
            ctx.editor.end_list_edit(trolley);
        }
        saved_.clear();
    }

private:
    // The cheapest position for `location` in the trolley's route.
    static int cheapestPosition(const OrderPickingSolution& s, const Trolley& trolley,
                                const WarehouseLocation& location) {
        const Warehouse& warehouse = s.warehouse;
        const std::vector<int>& list = trolley.pickTaskIndices;
        const WarehouseLocation* previous = &trolley.location;
        const int size = static_cast<int>(list.size());
        int bestPosition = 0;
        int bestDelta = std::numeric_limits<int>::max();
        for (int p = 0; p <= size; ++p) {
            const WarehouseLocation& next =
                    p < size ? s.pickTasks[list[p]].location : trolley.location;
            const int delta = calculateDistance(warehouse, *previous, location) +
                              calculateDistance(warehouse, location, next) -
                              calculateDistance(warehouse, *previous, next);
            if (delta < bestDelta) {
                bestDelta = delta;
                bestPosition = p;
            }
            if (p < size) previous = &s.pickTasks[list[p]].location;
        }
        return bestPosition;
    }

    // Whether `trolley` still has enough buckets with `addedVolume` more of `order`.
    bool fits(const OrderPickingSolution& s, int order, int trolley,
              std::int64_t addedVolume) const {
        const Trolley& holder = s.trolleys[trolley];
        const std::int64_t held = loads_->volumeOn(order, trolley);
        const std::int64_t delta =
                ScoreCalculator::calculateOrderRequiredBuckets(held + addedVolume,
                                                               holder.bucketCapacity) -
                ScoreCalculator::calculateOrderRequiredBuckets(held, holder.bucketCapacity);
        return loads_->bucketsNeeded(trolley) + delta <= holder.bucketCount;
    }

    // Gathers the order on one trolley (tier 1). False when no trolley has room.
    bool tryConsolidate(optimaru::OperatorContext<OrderPickingSolution>& ctx, std::mt19937_64& rng,
                        std::vector<int>& entities, int order) {
        OrderPickingSolution& s = ctx.editor.solution();
        const int trolleyCount = static_cast<int>(s.trolleys.size());

        // The holder of the largest volume, the target when only a part can be merged.
        int largestHolder = -1;
        std::int64_t largestHolderVolume = -1;
        std::int64_t totalVolume = 0;
        for (int t = 0; t < trolleyCount; ++t) {
            if (loads_->picksOn(order, t) == 0) continue;
            const std::int64_t volume = loads_->volumeOn(order, t);
            totalVolume += volume;
            if (volume > largestHolderVolume) {
                largestHolderVolume = volume;
                largestHolder = t;
            }
        }

        // The holder with the most of the order that has room for the rest.
        int target = -1;
        std::int64_t targetVolume = -1;
        for (int t = 0; t < trolleyCount; ++t) {
            const std::int64_t volume = loads_->volumeOn(order, t);
            if (loads_->picksOn(order, t) == 0 || volume <= targetVolume) continue;
            if (fits(s, order, t, totalVolume - volume)) {
                targetVolume = volume;
                target = t;
            }
        }

        // Any other trolley with room for the whole order, scanned from a random offset so that
        // repeated calls spread over the spare trolleys. An extra trolley costs a round trip, the
        // split 1000.
        if (target < 0 && trolleyCount > 0) {
            const int start = static_cast<int>(rng() % static_cast<std::uint64_t>(trolleyCount));
            for (int i = 0; i < trolleyCount; ++i) {
                const int t = start + i < trolleyCount ? start + i : start + i - trolleyCount;
                if (loads_->picksOn(order, t) != 0) continue;
                if (fits(s, order, t, totalVolume)) {
                    target = t;
                    break;
                }
            }
        }

        const bool full = target >= 0;
        int smallestDonor = -1;
        if (!full) {
            target = largestHolder;
            std::int64_t donorVolume = std::numeric_limits<std::int64_t>::max();
            for (int t = 0; t < trolleyCount; ++t) {
                if (t == target || loads_->picksOn(order, t) == 0) continue;
                const std::int64_t volume = loads_->volumeOn(order, t);
                if (volume < donorVolume) {
                    donorVolume = volume;
                    smallestDonor = t;
                }
            }
            if (!fits(s, order, target, donorVolume))
                return false;  // no merge is feasible for this order
        }

        // Takes the picks out of the other holders and inserts each at its cheapest position.
        moved_.clear();
        saved_.clear();
        for (int t = 0; t < trolleyCount; ++t) {
            if (t == target || loads_->picksOn(order, t) == 0 || (!full && t != smallestDonor))
                continue;
            detachOrder(ctx, order, t);
        }
        saved_.emplace_back(target, s.trolleys[target].pickTaskIndices);
        attachRange(ctx, target, 0, moved_.size());

        entities.insert(entities.end(), moved_.begin(), moved_.end());
        return true;
    }

    // Tier 2. With every order on a single trolley, these are the only moves that change who picks
    // what without a new split.
    bool orderMoveFallback(optimaru::OperatorContext<OrderPickingSolution>& ctx,
                           std::mt19937_64& rng, std::vector<int>& entities) {
        OrderPickingSolution& s = ctx.editor.solution();
        const int trolleyCount = static_cast<int>(s.trolleys.size());
        const int orderCount = static_cast<int>(s.orders.size());
        if (trolleyCount < 2 || orderCount == 0) return false;

        for (int attempt = 0; attempt < 6; ++attempt) {
            const int order = static_cast<int>(rng() % static_cast<std::uint64_t>(orderCount));
            if (loads_->trolleysOf(order) != 1)
                continue;  // split orders belong to the consolidation branch
            const int source = holderOf(order, trolleyCount);
            const std::int64_t volume = loads_->volumeOn(order, source);

            if ((rng() & 1u) == 0u) {
                // Move the whole order to the first trolley with room, from a random offset.
                const int start =
                        static_cast<int>(rng() % static_cast<std::uint64_t>(trolleyCount));
                for (int i = 0; i < trolleyCount; ++i) {
                    const int t = start + i < trolleyCount ? start + i : start + i - trolleyCount;
                    if (t == source || !fits(s, order, t, volume)) continue;
                    moved_.clear();
                    saved_.clear();
                    detachOrder(ctx, order, source);
                    saved_.emplace_back(t, s.trolleys[t].pickTaskIndices);
                    attachRange(ctx, t, 0, moved_.size());
                    entities.insert(entities.end(), moved_.begin(), moved_.end());
                    return true;
                }
                continue;
            }

            // Swap it with a whole order of another trolley, when both have room for the exchange.
            const int other = static_cast<int>(rng() % static_cast<std::uint64_t>(orderCount));
            if (other == order || loads_->trolleysOf(other) != 1) continue;
            const int otherSource = holderOf(other, trolleyCount);
            if (otherSource == source) continue;
            const std::int64_t otherVolume = loads_->volumeOn(other, otherSource);
            if (!swapFits(s, source, volume, otherVolume) ||
                !swapFits(s, otherSource, otherVolume, volume))
                continue;

            moved_.clear();
            saved_.clear();
            detachOrder(ctx, order, source);
            const std::size_t split = moved_.size();
            detachOrder(ctx, other, otherSource);
            attachRange(ctx, otherSource, 0, split);
            attachRange(ctx, source, split, moved_.size());
            entities.insert(entities.end(), moved_.begin(), moved_.end());
            return true;
        }
        return false;
    }

    // The trolley of an order that is on exactly one.
    int holderOf(int order, int trolleyCount) const {
        for (int t = 0; t < trolleyCount; ++t) {
            if (loads_->picksOn(order, t) != 0) return t;
        }
        return 0;
    }

    // Whether `trolley` has enough buckets after giving up a whole order of `outVolume` and taking
    // one of `inVolume`.
    bool swapFits(const OrderPickingSolution& s, int trolley, std::int64_t outVolume,
                  std::int64_t inVolume) const {
        const Trolley& holder = s.trolleys[trolley];
        const std::int64_t delta =
                ScoreCalculator::calculateOrderRequiredBuckets(inVolume, holder.bucketCapacity) -
                ScoreCalculator::calculateOrderRequiredBuckets(outVolume, holder.bucketCapacity);
        return loads_->bucketsNeeded(trolley) + delta <= holder.bucketCount;
    }

    // Takes every pick of `order` off `from` into moved_ and saves the original list for the undo.
    void detachOrder(optimaru::OperatorContext<OrderPickingSolution>& ctx, int order, int from) {
        OrderPickingSolution& s = ctx.editor.solution();
        std::vector<int>& list = s.trolleys[from].pickTaskIndices;
        saved_.emplace_back(from, list);
        const std::vector<int>& old = saved_.back().second;
        ctx.editor.begin_list_edit(from);
        auto keep = list.begin();
        for (int element : old) {
            if (s.pickTasks[element].orderIndex == order)
                moved_.push_back(element);
            else
                *keep++ = element;
        }
        list.erase(keep, list.end());
        ctx.editor.end_list_edit(from);
    }

    // Inserts moved_[first, last) at the cheapest positions of `target`'s route. The caller has
    // already saved its original list.
    void attachRange(optimaru::OperatorContext<OrderPickingSolution>& ctx, int target,
                     std::size_t first, std::size_t last) {
        OrderPickingSolution& s = ctx.editor.solution();
        const Trolley& trolley = s.trolleys[target];
        std::vector<int>& list = s.trolleys[target].pickTaskIndices;
        ctx.editor.begin_list_edit(target);
        for (std::size_t i = first; i < last; ++i) {
            const int element = moved_[i];
            list.insert(list.begin() + cheapestPosition(s, trolley, s.pickTasks[element].location),
                        element);
        }
        ctx.editor.end_list_edit(target);
    }

    // Tier 3: one random pick to its cheapest position on another random trolley.
    bool relocateFallback(optimaru::OperatorContext<OrderPickingSolution>& ctx,
                          std::mt19937_64& rng, std::vector<int>& entities) {
        OrderPickingSolution& s = ctx.editor.solution();
        const int element_count = static_cast<int>(s.pickTasks.size());
        const int trolleyCount = static_cast<int>(s.trolleys.size());
        if (element_count == 0 || trolleyCount < 2) return false;

        int element = -1;
        int source = -1;
        for (int attempt = 0; attempt < 8 && element < 0; ++attempt) {
            const int e = static_cast<int>(rng() % static_cast<std::uint64_t>(element_count));
            if (ctx.element_list[e] >= 0) {
                element = e;
                source = ctx.element_list[e];
            }
        }
        if (element < 0) return false;
        int destination = static_cast<int>(rng() % static_cast<std::uint64_t>(trolleyCount - 1));
        if (destination >= source) ++destination;

        saved_.clear();
        saved_.emplace_back(source, s.trolleys[source].pickTaskIndices);
        saved_.emplace_back(destination, s.trolleys[destination].pickTaskIndices);
        ctx.editor.remove(source, ctx.element_position[element]);
        const Trolley& destinationTrolley = s.trolleys[destination];
        ctx.editor.insert(destination,
                          cheapestPosition(s, destinationTrolley, s.pickTasks[element].location),
                          element);
        entities.push_back(element);
        return true;
    }

    const detail::TrolleyLoads* loads_;
    std::vector<int> candidates_;
    std::vector<int> moved_;
    std::vector<std::pair<int, std::vector<int>>> saved_;
};

}  // namespace

namespace {

// The engine's settings for a solve, for both solve() overloads.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const OrderPickingSolution& solution) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(4 * solution.pickTasks.size(), 200, 1600);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;

    // Move partners by walking distance (Config::distance_nearby), read from a snapshot of the
    // layout and the pick locations.
    if (config.distance_nearby) {
        // The copy shares the solve's distance table and keeps it alive as long as these settings.
        auto warehouse = std::make_shared<const Warehouse>(solution.warehouse);
        auto locations = std::make_shared<std::vector<WarehouseLocation>>();
        locations->reserve(solution.pickTasks.size());
        for (const PickTask& task : solution.pickTasks) locations->push_back(task.location);
        engineConfig.selection.nearby.distance = [warehouse, locations](int a, int b) {
            return static_cast<double>(
                    calculateDistance(*warehouse, (*locations)[a], (*locations)[b]));
        };
        engineConfig.selection.nearby.size =
                std::max(1, std::min(config.distance_nearby_size,
                                     static_cast<int>(solution.pickTasks.size()) - 1));
        engineConfig.selection.nearby.probability = config.distance_nearby_probability;
    }

    return engineConfig;
}

}  // namespace

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
static void registerMoves(optimaru::Solver<OrderPickingSolution>& engine,
                          const Solver::Config& config, const DecomposedCalculator& calculator) {
    // Null when the caller's assembly has none of the four components that keep the tables.
    const auto* loads = calculator.shared_context<detail::TrolleyLoads>();
    if (config.order_consolidate_moves && loads != nullptr) {
        engine.add_move_operator(std::make_unique<OrderConsolidateMove>(loads));
    }
}

void Solver::solve(OrderPickingSolution& solution) {
    checkLayout(solution);
    if (solution.trolleys.empty() || solution.pickTasks.empty()) {
        ScoreCalculator::score(solution);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the order-consolidation move reads its own
    // start's calculator.
    if (config_.parallel_solver_count > 1) {
        {
            // One distance table for every start; the candidates are copies that share it.
            const ActiveDistances distances(solution);
            optimaru::solve_parallel_starts(
                    config_, solution,
                    [](const Config& config, OrderPickingSolution& candidate, int) {
                        Solver worker(config);
                        worker.solve(candidate);
                    });
        }
        // As below: a full recompute off the layout.
        solution.score = ScoreCalculator::score(solution);
        return;
    }

    {
        // Every distance of the search is a lookup in the solve's table.
        const ActiveDistances distances(solution);
        optimaru::Settings engineConfig = buildEngineConfig(config_, solution);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Solver<OrderPickingSolution> engine(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, calculator);
        engine.solve(solution, calculator);
    }

    // The final score: a full recompute on the best solution, off the layout and not the solve's
    // table. It also refreshes the derived fields.
    solution.score = ScoreCalculator::score(solution);
}

void Solver::solve(OrderPickingSolution& solution,
                   optimaru::DecomposedObjective<OrderPickingSolution>& calculator) {
    optimaru::check_config(config_);
    checkLayout(solution);
    if (!solution.pickTasks.empty() && !solution.trolleys.empty()) {
        const ActiveDistances distances(solution);
        optimaru::Solver<OrderPickingSolution> engine(buildEngineConfig(config_, solution));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        registerMoves(engine, config_, calculator);
        engine.solve(solution, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    ScoreCalculator::updateShadowVariables(solution);
    calculator.rebuild(solution);
    solution.score = calculator.score();
}

}  // namespace op
