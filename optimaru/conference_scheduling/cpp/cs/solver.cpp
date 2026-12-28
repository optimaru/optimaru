#include "cs/solver.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("cs/ext/moves.hpp")
#include "cs/ext/moves.hpp"
#endif

namespace cs {

namespace {

// The engine settings of both solve() overloads.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const ConferenceSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = 1;  // solve() runs the parallel starts itself
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * schedule.talks.size(), 800, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.ruin_recreate_weight =
            config.ruin_recreate_as_move_weight >= 0.0
                    ? config.ruin_recreate_as_move_weight
                    : 0.2 / std::max(1, schedule.slotRoomCount());
    engineConfig.strategies.descent_weight = config.descent_weight;

    // The cells that accept each talk's type: change moves draw from them, and the construction
    // places the talks with the fewest first.
    const int slotCount = schedule.timeslotCount();
    const int roomCount = schedule.roomCount();
    auto compatibleValues = std::make_shared<std::vector<std::vector<int>>>();
    compatibleValues->reserve(schedule.talks.size());
    for (const Talk& talk : schedule.talks) {
        std::vector<int> values;
        for (int s = 0; s < slotCount; ++s) {
            if (!ScoreCalculator::typeAllowsSlot(schedule, talk.talkType, s)) continue;
            for (int r = 0; r < roomCount; ++r) {
                if (ScoreCalculator::typeAllowsRoom(schedule, talk.talkType, r))
                    values.push_back(schedule.slotRoomOf(s, r));
            }
        }
        compatibleValues->push_back(std::move(values));
    }
    engineConfig.construction.difficulty = [compatibleValues](int talkIndex) {
        return -static_cast<double>((*compatibleValues)[talkIndex].size());
    };
    if (config.compatible_value_probability > 0.0) {
        const double probability = config.compatible_value_probability;
        engineConfig.selection.value_hint = [compatibleValues, probability](std::mt19937_64& rng,
                                                                            int talkIndex) -> int {
            const std::vector<int>& values = (*compatibleValues)[talkIndex];
            if (values.empty()) return -1;  // fall back to the uniform draw
            if (optimaru::random_unit(rng) >= probability) return -1;
            return values[rng() % values.size()];
        };
    }

    return engineConfig;
}

// The search of one start: the segments of the time limit, one after the other.
void searchSegments(const Solver::Config& config, ConferenceSchedule& schedule,
                    optimaru::DecomposedObjective<ConferenceSchedule>& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, schedule);

    // A single local-search run gains little after the first third of the time: its acceptance
    // history has filled with the best score, and the kick interval doubles after every kick
    // without a new best. A new segment resets both and starts from the best solution so far. Step
    // and stall limits count per run, so with one of them there is a single segment.
    const bool segmentable = config.step_limit == 0 && config.stall_step_limit == 0 &&
                             config.stall_time_limit.count() == 0 && config.time_limit.count() > 0;
    const int segments = segmentable ? std::max(1, config.restart_segments) : 1;
    const auto deadline = optimaru::solve_started_at(config) + config.time_limit;

    // The engine counts steps per segment; on_new_best gets one running count.
    std::int64_t stepOffset = 0;
    std::int64_t lastStep = 0;
    Score best = schedule.score;
    // Null when none of a caller's components reads the tallies.
    const BreakdownProjection* tallies = calculator.shared_context<BreakdownProjection>();
    for (int segment = 0; segment < segments; ++segment) {
        optimaru::Settings segmentConfig = engineConfig;
        if (segments > 1) {
            const auto now = std::chrono::steady_clock::now();
            const auto remaining =
                    std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
            if (segment > 0 && remaining.count() <= 0) break;
            // Its share of what is left.
            segmentConfig.stop.time_limit =
                    std::max(std::chrono::milliseconds(1), remaining / (segments - segment));
            segmentConfig.stop.started_at = {};
            // Another random stream per segment, far from the seeds of the parallel starts.
            segmentConfig.run.seed =
                    config.seed + static_cast<std::uint64_t>(segment) * 0x9E3779B97F4A7C15ULL;
        }
        segmentConfig.run.on_new_best = [&lastStep, &stepOffset, &config](std::int64_t step,
                                                                          const Score& sc) {
            lastStep = step;
            if (config.on_new_best) config.on_new_best(stepOffset + step, sc);
        };
        // Samples a few talks and takes the first hot one; -1 = a uniform draw.
        if (config.hot_talk_probability > 0.0 && tallies != nullptr) {
            const double probability = config.hot_talk_probability;
            const int talkCount = static_cast<int>(schedule.talks.size());
            segmentConfig.selection.entity_hint = [tallies, probability,
                                                   talkCount](std::mt19937_64& rng) -> int {
                if (optimaru::random_unit(rng) >= probability) return -1;
                for (int attempt = 0; attempt < 4; ++attempt) {
                    const int talk =
                            static_cast<int>(rng() % static_cast<std::uint64_t>(talkCount));
                    if (tallies->isHotTalk(talk)) return talk;
                }
                return -1;
            };
        }

        auto engine = optimaru::Solver<ConferenceSchedule>(std::move(segmentConfig));
        if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
        lastStep = 0;
        best = engine.solve(schedule, calculator);
        stepOffset += lastStep + 1;
        if (best >= config.target_score) break;
        // Another start failed or reached the target.
        if (config.stop_flag && config.stop_flag->load()) break;
    }
}

}  // namespace

void Solver::solve(ConferenceSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // intern tags / flatten tables
    if (schedule.talks.empty() || schedule.slotRoomCount() == 0) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // The parallel starts run here, because the engine's own multi-start would give each one
    // unsegmented run.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, schedule, [](const Config& config, ConferenceSchedule& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    searchSegments(config_, schedule, calculator);

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(ConferenceSchedule& schedule,
                   optimaru::DecomposedObjective<ConferenceSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.talks.empty() && schedule.slotRoomCount() != 0)
        searchSegments(config_, schedule, calculator);

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace cs
