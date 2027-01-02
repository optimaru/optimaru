// Instances and checks shared by the C++ tests.
#ifndef TA_TEST_FIXTURES_HPP
#define TA_TEST_FIXTURES_HPP

#include <cstdio>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "ta/constraints.hpp"
#include "ta/model/domain.hpp"
#include "ta/solver.hpp"
#include "optimaru/testing/check.hpp"

namespace ta_test {

using namespace ta;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkScore(const std::string& label, const Score& actual, const Score& expected) {
    const bool ok = actual == expected;
    std::printf("  [%s] %-44s got=%s expected=%s\n", ok ? "PASS" : "FAIL", label.c_str(),
                actual.str().c_str(), expected.str().c_str());
    if (!ok) ++failures;
}

// Every constraint, one that is off by default at weight 1 so that a wrong delta shows.
inline ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    return assembly;
}

// Every move of move/custom/, one that is off by default too.
inline void turnOnEveryMove(Solver::Config& config) {
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.template on<typename decltype(tag)::type>() = true; });
}

// One customer, one task type per added task.
struct Builder {
    TaskAssigningSolution solution;

    Builder() { solution.customers.push_back({"c0", "Customer 0"}); }

    int addCustomer() {
        solution.customers.push_back({"c" + std::to_string(solution.customers.size()), ""});
        return static_cast<int>(solution.customers.size()) - 1;
    }

    int addEmployee(std::vector<std::string> skills, std::vector<Affinity> affinities = {}) {
        Employee employee;
        employee.id = "e" + std::to_string(solution.employees.size());
        employee.fullName = employee.id;
        employee.skills = std::move(skills);
        employee.affinityByCustomer = std::move(affinities);
        solution.employees.push_back(employee);
        return static_cast<int>(solution.employees.size()) - 1;
    }

    int addTask(Minutes baseDuration, std::vector<std::string> requiredSkills = {},
                Priority priority = Priority::MINOR, Minutes minStartTime = 0, int customer = 0) {
        TaskType type;
        type.code = "T" + std::to_string(solution.taskTypes.size());
        type.title = type.code;
        type.baseDuration = baseDuration;
        type.requiredSkills = std::move(requiredSkills);
        solution.taskTypes.push_back(type);

        Task task;
        task.id = std::to_string(solution.tasks.size() + 1);
        task.taskType = static_cast<int>(solution.taskTypes.size()) - 1;
        task.indexInTaskType = 1;
        task.customer = customer;
        task.minStartTime = minStartTime;
        task.priority = priority;
        solution.tasks.push_back(task);
        return static_cast<int>(solution.tasks.size()) - 1;
    }

    void assign(int employee, std::vector<int> tasks) {
        solution.employees[employee].tasks = std::move(tasks);
    }
};

inline TaskAssigningSolution buildRandomInstance(int taskCount, int employeeCount, unsigned seed) {
    const std::vector<std::string> skillPool = {"s0", "s1", "s2", "s3", "s4", "s5"};
    std::mt19937_64 rng(seed);
    Builder b;
    b.addCustomer();
    b.addCustomer();
    b.addCustomer();  // 4 customers in total
    for (int e = 0; e < employeeCount; ++e) {
        std::vector<std::string> skills;
        for (const std::string& skill : skillPool) {
            if (rng() % 100 < 45) skills.push_back(skill);
        }
        std::vector<Affinity> affinities;
        for (int c = 0; c < 4; ++c) affinities.push_back(static_cast<Affinity>(rng() % 4));
        b.addEmployee(std::move(skills), std::move(affinities));
    }
    for (int t = 0; t < taskCount; ++t) {
        std::vector<std::string> required;
        for (const std::string& skill : skillPool) {
            if (rng() % 100 < 20) required.push_back(skill);
        }
        b.addTask(static_cast<Minutes>(10 + rng() % 51), std::move(required),
                  static_cast<Priority>(rng() % 3), static_cast<Minutes>(rng() % 120),
                  static_cast<int>(rng() % 4));
    }
    return b.solution;
}

}  // namespace ta_test

#endif  // TA_TEST_FIXTURES_HPP
