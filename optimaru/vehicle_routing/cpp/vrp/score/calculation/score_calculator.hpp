#ifndef VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "vrp/model/domain.hpp"

namespace vrp {

// The fields of a plan that follow from its routes. calculateScore() in vrp/solver.hpp scores one.
class ScoreCalculator {
public:
    // Writes the derived fields (Visit::vehicleIndex and arrivalTime, the break fields) from the
    // routes. Call it after changing a route.
    static void updateShadowVariables(VehicleRoutePlan& plan);
};

}  // namespace vrp

#endif  // VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
