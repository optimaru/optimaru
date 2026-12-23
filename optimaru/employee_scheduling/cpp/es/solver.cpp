#include "es/solver.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "es/constraints.hpp"
#include "es/score/calculation/score_calculator.hpp"
#include "es/move/custom/eligible_employees.hpp"
#include "es/move/custom/window_swap.hpp"
#include "es/move/custom/smart_change_move.hpp"
#include "es/move/custom/unassign_move.hpp"
#include "es/move/strategies/ruin_recreate/ruin/employee_hot_ruin_operator.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/extending.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("es/ext/moves.hpp")
#include "es/ext/moves.hpp"
#endif

namespace es {

namespace {

using Clock = std::chrono::steady_clock;

// Diagnostic: when ES_PHASE_TIMING is set, log wall time spent in each solve
// phase to stderr. Off by default (no output, negligible cost).
inline bool phaseTimingEnabled() {
    static const bool on = std::getenv("ES_PHASE_TIMING") != nullptr;
    return on;
}
inline void logPhase(const char* name, Clock::time_point start) {
    if (!phaseTimingEnabled()) return;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::fprintf(stderr, "[phase-timing] %-24s %8.1f ms\n", name, ms);
}

// Split the total budget: local search gets time_limit*(1-fraction), the rest
// is left for the greedy hard-repair (bounded by the solve-wide deadline).
inline std::chrono::milliseconds localSearchLimit(const Solver::Config& config) {
    const double fraction = std::clamp(config.greedy_repair_budget_fraction, 0.0, 0.9);
    const auto ms = static_cast<std::int64_t>(
            std::chrono::duration<double, std::milli>(config.time_limit).count() *
            (1.0 - fraction));
    return std::chrono::milliseconds(ms);
}

// The engine's moves pass over a pinned shift only while another one is movable,
// so with every shift pinned there must be no search at all.
inline bool allShiftsPinned(const EmployeeSchedule& schedule) {
    return std::all_of(schedule.shifts.begin(), schedule.shifts.end(),
                       [](const Shift& shift) { return shift.pinned; });
}

int bitCount(std::uint64_t x) {
    int count = 0;
    while (x != 0) {
        x &= x - 1;
        ++count;
    }
    return count;
}

void seedDayAwareInitialRoster(const Solver::Config& config, EmployeeSchedule& schedule) {
    if (!config.guided_moves || !config.employee_greedy_construction || schedule.shifts.empty() ||
        schedule.employees.empty()) {
        return;
    }
    bool hasUnassigned = false;
    int horizon = 0;
    for (const Shift& shift : schedule.shifts) {
        if (shift.employeeIndex < 0) hasUnassigned = true;
        horizon = std::max(horizon, shift.startDay + 1);
    }
    if (!hasUnassigned || horizon <= 0) return;

    const int employeeCount = static_cast<int>(schedule.employees.size());
    const std::vector<std::vector<int>> eligible = buildEligibleEmployees(schedule);
    std::vector<std::vector<int>> shiftsByDay(horizon);
    for (int s = 0; s < static_cast<int>(schedule.shifts.size()); ++s) {
        const int day = schedule.shifts[s].startDay;
        if (day >= 0 && day < horizon) shiftsByDay[day].push_back(s);
    }

    std::vector<int> consecutive(employeeCount, 0);
    std::vector<int> load(employeeCount, 0);
    std::vector<char> workedToday(employeeCount, 0);
    for (int day = 0; day < horizon; ++day) {
        std::fill(workedToday.begin(), workedToday.end(), 0);
        for (int shift : shiftsByDay[day]) {
            const int employee = schedule.shifts[shift].employeeIndex;
            if (employee >= 0 && employee < employeeCount) {
                workedToday[employee] = 1;
                ++load[employee];
            }
        }

        std::vector<int> unassigned;
        for (int shift : shiftsByDay[day]) {
            if (schedule.shifts[shift].employeeIndex < 0) unassigned.push_back(shift);
        }
        std::sort(unassigned.begin(), unassigned.end(), [&](int a, int b) {
            const std::size_t ea = eligible[a].size();
            const std::size_t eb = eligible[b].size();
            if (ea != eb) return ea < eb;  // scarce skills first
            return a < b;
        });

        for (int shift : unassigned) {
            int bestEmployee = -1;
            bool bestWouldExceed = true;
            bool bestUndesired = true;
            int bestRun = std::numeric_limits<int>::max();
            int bestFlexibility = std::numeric_limits<int>::max();
            int bestLoad = std::numeric_limits<int>::max();
            for (int employee : eligible[shift]) {
                if (employee < 0 || employee >= employeeCount || workedToday[employee]) continue;
                const bool wouldExceed =
                        consecutive[employee] >= config.employee_run_repair_max_days;
                // Prefer NOT starting a worker on a day they would rather have
                // off, so the initial roster does not create preference
                // violations the search then has to undo. Ranked just under the
                // consecutive-cap guard, above the load-balancing tie-breaks.
                const bool undesiredToday =
                        schedule.employees[employee].undesiredDates.count(day) > 0;
                const int run = consecutive[employee];
                const int flexibility = bitCount(schedule.employees[employee].skillMask);
                const int employeeLoad = load[employee];
                const bool better =
                        bestEmployee < 0 || wouldExceed < bestWouldExceed ||
                        (wouldExceed == bestWouldExceed &&
                         (undesiredToday < bestUndesired ||
                          (undesiredToday == bestUndesired &&
                           (run < bestRun || (run == bestRun && (flexibility < bestFlexibility ||
                                                                 (flexibility == bestFlexibility &&
                                                                  employeeLoad < bestLoad)))))));
                if (better) {
                    bestEmployee = employee;
                    bestWouldExceed = wouldExceed;
                    bestUndesired = undesiredToday;
                    bestRun = run;
                    bestFlexibility = flexibility;
                    bestLoad = employeeLoad;
                }
            }
            if (bestEmployee >= 0) {
                schedule.shifts[shift].employeeIndex = bestEmployee;
                workedToday[bestEmployee] = 1;
                ++load[bestEmployee];
            }
        }

        for (int employee = 0; employee < employeeCount; ++employee) {
            consecutive[employee] = workedToday[employee] ? consecutive[employee] + 1 : 0;
        }
    }
}

struct RelocationRepair {
    bool found = false;
    int shift = -1;
    int oldEmployee = -1;
    int newEmployee = -1;
    int shift2 = -1;
    int oldEmployee2 = -1;
    int newEmployee2 = -1;
    Score score{std::numeric_limits<std::int64_t>::min(), -std::numeric_limits<double>::infinity()};
};

struct EmployeeDayIndex {
    int employeeCount = 0;
    int horizon = 0;
    std::vector<int> dayLoad;
    std::vector<int> singleShift;

