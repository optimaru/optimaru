#include "st/canonical_solver.hpp"

#include <algorithm>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "st/canonical_constraints.hpp"
#include "st/score/calculation/canonical_score_calculator.hpp"
#include "st/move/custom/reassign.hpp"
#include "st/move/custom/kempe_chain.hpp"
#include "st/move/custom/smart_class_swap.hpp"
#include "st/move/custom/unassign.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("st/ext/moves.hpp")
#include "st/ext/moves.hpp"
#endif

namespace st::canon {

namespace {

// Half the share of a move of weight 1.
constexpr double kKempeChainWeight = 0.5;

// What the custom moves need after configureEngine().
struct GuidedSetup {
    std::shared_ptr<std::vector<std::vector<int>>> allowedSlots;
    std::shared_ptr<std::vector<int>> classOf;
    std::vector<std::vector<int>> lessonsOfClass;
};

// The engine's settings but for the entity hint, which needs the calculator.
GuidedSetup configureEngine(const Solver::Config& config, const Timetable& table,
                            optimaru::Settings& engineConfig) {
    engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(4 * table.lessons.size(), 400, 3200);
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config.descent_max_sweeps;

    GuidedSetup setup;

    // Change moves draw only slots the lesson may use; -1 (the engine's uniform draw) when there
    // are none.
    setup.allowedSlots = std::make_shared<std::vector<std::vector<int>>>();
    setup.allowedSlots->reserve(table.lessons.size());
    for (const Lesson& lesson : table.lessons) {
        std::vector<int> slots;
        for (int s = 0; s < table.slotCount(); ++s) {
            if (Timetable::slotAllowed(lesson, s)) slots.push_back(s);
        }
        setup.allowedSlots->push_back(std::move(slots));
    }
    const std::shared_ptr<std::vector<std::vector<int>>>& allowedSlots = setup.allowedSlots;
    engineConfig.selection.value_hint = [allowedSlots](std::mt19937_64& rng,
                                                       int lessonIndex) -> int {
        const std::vector<int>& slots = (*allowedSlots)[lessonIndex];
        if (slots.empty()) return -1;
        return slots[rng() % slots.size()];
    };

    setup.classOf = std::make_shared<std::vector<int>>();
    setup.classOf->reserve(table.lessons.size());
    setup.lessonsOfClass.assign(std::max(1, table.classCount), {});
    for (int i = 0; i < static_cast<int>(table.lessons.size()); ++i) {
        const int classGroup = table.lessons[i].classGroupId;
        setup.classOf->push_back(classGroup);
        setup.lessonsOfClass[classGroup].push_back(i);
    }

    // The nearby list of a lesson is its class, so a nearby swap stays inside one class and the
    // related ruin takes out lessons of one class.
    if (config.same_class_nearby) {
        std::size_t maxClassSize = 0;
        for (const std::vector<int>& members : setup.lessonsOfClass)
            maxClassSize = std::max(maxClassSize, members.size());
        const std::shared_ptr<std::vector<int>>& classOf = setup.classOf;
        engineConfig.selection.nearby.distance = [classOf](int a, int b) {
            return (*classOf)[a] == (*classOf)[b] ? 0.0 : 1.0;
        };
        engineConfig.selection.nearby.size = std::max(1, static_cast<int>(maxClassSize) - 1);
        engineConfig.selection.nearby.probability = config.same_class_nearby_probability;
    }

    // Construct the hardest lessons first: blocks, many teachers, special rooms, few allowed slots.
    auto difficulty = std::make_shared<std::vector<double>>();
    difficulty->reserve(table.lessons.size());
    for (std::size_t i = 0; i < table.lessons.size(); ++i) {
        const Lesson& lesson = table.lessons[i];
        int demand = 0;
        for (int d : lesson.roomTypeDemand) demand += d;
        (*difficulty)
                .push_back(
                        (lesson.blockGroup >= 0 ? 100.0 : 0.0) +
                        10.0 * static_cast<double>(lesson.teachers.size()) + 5.0 * demand +
                        static_cast<double>(table.slotCount() - (*setup.allowedSlots)[i].size()));
    }
    engineConfig.construction.difficulty = [difficulty](int lessonIndex) {
        return (*difficulty)[lessonIndex];
    };

    return setup;
}

// Whether lessons may stay unassigned: no pick of unassignedLessonsCost is hard.
bool allowsUnassigned(const DecomposedCalculator& calculator) {
    for (const auto& global : calculator.global_constraint_list()) {
        if (dynamic_cast<const UnassignedLessonsCost*>(global.get()) != nullptr &&
            global->level == optimaru::Level::Hard) {
            return false;
        }
    }
    return true;
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<Timetable>& engine, const Solver::Config& config,
                   const GuidedSetup& setup, const DecomposedCalculator& calculator) {
    if (config.smart_class_swap_moves) {
        engine.add_move_operator(std::make_unique<SmartClassSwapMove>(
                setup.lessonsOfClass, *setup.classOf, setup.allowedSlots,
                config.smart_class_swap_candidates, calculator));
    }
    if (config.kempe_chain_moves) {
        engine.add_move_operator(std::make_unique<KempeChainMove>(
                                         SharedClassOrTeacher(calculator, setup.allowedSlots)),
                                 kKempeChainWeight);
    }
    if (allowsUnassigned(calculator)) {
        engine.add_move_operator(std::make_unique<UnassignMove>(calculator));
        // Without it too many lessons stay out: only a random change would put one back.
        engine.add_move_operator(
                std::make_unique<ReassignMove>(setup.allowedSlots, config.reassign_candidates));
    }
}

// The default assembly with the soft weights of the config.
ConstraintAssembly weightedDefaults(const ObjectiveWeights& weights) {
    return std::move(defaultConstraints()
                             .weight("teacherGapCost", weights.teacherGapCost)
                             .weight("teacherWorkdayCost", weights.teacherWorkdayCost)
                             .weight("teacherFreeDayCost", weights.teacherFreeDayCost)
                             .weight("classGapCost", weights.classGapCost)
                             .weight("avoidedPeriodCost", weights.avoidedPeriodCost)
                             .weight("nonPreferredPeriodCost", weights.nonPreferredPeriodCost));
}

}  // namespace

void Solver::solve(Timetable& table) {
    ScoreCalculator::prepare(table);  // normalize ids / derived tables
    if (table.lessons.empty() || table.slotCount() == 0) {
        ScoreCalculator::score(table, config_.weights);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the entity hint and the custom moves read a
    // calculator, and each start needs its own.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(config_, table,
                                        [](const Config& config, Timetable& candidate, int) {
                                            Solver(config).solve(candidate);
                                        });
        return;
    }

