#ifndef BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "ba/model/domain.hpp"

namespace ba {

// The full recompute: calculate_score, the final score of a default solve, and what the tests check
// the default assembly against. An unassigned stay (bed == -1) contributes nothing. At the
// components' default weights, with n = nights of a stay and shared = nights both stays of a pair
// are there:
//
//   hard    bedConflictCost                  -1000 * shared, per pair in one bed
//   hard    femaleInMaleRoomCost             -50 * n, FEMALE in a MALE_ONLY room
//   hard    maleInFemaleRoomCost             -50 * n, MALE in a FEMALE_ONLY room
//   hard    mixedGenderRoomCost              -1000 * shared, per mixed pair in one SAME_GENDER room
//   hard    departmentMinAgeCost             -100 * n, younger than minimumAge
//   hard    departmentMaxAgeCost             -100 * n, older than maximumAge
//   hard    requiredPatientEquipmentCost     -50 * n * (required items the room has), when it
//                                            lacks one
//   medium  unassignedStaysCost              -1 * n, on "no bed"
//   soft    preferredMaxRoomCapacityCost     -8 * n, room larger than preferred
//   soft    departmentSpecialtyCost          -10 * n, specialty not offered
//   soft    departmentSpecialtyPriorityCost  -10 * (priority - 1) * n, when offered
//   soft    preferredPatientEquipmentCost    -50 * n * (preferred items the room lacks)
class ScoreCalculator {
public:
    // The score at the default weights, also stored in plan.score.
    static Score score(BedPlan& plan);

    // The same as the engine's score type.
    static optimaru::Score calculateEngineScore(BedPlan& plan) {
        return toEngineScore(score(plan));
    }

    // Gives the equipment names ids, flattens the room equipment and looks up each stay's specialty
    // priority per department. A second call does nothing (BedPlan::prepared). score() and solve()
    // call it.
    static void prepare(BedPlan& plan);

private:
    // Penalties, as positive numbers, of stay `stayIndex` on `value` (a bed or "no bed"; -1 costs
    // nothing).
    struct SingleImpact {
        std::int64_t hard = 0;
        std::int64_t medium = 0;
        std::int64_t soft = 0;
    };
    static SingleImpact singleStayImpact(const BedPlan& plan, int stayIndex, int value);

    // 1000 * shared nights of two stays in one bed. Defined in the .cpp: the components include
    // this header, so it cannot read their weights.
    static std::int64_t bedConflictPairPenalty(const Stay& a, const Stay& b);

    // 1000 * shared nights of a mixed-gender pair. The caller checks that both are in one
    // SAME_GENDER room.
    static std::int64_t mixedGenderPairPenalty(const Stay& a, const Stay& b);
};

}  // namespace ba

#endif  // BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