    std::size_t offset(int employee, int day) const {
        return static_cast<std::size_t>(employee) * horizon + day;
    }

    int load(int employee, int day) const { return dayLoad[offset(employee, day)]; }

    int singleShiftOnDay(int employee, int day) const {
        const std::size_t index = offset(employee, day);
        return dayLoad[index] == 1 ? singleShift[index] : -1;
    }
};

EmployeeDayIndex buildEmployeeDayIndex(const EmployeeSchedule& schedule) {
    EmployeeDayIndex index;
    index.employeeCount = static_cast<int>(schedule.employees.size());
    for (const Shift& shift : schedule.shifts) {
        index.horizon = std::max(index.horizon, shift.startDay + 1);
    }
    if (index.employeeCount <= 0 || index.horizon <= 0) return index;

    const std::size_t size = static_cast<std::size_t>(index.employeeCount) * index.horizon;
    index.dayLoad.assign(size, 0);
    index.singleShift.assign(size, -1);
    for (int s = 0; s < static_cast<int>(schedule.shifts.size()); ++s) {
        const int employee = schedule.shifts[s].employeeIndex;
        const int day = schedule.shifts[s].startDay;
        if (employee < 0 || employee >= index.employeeCount || day < 0 || day >= index.horizon) {
            continue;
        }
        const std::size_t pos = index.offset(employee, day);
        if (index.dayLoad[pos] == 0) {
            index.singleShift[pos] = s;
        } else {
            index.singleShift[pos] = -1;
        }
        ++index.dayLoad[pos];
    }
    return index;
}

void applyRepair(optimaru::Editor<EmployeeSchedule>& editor, const RelocationRepair& repair) {
    if (repair.shift2 >= 0) editor.begin_batch();
    editor.assign(repair.shift, repair.newEmployee);
    if (repair.shift2 >= 0) editor.assign(repair.shift2, repair.newEmployee2);
    if (repair.shift2 >= 0) editor.end_batch();
}

// Every repair scan scores each candidate, so on a large roster one scan can
// outlast the budget. A scan polls this after each evaluation and, once it
// reports expiry, stops with the best repair found so far.
class RepairDeadline {
public:
    explicit RepairDeadline(Clock::time_point deadline) : deadline_(deadline) {}

