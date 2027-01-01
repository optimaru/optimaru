#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "es/model/domain.hpp"
#include "es/solver.hpp"
#include "optimaru/utils/random.hpp"

using namespace es;

namespace {

// dt(0, 8, 0) = day 0 at 08:00.
Minutes dt(int day, int hour, int minute) {
    return static_cast<Minutes>(day) * MINUTES_PER_DAY + hour * 60 + minute;
}

Shift makeShift(const std::string& id, Minutes start, Minutes end, const std::string& skill) {
    Shift shift;
    shift.id = id;
    shift.start = start;
    shift.end = end;
    shift.requiredSkill = skill;
    return shift;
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

int main(int argc, char** argv) {
    int days = (argc > 1) ? std::atoi(argv[1]) : 5;
    int shiftsPerDay = (argc > 2) ? std::atoi(argv[2]) : 4;
    int seconds = (argc > 3) ? std::atoi(argv[3]) : 3;

    solveDemo(days, shiftsPerDay, seconds);
    return 0;
}
