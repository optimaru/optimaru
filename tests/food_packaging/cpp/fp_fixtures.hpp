#ifndef FP_FIXTURES_HPP
#define FP_FIXTURES_HPP

// What the food packaging tests share: small schedules built by hand, and every constraint and move
// of the use case.

#include <string>
#include <utility>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/model/domain.hpp"
#include "fp/solver.hpp"

namespace fp_test {

using namespace fp;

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

// Far in the future: the end times never cost anything.
constexpr Minutes BIG = 1000000000LL;

// The products of the hand-built schedules; A large (1) is used by no case.
constexpr int PA_S = 0;
constexpr int PB = 2;

// No lines yet. Cleanup B -> A small = 60, A small -> B = 40, A small -> A small = 0.
inline PackagingSchedule handSchedule(int operatorCount) {
    PackagingSchedule s;
    s.fromMinute = 0;
    s.toMinute = 14 * 24 * 60;
    s.products = {{"1", "Product A small"}, {"2", "Product A large"}, {"3", "Product B"}};
    // [previous * 3 + current]
    s.cleanupMinutes = {
            0,  0,
            40,  // previous: A small
            5,  0,
            40,  // previous: A large
            60, 60,
            0,  // previous: B
    };
    for (int o = 0; o < operatorCount; ++o)
        s.operators.push_back({"Operator " + std::to_string(o + 1)});
    return s;
}

struct JobSpec {
    int product;
    Minutes duration;
    Minutes idealEnd = BIG;
    Minutes maxEnd = BIG;
    bool pinned = false;
};

inline int addJob(PackagingSchedule& s, const JobSpec& spec) {
    Job job;
    job.id = std::to_string(s.jobs.size());
    job.name = "job" + job.id;
    job.productIndex = spec.product;
    job.durationMinutes = spec.duration;
    job.idealEndTime = spec.idealEnd;
    job.maxEndTime = spec.maxEnd;
    job.pinned = spec.pinned;
    s.jobs.push_back(std::move(job));
    return static_cast<int>(s.jobs.size()) - 1;
}

// A line that starts at minute 0.
inline void addLine(PackagingSchedule& s, int operator_index, const std::vector<JobSpec>& specs) {
    Line line;
    line.id = std::to_string(s.lines.size());
    line.name = "Line " + line.id;
    line.operator_index = operator_index;
    for (const JobSpec& spec : specs) line.jobs.push_back(addJob(s, spec));
    s.lines.push_back(std::move(line));
}

}  // namespace fp_test

#endif  // FP_FIXTURES_HPP