    bool expired() {
        return ++evaluations_ % kEvaluationsPerCheck == 0 && Clock::now() >= deadline_;
    }

private:
    static constexpr std::uint32_t kEvaluationsPerCheck = 64;
    Clock::time_point deadline_;
    std::uint32_t evaluations_ = 0;
};

RelocationRepair bestDayRepair(optimaru::Editor<EmployeeSchedule>& editor,
                               const std::vector<std::vector<int>>& eligible,
                               RepairDeadline& deadline) {
    EmployeeSchedule& schedule = editor.solution();
    const int employeeCount = static_cast<int>(schedule.employees.size());
    const int shiftCount = static_cast<int>(schedule.shifts.size());
    RelocationRepair best;
    const EmployeeDayIndex dayIndex = buildEmployeeDayIndex(schedule);
    const int horizon = dayIndex.horizon;
    if (horizon <= 0) return best;

    for (int shift = 0; shift < shiftCount; ++shift) {
        if (schedule.shifts[shift].pinned) continue;  // never relocate a pinned shift
        const int oldEmployee = schedule.shifts[shift].employeeIndex;
        const int day = schedule.shifts[shift].startDay;
        if (oldEmployee < 0 || day < 0 || day >= horizon) continue;
        if (dayIndex.load(oldEmployee, day) <= 1) continue;
        for (int target : eligible[shift]) {
            if (target == oldEmployee || target < 0 || target >= employeeCount) continue;
            if (dayIndex.load(target, day) != 0) continue;
            editor.assign(shift, target);
            Score score = editor.score();
            editor.assign(shift, oldEmployee);
            if (!best.found || score > best.score) {
                best.found = true;
                best.shift = shift;
                best.oldEmployee = oldEmployee;
                best.newEmployee = target;
                best.score = score;
            }
            if (deadline.expired()) return best;
        }
    }
    return best;
}

RelocationRepair bestRunRepair(optimaru::Editor<EmployeeSchedule>& editor,
                               const std::vector<std::vector<int>>& eligible, int maxDays,
                               RepairDeadline& deadline) {
    EmployeeSchedule& schedule = editor.solution();
    const int employeeCount = static_cast<int>(schedule.employees.size());
    RelocationRepair best;
    const EmployeeDayIndex dayIndex = buildEmployeeDayIndex(schedule);
    const int horizon = dayIndex.horizon;
    if (horizon <= 0) return best;

    for (int employee = 0; employee < employeeCount; ++employee) {
        int first = -1;
        for (int day = 0; day <= horizon; ++day) {
            const bool worked = day < horizon && dayIndex.load(employee, day) > 0;
            if (worked && first < 0) {
                first = day;
            } else if ((!worked || day == horizon) && first >= 0) {
                const int last = day - 1;
                if (last - first + 1 > maxDays) {
                    for (int d = first; d <= last; ++d) {
                        const int shiftOnDay = dayIndex.singleShiftOnDay(employee, d);
                        if (shiftOnDay < 0 || schedule.shifts[shiftOnDay].pinned) continue;
                        for (int target : eligible[shiftOnDay]) {
                            if (target == employee || target < 0 || target >= employeeCount)
                                continue;
                            if (dayIndex.load(target, d) != 0) continue;
                            editor.assign(shiftOnDay, target);
                            Score score = editor.score();
                            editor.assign(shiftOnDay, employee);
                            if (!best.found || score > best.score) {
                                best.found = true;
                                best.shift = shiftOnDay;
                                best.oldEmployee = employee;
                                best.newEmployee = target;
                                best.score = score;
                            }
                            if (deadline.expired()) return best;
                        }
                    }
                }
                first = -1;
            }
        }
    }
    return best;
}

RelocationRepair bestRunSwapRepair(optimaru::Editor<EmployeeSchedule>& editor,
                                   const std::vector<std::vector<int>>& eligible, int maxDays,
                                   RepairDeadline& deadline) {
    EmployeeSchedule& schedule = editor.solution();
    const int employeeCount = static_cast<int>(schedule.employees.size());
    RelocationRepair best;
    const EmployeeDayIndex dayIndex = buildEmployeeDayIndex(schedule);
    const int horizon = dayIndex.horizon;
    if (horizon <= 0) return best;
    auto eligibleFor = [&](int shift, int employee) {
        const std::vector<int>& pool = eligible[shift];
        return std::find(pool.begin(), pool.end(), employee) != pool.end();
    };

    for (int employee = 0; employee < employeeCount; ++employee) {
        int first = -1;
        for (int day = 0; day <= horizon; ++day) {
            const bool worked = day < horizon && dayIndex.load(employee, day) > 0;
            if (worked && first < 0) {
                first = day;
            } else if ((!worked || day == horizon) && first >= 0) {
                const int last = day - 1;
                if (last - first + 1 > maxDays) {
                    for (int d = first; d <= last; ++d) {
                        const int shiftA = dayIndex.singleShiftOnDay(employee, d);
                        if (shiftA < 0 || schedule.shifts[shiftA].pinned) continue;
                        for (int target : eligible[shiftA]) {
                            if (target == employee || target < 0 || target >= employeeCount) {
                                continue;
                            }
                            if (dayIndex.load(target, d) != 0) continue;
                            for (int d2 = 0; d2 < horizon; ++d2) {
                                if (d2 == d) continue;
                                if (dayIndex.load(employee, d2) != 0) continue;
                                const int shiftB = dayIndex.singleShiftOnDay(target, d2);
                                if (shiftB < 0 || schedule.shifts[shiftB].pinned ||
                                    !eligibleFor(shiftB, employee))
                                    continue;
                                editor.begin_batch();
                                editor.assign(shiftA, target);
                                editor.assign(shiftB, employee);
                                editor.end_batch();
                                Score score = editor.score();
                                editor.begin_batch();
                                editor.assign(shiftB, target);
                                editor.assign(shiftA, employee);
                                editor.end_batch();
                                if (!best.found || score > best.score) {
                                    best.found = true;
                                    best.shift = shiftA;
                                    best.oldEmployee = employee;
                                    best.newEmployee = target;
                                    best.shift2 = shiftB;
                                    best.oldEmployee2 = target;
                                    best.newEmployee2 = employee;
                                    best.score = score;
                                }
                                if (deadline.expired()) return best;
                            }
                        }
                    }
                }
                first = -1;
            }
        }
    }
    return best;
}

template <typename Calculator>
void greedyHardRepair(const Solver::Config& config, EmployeeSchedule& schedule,
                      Calculator& calculator, Clock::time_point deadline) {
    if (!config.guided_moves || schedule.shifts.empty() || schedule.employees.empty()) return;
    // Respect the solve-wide wall-clock budget. Run to convergence with no time
    // check, this final repair could overshoot the limit many times over on a
    // many-constraint instance where local search never reaches feasibility
    // (a 3s budget ran 34s; a 20s budget ran 184s). The deadline is
    // checked between repair scans and inside them (see RepairDeadline). Only a
    // strict improvement is applied: two equal repairs could undo each other
    // until the step limit.
    if (Clock::now() >= deadline) return;
    // The run is over (see Config::stop_flag: a sibling start failed, or one
    // reached the target): skip the repair.
    if (config.stop_flag && config.stop_flag->load()) return;
    optimaru::Editor<EmployeeSchedule> editor(schedule, calculator);
    Score current = editor.score();
    if (current.hard >= 0) return;

    const std::vector<std::vector<int>> eligible = buildEligibleEmployees(schedule);
    RepairDeadline scanDeadline(deadline);
    const int maxSteps = static_cast<int>(schedule.shifts.size()) * 2;
    int steps = 0;
    for (int cycle = 0;
         cycle < 4 && steps < maxSteps && current.hard < 0 && Clock::now() < deadline; ++cycle) {
        bool changed = false;
        if (config.employee_day_repair_moves) {
            while (steps < maxSteps && Clock::now() < deadline) {
                RelocationRepair day = bestDayRepair(editor, eligible, scanDeadline);
                if (!day.found || !(day.score > current)) break;
                applyRepair(editor, day);
                current = day.score;
                changed = true;
                ++steps;
            }
            if (current.hard >= 0) break;
        }
        if (config.employee_run_repair_moves) {
            while (steps < maxSteps && current.hard < 0 && Clock::now() < deadline) {
                RelocationRepair run = bestRunSwapRepair(
                        editor, eligible, config.employee_run_repair_max_days, scanDeadline);
                RelocationRepair relocate = bestRunRepair(
                        editor, eligible, config.employee_run_repair_max_days, scanDeadline);
                if (relocate.found && (!run.found || relocate.score > run.score)) {
                    run = relocate;
                }
                if (!run.found || !(run.score > current)) break;
                applyRepair(editor, run);
                current = run.score;
                changed = true;
                ++steps;
            }
        }
        if (!changed) break;
    }
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<EmployeeSchedule>& engine, const Solver::Config& config,
                   const EmployeeSchedule& schedule,
                   const std::shared_ptr<const std::vector<std::vector<int>>>& eligible,
                   const PenalizedGetter& penalizedRef, const ShiftsOfGetter& shiftsOfRef) {
    if (config.guided_moves && config.smart_change_moves) {
        engine.add_move_operator(std::make_unique<SmartChangeMove>(
                *eligible, config.smart_change_candidate_count, penalizedRef, shiftsOfRef));
    }
    if (config.guided_moves && config.employee_window_moves) {
        engine.add_move_operator(std::make_unique<EmployeeWindowSwapMove>(
                schedule, config.employee_window_max_days, config.employee_window_partners,
                config.employee_window_eligible_partners ? eligible : nullptr, penalizedRef,
                shiftsOfRef));
    }
    if (config.guided_moves && config.employee_ruin_moves) {
        engine.add_ruin_operator(std::make_unique<EmployeeHotRuinOperator>(
                config.employee_window_max_days, penalizedRef, shiftsOfRef));
    }
    if (config.employee_unassign_moves) {
        engine.add_move_operator(
                std::make_unique<UnassignMove>(schedule, penalizedRef, shiftsOfRef));
    }
}

// Engine setup shared by both solve() overloads. `penalized` / `shiftsOf`
// read the violation-guidance state of the assembly: its penalized_units()
// and members_per_unit().
template <typename Calculator, typename PenalizedFn, typename ShiftsOfFn>
void runEngine(const Solver::Config& config, EmployeeSchedule& schedule, Calculator& calculator,
               PenalizedFn penalized, ShiftsOfFn shiftsOf,
               std::chrono::milliseconds localSearchLimit) {
    const int shiftCount = static_cast<int>(schedule.shifts.size());

    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Local search gets its share of the budget; the greedy repair has the rest.
    engineConfig.stop.time_limit = localSearchLimit;
    if (config.history_length == 0) {
        throw std::invalid_argument("lateAcceptanceSize must be positive");
    }
    optimaru::check_config(config);
    engineConfig.acceptance.history_length = config.history_length;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.moves.relocate_weight = config.relocate_weight;
    engineConfig.moves.list_swap_weight = config.list_swap_weight;
    engineConfig.moves.two_opt_weight = config.two_opt_weight;
    engineConfig.moves.or_opt_weight = config.or_opt_weight;
    engineConfig.moves.tail_swap_weight = config.tail_swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config.descent_max_sweeps;
    engineConfig.custom_moves.share = config.custom_move_probability;

    // Guided move selection: the domain heuristics plugged into the engine's
    // recommender hooks (returning -1 falls back to uniform-random selection).
    // Shared with the window move (when it draws eligible partners), which
    // keeps it alive as long as the engine; read-only from here on.
    auto eligible = std::make_shared<std::vector<std::vector<int>>>();
    if (config.guided_moves) {
        // Axis A precompute: for each shift, the employees that can work it
        // without a hard violation (required skill AND available on the days).
        *eligible = buildEligibleEmployees(schedule);

        // Axis B: 70% of the time pick a shift belonging to an employee that
        // currently has a hard violation (the "hot spots"). Once feasible there
        // are no penalized employees, so this naturally falls back to uniform
        // exploration for soft optimisation.
        engineConfig.selection.entity_hint = [penalized, shiftsOf](std::mt19937_64& rng) -> int {
            const std::vector<int>& hot = penalized();
            if (hot.empty()) return -1;
            if (optimaru::random_unit(rng) >= 0.70) return -1;
            const std::vector<int>& list = shiftsOf(hot[rng() % hot.size()]);
            if (list.empty()) return -1;
            return list[rng() % list.size()];
        };

        // Axis A: 85% from the skill-capable/available pool, 15% fully random
        // (to keep diversity and allow escaping local optima).
        engineConfig.selection.value_hint = [eligible](std::mt19937_64& rng, int s) -> int {
            const std::vector<int>& pool = (*eligible)[s];
            if (pool.empty()) return -1;
            if (optimaru::random_unit(rng) >= 0.85) return -1;
            return pool[rng() % pool.size()];
        };
    }

    // Temporal nearby lists: bias swap partners / descent pairs / related-ruin
    // clusters toward shifts starting close in time — the window where the
    // pairwise hard constraints (overlap, one-per-day, min-rest) interact.
    // The meter reads an immutable start-time table, so it is safe across
    // multi-start threads.
    if (config.nearby_shifts && shiftCount >= 2) {
        auto starts = std::make_shared<std::vector<Minutes>>();
        starts->reserve(shiftCount);
        for (const Shift& sh : schedule.shifts) starts->push_back(sh.start);
        // Neighbor-list size: the densest 24h start-time window of the
        // instance (every shift a pair penalty could bind to is inside it).
        std::vector<Minutes> sorted(starts->begin(), starts->end());
        std::sort(sorted.begin(), sorted.end());
        int maxWindow = 1;
        std::size_t lo = 0;
        for (std::size_t hi = 0; hi < sorted.size(); ++hi) {
            while (sorted[hi] - sorted[lo] > MINUTES_PER_DAY) ++lo;
            maxWindow = std::max(maxWindow, static_cast<int>(hi - lo + 1));
        }
        engineConfig.selection.nearby.distance = [starts](int a, int b) {
            const Minutes d = (*starts)[a] - (*starts)[b];
            return static_cast<double>(d < 0 ? -d : d);
        };
        engineConfig.selection.nearby.size = std::min(shiftCount - 1, maxWindow);
        engineConfig.selection.nearby.probability = config.nearby_shifts_probability;
    }

    optimaru::Solver<EmployeeSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config, schedule, eligible, penalized, shiftsOf);
    engine.solve(schedule, calculator);
}

// The search of both solve() overloads on a seeded roster: the engine (the
// construction heuristic and the local search), then the greedy hard repair
// with the rest of the budget. `config` is the caller's configuration, `own`
// the one the engine runs with (see solve()). DecomposedObjective compiles
// compatible delta constraints into structural groups at reset and leaves all
// others on the generic path.
void search(const Solver::Config& config, const Solver::Config& own, EmployeeSchedule& schedule,
            optimaru::DecomposedObjective<EmployeeSchedule>& calculator,
            Clock::time_point deadline) {
    const auto tEngine = Clock::now();
    runEngine(
            own, schedule, calculator,
            [&calculator]() -> const std::vector<int>& { return calculator.penalized_units(); },
            [&calculator](int e) -> const std::vector<int>& {
                return calculator.members_per_unit()[e];
            },
            localSearchLimit(config));
    logPhase("engine(CH+LS)", tEngine);
    const auto tRepair = Clock::now();
    greedyHardRepair(config, schedule, calculator, deadline);
    logPhase("greedyHardRepair", tRepair);
}

}  // namespace

