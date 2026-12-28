#ifndef FCS_SCORE_CONSTRAINT_TRANSFER_BETWEEN_TWO_FLIGHTS_COST_HPP
#define FCS_SCORE_CONSTRAINT_TRANSFER_BETWEEN_TWO_FLIGHTS_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Flights that land at another airport than the employee's next departure. Per employee: the number
// of such consecutive pairs. "Next" is by departure time: an assignment that shares its departure
// time starts no pair, while every tied later one counts.
struct TransferBetweenTwoFlightsCost final : ItineraryConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TransferBetweenTwoFlightsCost(double weight = kDefaultWeight)
        : ItineraryConstraint("transferBetweenTwoFlightsCost", weight, kDefaultLevel,
                              &ItineraryStats::transferMismatches) {}
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_TRANSFER_BETWEEN_TWO_FLIGHTS_COST_HPP
