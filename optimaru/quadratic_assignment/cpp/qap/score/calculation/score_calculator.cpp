#include "qap/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "qap/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace qap {

namespace {

void requireSquare(const std::vector<std::vector<std::int64_t>>& matrix, int n, const char* what) {
    if (static_cast<int>(matrix.size()) != n) {
        throw std::invalid_argument(std::string(what) + " must have " + std::to_string(n) +
                                    " rows, not " + std::to_string(matrix.size()));
    }
    for (const auto& row : matrix) {
        if (static_cast<int>(row.size()) != n) {
            throw std::invalid_argument(std::string(what) + " must be a " + std::to_string(n) +
                                        " x " + std::to_string(n) + " matrix");
        }
    }
}

void requireIndex(int index, int n, const std::string& what) {
    if (index < 0 || index >= n)
        throw std::invalid_argument(what + " index " + std::to_string(index) + " out of range");
}

std::int64_t maxAbs(const std::vector<std::vector<std::int64_t>>& matrix) {
    std::int64_t best = 0;
    for (const auto& row : matrix) {
        for (std::int64_t value : row) {
            if (value == std::numeric_limits<std::int64_t>::min())
                throw std::overflow_error("matrix entries must fit in int64 with their negation");
            best = std::max(best, value < 0 ? -value : value);
        }
    }
    return best;
}

// Refuses matrices whose worst case (sum |flow| * max |distance| plus the largest |direct cost| of
// every facility) could overflow int64.
void requireNoOverflow(const QuadraticAssignmentProblem& problem) {
    const long double limit =
            static_cast<long double>(std::numeric_limits<std::int64_t>::max()) / 4;
    const long double maxDistance = static_cast<long double>(maxAbs(problem.distances));
    long double bound = 0;
    for (const auto& row : problem.flows) {
        for (std::int64_t value : row)
            bound += std::fabs(static_cast<long double>(value)) * maxDistance;
    }
    if (problem.assignmentCosts) {
        maxAbs(*problem.assignmentCosts);
        for (const auto& row : *problem.assignmentCosts) {
            long double rowMax = 0;
            for (std::int64_t value : row)
                rowMax = std::max(rowMax, std::fabs(static_cast<long double>(value)));
            bound += rowMax;
        }
    }
    if (bound > limit) {
        throw std::overflow_error(
                "flows * distances and assignment_costs are too large to score in int64");
    }
}

}  // namespace

void ScoreCalculator::prepare(QuadraticAssignmentProblem& problem) {
    if (problem.prepared) return;

    optimaru::require_unique_ids(problem.facilities, "facility");
    optimaru::require_unique_ids(problem.locations, "location");

    const int n = problem.facilityCount();
    if (problem.locationCount() != n) {
        throw std::invalid_argument("facilities and locations must have the same size (" +
                                    std::to_string(n) +
                                    " != " + std::to_string(problem.locationCount()) + ")");
    }
    requireSquare(problem.flows, n, "flows");
    requireSquare(problem.distances, n, "distances");
    if (problem.assignmentCosts) requireSquare(*problem.assignmentCosts, n, "assignment_costs");
    requireNoOverflow(problem);

    for (const Facility& facility : problem.facilities) {
        if (facility.demand && *facility.demand < 0)
            throw std::invalid_argument("facility '" + facility.id +
                                        "': demand must be non-negative");
        if (facility.location < -1 || facility.location >= n) {
            throw std::invalid_argument("facility '" + facility.id + "': location index " +
                                        std::to_string(facility.location) + " out of range");
        }
    }
    for (const Location& location : problem.locations) {
        if (location.capacity && *location.capacity < 0)
            throw std::invalid_argument("location '" + location.id +
                                        "': capacity must be non-negative");
    }

    problem.n = n;
    const std::size_t cells = static_cast<std::size_t>(n) * n;
    problem.flow.assign(cells, 0);
    problem.distance.assign(cells, 0);
    problem.direct.assign(cells, 0);
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            const std::size_t cell = static_cast<std::size_t>(a) * n + b;
            problem.flow[cell] = problem.flows[a][b];
            problem.distance[cell] = problem.distances[a][b];
            if (problem.assignmentCosts) problem.direct[cell] = (*problem.assignmentCosts)[a][b];
        }
    }

    problem.demandOf.assign(static_cast<std::size_t>(n), 0);
    for (int f = 0; f < n; ++f) problem.demandOf[f] = problem.facilities[f].demand.value_or(0);
    problem.hasCapacity.assign(static_cast<std::size_t>(n), 0);
    problem.capacityOf.assign(static_cast<std::size_t>(n), 0);
    problem.capacitatedLocations.clear();
    for (int l = 0; l < n; ++l) {
        if (problem.locations[l].capacity) {
            problem.hasCapacity[l] = 1;
            problem.capacityOf[l] = *problem.locations[l].capacity;
            problem.capacitatedLocations.push_back(l);
        }
    }

    problem.fixedFacilityOf.assign(static_cast<std::size_t>(n), -1);
    problem.fixedLocations.clear();
    for (const FixedAssignment& fixed : problem.fixedAssignments) {
        requireIndex(fixed.location, n, "fixed assignment location");
        requireIndex(fixed.facility, n, "fixed assignment facility");
        if (problem.fixedFacilityOf[fixed.location] >= 0) {
            throw std::invalid_argument("location '" + problem.locations[fixed.location].id +
                                        "' is fixed more than once");
        }
        problem.fixedFacilityOf[fixed.location] = fixed.facility;
    }
    for (int l = 0; l < n; ++l) {
        if (problem.fixedFacilityOf[l] >= 0) problem.fixedLocations.push_back(l);
    }

    problem.forbidden.assign(cells, 0);
    std::vector<char> involved(static_cast<std::size_t>(n), 0);
    for (const ForbiddenAssignment& row : problem.forbiddenAssignments) {
        requireIndex(row.facility, n, "forbidden assignment facility");
        requireIndex(row.location, n, "forbidden assignment location");
        problem.forbidden[static_cast<std::size_t>(row.facility) * n + row.location] = 1;
        involved[row.location] = 1;
    }
    problem.forbiddenLocations.clear();
    for (int l = 0; l < n; ++l) {
        if (involved[l]) problem.forbiddenLocations.push_back(l);
    }

    problem.prepared = true;
}

Score ScoreCalculator::score(QuadraticAssignmentProblem& problem) {
    prepare(problem);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(problem);
    problem.score = calculator.score();
    return *problem.score;
}

}  // namespace qap
