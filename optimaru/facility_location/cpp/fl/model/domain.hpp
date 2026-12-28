#ifndef FL_DOMAIN_HPP
#define FL_DOMAIN_HPP

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace fl {

// The engine's own score, without a medium level. Both levels are integers; soft is a double, exact
// for these magnitudes (< 2^53).
using Score = optimaru::Score;

// Latitude and longitude in degrees.
struct Location {
    // One degree, taken as 111 km for both axes.
    static constexpr double kMetersPerDegree = 111000.0;

    double latitude = 0.0;
    double longitude = 0.0;

    // 2^53 m: above it a double does not hold every integer.
    static constexpr double kMaxMeters = 9007199254740992.0;

    // Meters: the Euclidean distance in degrees x kMetersPerDegree, rounded up. Throws
    // std::invalid_argument for a coordinate that is not a number or a distance above 2^53 m.
    std::int64_t distanceTo(const Location& other) const {
        const double latitudeDiff = other.latitude - latitude;
        const double longitudeDiff = other.longitude - longitude;
        const double meters =
                std::ceil(std::sqrt(latitudeDiff * latitudeDiff + longitudeDiff * longitudeDiff) *
                          kMetersPerDegree);
        if (!(meters <= kMaxMeters)) {  // also true for NaN
            throw std::invalid_argument(
                    "a location's latitude and longitude must be finite numbers no more than "
                    "2^53 m apart");
        }
        return static_cast<std::int64_t>(meters);
    }
};

// A candidate site.
struct Facility {
    std::string id;
    Location location;
    std::int64_t setupCost = 0;
    std::int64_t capacity = 0;
};

// A consumer. `facility` is the decision variable: an index into
// FacilityLocationProblem::facilities, -1 = unassigned.
struct Consumer {
    std::string id;
    Location location;
    std::int64_t demand = 0;
    // What one meter of this consumer's distance costs, for example a volume or trips per period.
    // Finite, >= 0.
    double distanceWeight = 1.0;

    int facility = -1;  // decision variable; -1 == unassigned

    bool isAssigned() const { return facility >= 0; }
};

struct FacilityLocationProblem {
    std::vector<Facility> facilities;
    std::vector<Consumer> consumers;

    // The bounding box. No constraint reads it.
    Location southWestCorner{-90.0, -180.0};
    Location northEastCorner{90.0, 180.0};

    // Consumer-to-facility meters (distances[consumer][facility]), such as road distances. Empty =
    // Location::distanceTo. Otherwise consumerCount() x facilityCount() values in 0..kMaxExactCost.
    // After changing it, the consumers or the facilities, set `prepared = false` (the Python entry
    // points do), or the old matrices stay in use.
    std::vector<std::vector<std::int64_t>> distances;

    // No weights here: the defaults are the components' kDefaultWeight, and a caller changes them
    // in the constraint assembly.

    Score score;

    // Set by ScoreCalculator::prepare(), which builds the matrices below only while it is false.
    bool prepared = false;

    // Meters, as consumerIndex * facilityCount() + facilityIndex.
    std::vector<std::int64_t> distanceMeters;
    // Same layout: llround(meters x distanceWeight), what distance_from_facility_cost sums.
    // Integers, so that the incremental and the full score add up exactly.
    std::vector<std::int64_t> weightedDistance;

    int facilityCount() const { return static_cast<int>(facilities.size()); }
    int consumerCount() const { return static_cast<int>(consumers.size()); }

    std::int64_t distanceOf(int consumerIndex, int facilityIndex) const {
        return distanceMeters[static_cast<std::size_t>(consumerIndex) * facilityCount() +
                              facilityIndex];
    }

    std::int64_t weightedDistanceOf(int consumerIndex, int facilityIndex) const {
        return weightedDistance[static_cast<std::size_t>(consumerIndex) * facilityCount() +
                                facilityIndex];
    }

    // 2^53, up to which a double holds every integer. The bound of a given distance, of a weighted
    // one and of the sum of every consumer's farthest weighted distance.
    static constexpr std::int64_t kMaxExactCost = std::int64_t{1} << 53;

    // Throws std::invalid_argument unless `distances` is empty or has the right shape with values
    // in 0..kMaxExactCost.
    void checkDistances() const {
        if (distances.empty()) return;
        if (distances.size() != consumers.size()) {
            throw std::invalid_argument("distances has " + std::to_string(distances.size()) +
                                        " rows; it needs one per consumer (" +
                                        std::to_string(consumers.size()) + ")");
        }
        for (std::size_t c = 0; c < distances.size(); ++c) {
            const auto& row = distances[c];
            if (row.size() != facilities.size()) {
                throw std::invalid_argument("distances row " + std::to_string(c) + " has " +
                                            std::to_string(row.size()) +
                                            " values; it needs one per facility (" +
                                            std::to_string(facilities.size()) + ")");
            }
            for (std::int64_t meters : row) {
                if (meters < 0 || meters > kMaxExactCost) {
                    throw std::invalid_argument("distances row " + std::to_string(c) +
                                                " has a distance outside 0..2^53 m");
                }
            }
        }
    }

    // Throws std::invalid_argument naming the consumer unless every Consumer::facility is -1 or an
    // index into `facilities`.
    void checkAssignment() const {
        const int count = facilityCount();
        for (const Consumer& consumer : consumers) {
            if (consumer.facility < -1 || consumer.facility >= count) {
                throw std::invalid_argument("consumer " + consumer.id + ": facility " +
                                            std::to_string(consumer.facility) +
                                            " is out of range -1.." + std::to_string(count - 1));
            }
        }
    }

    // Meters from a consumer to a facility, read from the inputs, so it works before prepare(). The
    // caller has run checkDistances().
    std::int64_t metersBetween(int consumerIndex, int facilityIndex) const {
        if (!distances.empty()) {
            return distances[static_cast<std::size_t>(consumerIndex)]
                            [static_cast<std::size_t>(facilityIndex)];
        }
        return facilities[facilityIndex].location.distanceTo(consumers[consumerIndex].location);
    }

    // Setup cost of the facilities in use.
    std::int64_t totalCost() const {
        checkAssignment();
        std::vector<char> used(facilities.size(), 0);
        for (const Consumer& consumer : consumers) {
            if (consumer.isAssigned()) used[consumer.facility] = 1;
        }
        std::int64_t cost = 0;
        for (std::size_t f = 0; f < facilities.size(); ++f) {
            if (used[f]) cost += facilities[f].setupCost;
        }
        return cost;
    }

    // Setup cost of every facility.
    std::int64_t potentialCost() const {
        std::int64_t cost = 0;
        for (const Facility& facility : facilities) cost += facility.setupCost;
        return cost;
    }

    // Total consumer-to-facility meters, without distanceWeight.
    std::int64_t totalDistanceMeters() const {
        checkDistances();
        checkAssignment();
        std::int64_t distance = 0;
        for (int c = 0; c < consumerCount(); ++c) {
            if (consumers[c].isAssigned()) distance += metersBetween(c, consumers[c].facility);
        }
        return distance;
    }

    int usedFacilityCount() const {
        checkAssignment();
        std::vector<char> used(facilities.size(), 0);
        for (const Consumer& consumer : consumers) {
            if (consumer.isAssigned()) used[consumer.facility] = 1;
        }
        int count = 0;
        for (char u : used) count += u;
        return count;
    }
};

}  // namespace fl

// Entities are consumers, the variable is Consumer::facility, the values are the facilities.
template <>
struct optimaru::SolutionTraits<fl::FacilityLocationProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const fl::FacilityLocationProblem& problem) {
        return problem.consumerCount();
    }
    static int value_count(const fl::FacilityLocationProblem& problem) {
        return problem.facilityCount();
    }
    static int value_of(const fl::FacilityLocationProblem& problem, int consumerIndex) {
        return problem.consumers[consumerIndex].facility;
    }
    static void assign(fl::FacilityLocationProblem& problem, int consumerIndex, int facilityIndex) {
        problem.consumers[consumerIndex].facility = facilityIndex;
    }
};

#endif  // FL_DOMAIN_HPP