    DecomposedCalculator calculator;
    weightedDefaults(config_.weights).into(calculator);
    solve(table, calculator);

    // The final score: a full recompute on the best solution.
    table.score = ScoreCalculator::score(table, config_.weights);
}

void Solver::solve(Timetable& table, optimaru::DecomposedObjective<Timetable>& calculator) {
    ScoreCalculator::prepare(table);  // normalize ids / derived tables
    if (table.lessons.empty() || table.slotCount() == 0) {
        calculator.rebuild(table);
        table.score = calculator.score();
        return;
    }
    optimaru::check_config(config_);

    optimaru::Settings engineConfig;
    const GuidedSetup setup = configureEngine(config_, table, engineConfig);

    // Draw the moved lesson from those behind a hard violation; with none left the engine draws
    // uniformly.
    if (config_.hot_lesson_probability > 0.0) {
        const double probability = config_.hot_lesson_probability;
        engineConfig.selection.entity_hint = [&calculator,
                                              probability](std::mt19937_64& rng) -> int {
            if (optimaru::random_unit(rng) >= probability) return -1;
            return calculator.violating_entity(rng);
        };
    }

    optimaru::Solver<Timetable> engine(std::move(engineConfig));
    if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
    registerMoves(engine, config_, setup, calculator);
    engine.solve(table, calculator);

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(table);
    table.score = calculator.score();
}

}  // namespace st::canon
