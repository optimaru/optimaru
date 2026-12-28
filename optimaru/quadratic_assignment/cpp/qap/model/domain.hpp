#ifndef QAP_DOMAIN_HPP
#define QAP_DOMAIN_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace qap {

// The engine's own score, without a medium level. Both levels are integers; soft is a double, exact
// below 2^53.
using Score = optimaru::Score;

// `location` is the decision variable, an index into QuadraticAssignmentProblem::locations (-1 =
// unassigned). The search only swaps, so -1 appears only in a partial assignment a caller wrote.
struct Facility {
    std::string id;
    // nullopt = not listed (demand 0).
    std::optional<std::int64_t> demand;

    int location = -1;  // decision variable; -1 == unassigned

    bool isAssigned() const { return location >= 0; }
};

struct Location {
    std::string id;
    // nullopt = no limit.
    std::optional<std::int64_t> capacity;
};

// `location` must hold `facility`. A location is fixed at most once; several may name the same
// facility, and then at least one is violated.
struct FixedAssignment {
    int location = 0;
    int facility = 0;
};

// `facility` must not be at `location`. A repeated row counts once.
struct ForbiddenAssignment {
    int facility = 0;
    int location = 0;
};

// The problem and its solution.
struct QuadraticAssignmentProblem {
    std::vector<Facility> facilities;
    std::vector<Location> locations;
    // n x n, by facility.
    std::vector<std::vector<std::int64_t>> flows;
    // n x n, by location.
    std::vector<std::vector<std::int64_t>> distances;
    // n x n, facility by location; nullopt = no direct cost.
    std::optional<std::vector<std::vector<std::int64_t>>> assignmentCosts;
    std::vector<FixedAssignment> fixedAssignments;
    std::vector<ForbiddenAssignment> forbiddenAssignments;

    // No weights here: the defaults are the components' kDefaultWeight, and a caller changes them
    // in the constraint assembly.

    // Start the next solve from the current assignment, which must be a full bijection. Without it
    // facility i starts at location i. Every solve resets it to false.
    bool warmStart = false;

    // The last computed score, nullopt before the first one. Later writes do not reset it.
    std::optional<Score> score;

    // Caches built by ScoreCalculator::prepare(). Set `prepared` to false after any write to a fact
    // (the Python setters do).
    bool prepared = false;
    int n = 0;
    std::vector<std::int64_t> flow;      // f * n + g
    std::vector<std::int64_t> distance;  // l * n + m
    std::vector<std::int64_t> direct;    // f * n + l (all 0 without a matrix)
    std::vector<std::int64_t> demandOf;  // per facility (0 when not listed)
    std::vector<char> hasCapacity;       // per location
    std::vector<std::int64_t> capacityOf;
    std::vector<int> fixedFacilityOf;                // per location, -1 = not fixed
    std::vector<std::vector<int>> fixedLocationsOf;  // per facility
    std::vector<char> forbidden;                     // f * n + l, deduplicated
    // The locations each side constraint evaluates (scoped_units()).
    std::vector<int> fixedLocations;
    std::vector<int> forbiddenLocations;
    std::vector<int> capacitatedLocations;

    int size() const { return static_cast<int>(facilities.size()); }
    int facilityCount() const { return static_cast<int>(facilities.size()); }
    int locationCount() const { return static_cast<int>(locations.size()); }

    // Reads of the caches: prepare() must have run.
    std::int64_t flowOf(int a, int b) const { return flow[static_cast<std::size_t>(a) * n + b]; }
    std::int64_t distanceOf(int i, int j) const {
        return distance[static_cast<std::size_t>(i) * n + j];
    }
    std::int64_t directCostOf(int f, int l) const {
        return direct[static_cast<std::size_t>(f) * n + l];
    }
    bool isForbidden(int f, int l) const {
        return forbidden[static_cast<std::size_t>(f) * n + l] != 0;
    }

    // Per location, the index of its facility (-1 = empty). With two facilities on one location,
    // which only a direct write can cause, the lower index.
    std::vector<int> assignment() const {
        std::vector<int> out(locations.size(), -1);
        for (int f = facilityCount() - 1; f >= 0; --f) {
            const int l = facilities[f].location;
            if (l >= 0 && l < locationCount()) out[l] = f;
        }
        return out;
    }

    // Every facility has a location of its own.
    bool isBijection() const {
        if (facilities.size() != locations.size()) return false;
        std::vector<char> used(locations.size(), 0);
        for (const Facility& facility : facilities) {
            const int l = facility.location;
            if (l < 0 || l >= locationCount() || used[l]) return false;
            used[l] = 1;
        }
        return true;
    }

    // The raw totals. They work before prepare(); unassigned facilities add nothing.

    // Sum over assigned facilities a, b of flows[a][b] * distances[loc a][loc b], a == b included.
    std::int64_t flowDistanceCost() const {
        std::int64_t total = 0;
        for (int a = 0; a < facilityCount(); ++a) {
            const int la = facilities[a].location;
            if (la < 0) continue;
            for (int b = 0; b < facilityCount(); ++b) {
                const int lb = facilities[b].location;
                if (lb >= 0) total += flows[a][b] * distances[la][lb];
            }
        }
        return total;
    }

    // Sum over assigned facilities f of assignmentCosts[f][loc f]; 0 without a matrix.
    std::int64_t assignmentCost() const {
        if (!assignmentCosts) return 0;
        std::int64_t total = 0;
        for (int f = 0; f < facilityCount(); ++f) {
            const int l = facilities[f].location;
            if (l >= 0) total += (*assignmentCosts)[f][l];
        }
        return total;
    }

    std::int64_t totalCost() const { return flowDistanceCost() + assignmentCost(); }
};

}  // namespace qap

// Entities are the facilities, the variable is Facility::location, the values are the locations. A
// unit of a DecomposedObjective is a location and its members are the facilities there, exactly one
// in a bijection.
template <>
struct optimaru::SolutionTraits<qap::QuadraticAssignmentProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const qap::QuadraticAssignmentProblem& problem) {
        return problem.facilityCount();
    }
    static int value_count(const qap::QuadraticAssignmentProblem& problem) {
        return problem.locationCount();
    }
    static int value_of(const qap::QuadraticAssignmentProblem& problem, int facilityIndex) {
        return problem.facilities[facilityIndex].location;
    }
    static void assign(qap::QuadraticAssignmentProblem& problem, int facilityIndex,
                       int locationIndex) {
        problem.facilities[facilityIndex].location = locationIndex;
    }
};

#endif  // QAP_DOMAIN_HPP