void Solver::solve(EmployeeSchedule& schedule) {
    const auto deadline = optimaru::solve_started_at(config_) + config_.time_limit;
    if (schedule.employees.empty() || allShiftsPinned(schedule)) {
        schedule.score = ScoreCalculator::score(schedule);
        return;
    }

    ScoreCalculator::prepare(schedule);  // intern skills / precompute day indices
    // The day-aware seed is this solver's own start, not a caller's: the
    // construction portfolio (construct/construction_extension.hpp) may replace it.
    Config own = config_;
    own.construction_prebuilt = config_.construction_prebuilt || optimaru::nothing_placed(schedule);
    seedDayAwareInitialRoster(config_, schedule);

    // Independent parallel starts: each one is a single-start Solver of its
    // own, on a copy of the seeded roster.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(own, schedule,
                                        [](const Config& config, EmployeeSchedule& candidate, int) {
                                            Solver worker(config);
                                            worker.solve(candidate);
                                        });
        return;
    }

    // The default constraint assembly.
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    search(config_, own, schedule, calculator, deadline);

    // The final score: the full recompute, which scores the eight defaults
    // exactly as the default assembly does.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(EmployeeSchedule& schedule,
                   optimaru::DecomposedObjective<EmployeeSchedule>& calculator) {
    const auto deadline = optimaru::solve_started_at(config_) + config_.time_limit;
    ScoreCalculator::prepare(schedule);
    const auto tSeed = Clock::now();
    Config own = config_;  // as in solve(schedule)
    own.construction_prebuilt = config_.construction_prebuilt || optimaru::nothing_placed(schedule);
    seedDayAwareInitialRoster(config_, schedule);
    logPhase("seed", tSeed);

    if (!schedule.employees.empty() && !allShiftsPinned(schedule)) {
        search(config_, own, schedule, calculator, deadline);
    }

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace es
