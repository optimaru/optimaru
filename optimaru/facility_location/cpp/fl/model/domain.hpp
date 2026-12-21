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

// ---------------------------------------------------------------------------
// Score
// ---------------------------------------------------------------------------
// The domain scores with the engine's hard/soft Score directly, so there is
// no mapping and no medium level (no
// optimaru::MediumFoldOf specialization; a domain WITH a medium level declares
// its fold next to its Score adapter, see optimaru/score/levels.hpp):
//   hard = -(sum over used facilities of max(0, usedDemand - capacity))
//   soft = -(2 * sum of used facilities' setup cost
//            + 6 * sum of consumer->facility meters x the consumer's
//                  distance_weight, rounded per pair; see weightedDistanceOf)
// The weights are the components' kDefaultWeight (fl/score/constraint/*.hpp); the
// problem carries none. Both levels are integral; the engine
// stores soft in a double, which is exact for these magnitudes (< 2^53).
using Score = optimaru::Score;

// ---------------------------------------------------------------------------
// Location  (problem fact)
// ---------------------------------------------------------------------------
// Latitude and longitude in degrees, distance approximated with 1 degree = 111 km.
struct Location {
    // Approximate metric equivalent of one degree (valid for latitude
    // anywhere and for longitude at the equator): 1 deg = 111 km.
    static constexpr double kMetersPerDegree = 111000.0;

    double latitude = 0.0;
    double longitude = 0.0;

    // Largest distance kept: 2^53 m, where doubles stop holding every integer
    // (FacilityLocationProblem::kMaxExactCost).
    static constexpr double kMaxMeters = 9007199254740992.0;

    // Distance in meters: ceil of the Euclidean degree-distance scaled to
    // meters. Throws std::invalid_argument for a coordinate that is not a
    // number or so large that the distance is above 2^53 m (converting such a
    // value to an integer is undefined).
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

// ---------------------------------------------------------------------------
// Facility  (problem fact)
// ---------------------------------------------------------------------------
// A plain fact: the per-facility aggregates the capacity/setup-cost
// constraints need (used demand, consumer count) live in the score
// calculators, not here.
struct Facility {
    std::string id;
    Location location;
    std::int64_t setupCost = 0;
    std::int64_t capacity = 0;
};

// ---------------------------------------------------------------------------
// Consumer  (entity)
// ---------------------------------------------------------------------------
// `facility` is the single assignment decision variable: the index into
// FacilityLocationProblem::facilities, -1 == unassigned.
struct Consumer {
    std::string id;
    Location location;
    std::int64_t demand = 0;
    // What one meter of this consumer's distance costs in distance_from_facility_cost:
    // 1 counts plain meters; a volume or a number of trips per period makes that cost
    // volume x distance. Non-negative and finite (ScoreCalculator::prepare checks).
    double distanceWeight = 1.0;

    int facility = -1;  // decision variable; -1 == unassigned

    bool isAssigned() const { return facility >= 0; }
};

// ---------------------------------------------------------------------------
// FacilityLocationProblem  (solution)
// ---------------------------------------------------------------------------
struct FacilityLocationProblem {
    std::vector<Facility> facilities;
    std::vector<Consumer> consumers;

    // Bounding box (informational; not used by any constraint).
    Location southWestCorner{-90.0, -180.0};
    Location northEastCorner{90.0, 180.0};

    // Consumer->facility distances in meters, consumer-major
    // (distances[consumer][facility]), e.g. road distances from a routing service.
    // Empty = the Euclidean Location::distanceTo. When given it must be
    // consumerCount() x facilityCount() with values in 0..kMaxExactCost (checkDistances).
    // Changing it, the consumers or the facilities after a score or a solve needs
    // `prepared = false` (the Python setters do that), or the old matrices stay in use.
    std::vector<std::vector<std::int64_t>> distances;

    // No constraint weights here: the defaults are the
    // components' kDefaultWeight (setup 2, distance 6), and a caller
    // re-weights through a constraint assembly instead.

    Score score;

    // Set once by ScoreCalculator::prepare; guards against rebuilding the
    // distance matrix on every score call.
    bool prepared = false;

    // Filled by ScoreCalculator::prepare: consumer->facility meters,
    // flattened as consumerIndex * facilityCount() + facilityIndex.
    std::vector<std::int64_t> distanceMeters;
    // Filled by ScoreCalculator::prepare, same layout: llround(meters x the
    // consumer's distanceWeight), what distance_from_facility_cost sums. Integral so
    // the incremental and the full score add exactly; equal to distanceMeters when
    // every weight is 1.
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

    // Largest magnitude the scores keep exact: a given distance, a weighted cell, and the
    // weighted distances of one consumer at its farthest facility summed over consumers
    // must stay at or below it (2^53, where doubles stop holding every integer).
    static constexpr std::int64_t kMaxExactCost = std::int64_t{1} << 53;

    // Throws std::invalid_argument unless `distances` is empty or consumerCount() x
    // facilityCount() with values in 0..kMaxExactCost. ScoreCalculator::prepare and
    // totalDistanceMeters() call it, so a wrong matrix is refused, never read out of bounds.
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

    // Throws std::invalid_argument naming the consumer unless every Consumer::facility is -1
    // or a position in `facilities`. ScoreCalculator::prepare and the summary getters call it,
    // so a wrong index is refused, never used as one.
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

    // Meters from consumer c to facility f: the given matrix, else the Euclidean distance.
    // Reads the inputs, so it holds before prepare too (the summary getters use it); the
    // caller has run checkDistances().
    std::int64_t metersBetween(int consumerIndex, int facilityIndex) const {
        if (!distances.empty()) {
            return distances[static_cast<std::size_t>(consumerIndex)]
                            [static_cast<std::size_t>(facilityIndex)];
        }
        return facilities[facilityIndex].location.distanceTo(consumers[consumerIndex].location);
    }

    // --- summary getters ---

    // Sum of the setup costs of facilities serving at least one consumer.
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

    // Sum of every facility's setup cost.
    std::int64_t potentialCost() const {
        std::int64_t cost = 0;
        for (const Facility& facility : facilities) cost += facility.setupCost;
        return cost;
    }

    // Total consumer->facility distance in meters (the given `distances` when set),
    // unweighted.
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

// ---------------------------------------------------------------------------
// SolutionTraits specialization: entities are consumers, the decision
// variable is Consumer::facility, the value range is the facility list
// (FacilityLocationProblem::facilities).
// ---------------------------------------------------------------------------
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
