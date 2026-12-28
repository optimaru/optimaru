#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "es/model/domain.hpp"
#include "es/constraints.hpp"
#include "es/score/calculation/score_calculator.hpp"
#include "es/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/utils/random.hpp"

using namespace es;

namespace {

// dt(0, 8, 0) = day 0 at 08:00.
Minutes dt(int day, int hour, int minute) {
    return static_cast<Minutes>(day) * MINUTES_PER_DAY + hour * 60 + minute;
}

int failures = 0;

void check(const std::string& label, long actualHard, double actualSoft, long expectedHard,
           double expectedSoft) {
    // soft holds a rounded decimal.
    bool ok = (actualHard == expectedHard && std::fabs(actualSoft - expectedSoft) < 1e-6);
    std::printf("  [%s] %-34s got=%ldhard/%gsoft expected=%ldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actualHard, actualSoft, expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// One employee with skill X takes every shift, so each test isolates one constraint.
EmployeeSchedule oneEmployee(std::set<std::string> skills = {"X"}) {
    EmployeeSchedule s;
    s.employees.push_back(Employee{"Worker 01", std::move(skills), {}, {}, {}, {}});
    return s;
}

Shift makeShift(const std::string& id, Minutes start, Minutes end, const std::string& skill = "X") {
    Shift shift;
    shift.id = id;
    shift.start = start;
    shift.end = end;
    shift.requiredSkill = skill;
    shift.employeeIndex = 0;
    return shift;
}

void verifyConstraints() {
    std::printf("== Verifying each constraint in isolation ==\n");

    // requiredSkillCost: the employee has no skill.
    {
        EmployeeSchedule s = oneEmployee(/*skills=*/{});
        s.shifts.push_back(makeShift("case 1.0", dt(0, 9, 0), dt(0, 17, 0), "X"));
        Score sc = ScoreCalculator::score(s);
        check("requiredSkillCost", sc.hard, sc.soft, -1, 0);
    }

    // shiftOverlapCost: 11:00 to 12:00 = 60, plus 1 for two shifts on a day.
    {
        EmployeeSchedule s = oneEmployee();
        s.shifts.push_back(makeShift("case 2.1", dt(0, 8, 0), dt(0, 12, 0)));
        s.shifts.push_back(makeShift("case 2.2", dt(0, 11, 0), dt(0, 13, 0)));
        Score sc = ScoreCalculator::score(s);
        check("shiftOverlapCost (+maxOneShiftPerDayCost)", sc.hard, sc.soft, -(60 + 1), 0);
    }

    // maxOneShiftPerDayCost alone: two shifts on a day without overlap.
    {
        EmployeeSchedule s = oneEmployee();
        s.shifts.push_back(makeShift("case 3.1", dt(0, 8, 0), dt(0, 10, 0)));
        s.shifts.push_back(makeShift("case 3.2", dt(0, 12, 0), dt(0, 14, 0)));
        Score sc = ScoreCalculator::score(s);
        // gap = 12:00 - 10:00 = 120 min, so minRestCost is 600 - 120 = 480; plus 1 for two shifts
        // on a day.
        check("maxOneShiftPerDayCost + minRestCost", sc.hard, sc.soft, -(1 + 480), 0);
    }

    // minRestCost over two days: gap = 27:00 - 22:00 = 300 min, so 600 - 300 = 300.
    {
        EmployeeSchedule s = oneEmployee();
        s.shifts.push_back(makeShift("case 4.1", dt(0, 20, 0), dt(0, 22, 0)));
        s.shifts.push_back(makeShift("case 4.2", dt(1, 3, 0), dt(1, 5, 0)));
        Score sc = ScoreCalculator::score(s);
        check("minRestCost", sc.hard, sc.soft, -300, 0);
    }

    // employeeUnavailabilityCost: an 8-hour shift on an unavailable day = 480.
    {
        EmployeeSchedule s = oneEmployee();
        s.employees[0].unavailableDates = {0};
        s.shifts.push_back(makeShift("case 5.0", dt(0, 9, 0), dt(0, 17, 0)));
        Score sc = ScoreCalculator::score(s);
        check("employeeUnavailabilityCost", sc.hard, sc.soft, -480, 0);
    }

    // undesiredDayCost, in minutes.
    {
        EmployeeSchedule s = oneEmployee();
        s.employees[0].undesiredDates = {0};
        s.shifts.push_back(makeShift("case 6.0", dt(0, 9, 0), dt(0, 17, 0)));
        Score sc = ScoreCalculator::score(s);
        check("undesiredDayCost (soft)", sc.hard, sc.soft, 0, -480);
    }

    // desiredDayCost, in minutes.
    {
        EmployeeSchedule s = oneEmployee();
        s.employees[0].desiredDates = {0};
        s.shifts.push_back(makeShift("case 7.0", dt(0, 9, 0), dt(0, 17, 0)));
        Score sc = ScoreCalculator::score(s);
        check("desiredDayCost (soft reward)", sc.hard, sc.soft, 0, +480);
    }

    // minRestCost with a gap of 0 across midnight: the full 600. Different start days, no overlap.
    {
        EmployeeSchedule s = oneEmployee();
        s.shifts.push_back(makeShift("case 8.1", dt(0, 16, 0), dt(1, 0, 0)));  // ends midnight
        s.shifts.push_back(makeShift("case 8.2", dt(1, 0, 0), dt(1, 8, 0)));   // starts midnight
        Score sc = ScoreCalculator::score(s);
        check("minRestCost, gap=0 (<=)", sc.hard, sc.soft, -600, 0);
    }

    // shiftCountImbalanceCost for the counts 2, 1, 1 on days far apart.
    {
        EmployeeSchedule s;
        for (const char* n : {"Worker 01", "Worker 02", "Worker 03"})
            s.employees.push_back(Employee{n, {"X"}, {}, {}, {}, {}});
        auto add = [&](const char* id, int day, int emp) {
            Shift sh = makeShift(id, dt(day, 8, 0), dt(day, 12, 0));
            sh.employeeIndex = emp;
            s.shifts.push_back(sh);
        };
        add("case 9.0", 0, 0);
        add("case 9.1", 3, 0);  // first worker: 2 shifts (days 0, 3)
        add("case 9.2", 6, 1);  // second worker: 1 shift
        add("case 9.3", 9, 2);  // third worker: 1 shift
        Score sc = ScoreCalculator::score(s);
        // sqrt(6 - 16/3) = 0.81649658, to 6 significant figures.
        check("shiftCountImbalanceCost [2,1,1]", sc.hard, sc.soft, 0, -0.816497);
    }

    // An employee without a shift counts: 2, 0, 0.
    {
        EmployeeSchedule s;
        for (const char* n : {"Worker 01", "Worker 02", "Worker 03"})
            s.employees.push_back(Employee{n, {"X"}, {}, {}, {}, {}});
        auto add = [&](const char* id, int day, int emp) {
            Shift sh = makeShift(id, dt(day, 8, 0), dt(day, 12, 0));
            sh.employeeIndex = emp;
            s.shifts.push_back(sh);
        };
        add("case 10.0", 0, 0);
        add("case 10.1", 3, 0);  // first worker: 2 shifts; the others: 0
        Score sc = ScoreCalculator::score(s);
        // sqrt(4 - 4/3) = 1.63299316, to 6 significant figures.
        check("shiftCountImbalanceCost [2,0,0]", sc.hard, sc.soft, 0, -1.63299);
    }

    std::printf("\n");
}

// A small made-up roster.
EmployeeSchedule buildDemo(int days, int shiftsPerDay, std::uint64_t seed) {
    EmployeeSchedule s;
    const std::vector<std::string> skills = {"Skill A", "Skill B", "Skill C"};

    // Worker 06 has every skill, so the roster stays feasible on days when others are unavailable.
    s.employees = {
            Employee{"Worker 01", {"Skill A", "Skill B"}, {2}, {}, {0}, {}},
            Employee{"Worker 02", {"Skill A"}, {}, {3}, {1}, {}},
            Employee{"Worker 03", {"Skill B", "Skill C"}, {1}, {}, {}, {}},
            Employee{"Worker 04", {"Skill C", "Skill A"}, {}, {0}, {4}, {}},
            Employee{"Worker 05", {"Skill A", "Skill B", "Skill C"}, {4}, {}, {}, {}},
            Employee{"Worker 06", {"Skill A", "Skill B", "Skill C"}, {}, {}, {}, {}},
    };

    std::mt19937_64 rng(seed);
    int id = 0;
    for (int d = 0; d < days; ++d) {
        for (int k = 0; k < shiftsPerDay; ++k) {
            // Morning 07-15 or evening 15-23.
            Minutes start = dt(d, (k % 2 == 0) ? 7 : 15, 0);
            Minutes end = start + 8 * 60;
            s.shifts.push_back(makeShift(
                    "Shift " + std::to_string(id++), start, end,
                    skills[optimaru::random_int(rng, 0, static_cast<int>(skills.size()) - 1)]));
        }
    }
    for (Shift& shift : s.shifts) shift.employeeIndex = -1;
    return s;
}

void solveDemo(int days, int shiftsPerDay, int seconds) {
    EmployeeSchedule schedule = buildDemo(days, shiftsPerDay, /*seed=*/42);
    std::printf(
            "== Solving a demo roster (%d days x %d shifts/day = %d shifts, %zu employees, %ds) "
            "==\n",
            days, shiftsPerDay, days * shiftsPerDay, schedule.employees.size(), seconds);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(seconds);
    config.seed = 42;
    config.on_new_best = [](std::int64_t step, const Score& sc) {
        std::printf("    new best @step %-8lld %s\n", static_cast<long long>(step),
                    sc.str().c_str());
    };
    Solver solver(config);
    solver.solve(schedule);

    std::printf("  final score: %s  (feasible=%s)\n", schedule.score.str().c_str(),
                schedule.score.feasible() ? "true" : "false");

    std::vector<int> load(schedule.employees.size(), 0);
    for (const Shift& shift : schedule.shifts)
        if (shift.employeeIndex >= 0) ++load[shift.employeeIndex];
    for (std::size_t e = 0; e < schedule.employees.size(); ++e)
        std::printf("    %-10s: %d shifts\n", schedule.employees[e].name.c_str(), load[e]);
    std::printf("\n");
}

}  // namespace

// A long random walk of changes and swaps: the default assembly must equal a full recompute at
// every step.
void verifyDefaultAssembly() {
    std::printf("== Verifying incremental scoring == full recompute ==\n");
    EmployeeSchedule s = buildDemo(/*days*/ 6, /*shiftsPerDay*/ 4, /*seed*/ 7);
    const int employeeCount = static_cast<int>(s.employees.size());
    for (int i = 0; i < static_cast<int>(s.shifts.size()); ++i)
        s.shifts[i].employeeIndex = i % employeeCount;

    ScoreCalculator::prepare(s);  // the skill masks the components read
    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<EmployeeSchedule> editor(s, calc);
    EmployeeSchedule shadow = s;
    std::mt19937_64 rng(123);

    int mismatches = 0;
    const int steps = 50000;
    for (int step = 0; step < steps; ++step) {
        if (optimaru::random_unit(rng) < 0.75) {
            const int shift =
                    optimaru::random_index(rng, static_cast<int>(s.shifts.size()));  // ChangeMove
            editor.assign(shift, optimaru::random_index(rng, employeeCount));
        } else {
            int s1 = optimaru::random_index(rng, static_cast<int>(s.shifts.size()));  // SwapMove
            int s2 = optimaru::random_index(rng, static_cast<int>(s.shifts.size()));
            int v1 = s.shifts[s1].employeeIndex, v2 = s.shifts[s2].employeeIndex;
            editor.assign(s1, v2);
            editor.assign(s2, v1);
        }
        for (int i = 0; i < static_cast<int>(shadow.shifts.size()); ++i)
            shadow.shifts[i].employeeIndex = s.shifts[i].employeeIndex;
        Score full = ScoreCalculator::score(shadow);
        Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    if (mismatches == 0) {
        std::printf("  [PASS] %d random moves, incremental matched full recompute exactly\n\n",
                    steps);
    } else {
        std::printf("  [FAIL] %d / %d steps mismatched\n\n", mismatches, steps);
        ++failures;
    }
}

int main(int argc, char** argv) {
    int days = (argc > 1) ? std::atoi(argv[1]) : 5;
    int shiftsPerDay = (argc > 2) ? std::atoi(argv[2]) : 4;
    int seconds = (argc > 3) ? std::atoi(argv[3]) : 3;

    verifyConstraints();
    verifyDefaultAssembly();
    solveDemo(days, shiftsPerDay, seconds);

    if (failures == 0) {
        std::printf("All constraint checks PASSED.\n");
        return 0;
    }
    std::printf("%d constraint check(s) FAILED.\n", failures);
    return 1;
}
