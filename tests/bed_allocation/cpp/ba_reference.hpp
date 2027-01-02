// An independent scorer for the C++ tests.
#ifndef BA_TEST_REFERENCE_HPP
#define BA_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstdint>
#include <vector>

#include "ba/model/domain.hpp"
#include "ba/score/calculation/score_calculator.hpp"
#include "ba/score/constraint/bed_conflict_cost.hpp"
#include "ba/score/constraint/department_max_age_cost.hpp"
#include "ba/score/constraint/department_min_age_cost.hpp"
#include "ba/score/constraint/department_specialty_cost.hpp"
#include "ba/score/constraint/department_specialty_priority_cost.hpp"
#include "ba/score/constraint/female_in_male_room_cost.hpp"
#include "ba/score/constraint/male_in_female_room_cost.hpp"
#include "ba/score/constraint/mixed_gender_room_cost.hpp"
#include "ba/score/constraint/preferred_max_room_capacity_cost.hpp"
#include "ba/score/constraint/preferred_patient_equipment_cost.hpp"
#include "ba/score/constraint/required_patient_equipment_cost.hpp"
#include "ba/score/constraint/unassigned_stays_cost.hpp"

namespace ba::reference {

// Every default constraint, written out without a component's cost(): only the weights are theirs.

// The weights of the components, as integers.
template <typename Component>
constexpr std::int64_t integralWeight() {
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(static_cast<double>(weight) == Component::kDefaultWeight,
                  "the reference assumes integral default weights");
    return weight;
}

inline constexpr std::int64_t kBedConflictWeight = integralWeight<BedConflictCost>();
inline constexpr std::int64_t kFemaleInMaleRoomWeight = integralWeight<FemaleInMaleRoomCost>();
inline constexpr std::int64_t kMaleInFemaleRoomWeight = integralWeight<MaleInFemaleRoomCost>();
inline constexpr std::int64_t kMixedGenderRoomWeight = integralWeight<MixedGenderRoomCost>();
inline constexpr std::int64_t kDepartmentMinAgeWeight = integralWeight<DepartmentMinAgeCost>();
inline constexpr std::int64_t kDepartmentMaxAgeWeight = integralWeight<DepartmentMaxAgeCost>();
inline constexpr std::int64_t kRequiredEquipmentWeight =
        integralWeight<RequiredPatientEquipmentCost>();
inline constexpr std::int64_t kUnassignedStaysWeight = integralWeight<UnassignedStaysCost>();
inline constexpr std::int64_t kPreferredCapacityWeight =
        integralWeight<PreferredMaxRoomCapacityCost>();
inline constexpr std::int64_t kDepartmentSpecialtyWeight =
        integralWeight<DepartmentSpecialtyCost>();
inline constexpr std::int64_t kSpecialtyPriorityWeight =
        integralWeight<DepartmentSpecialtyPriorityCost>();
inline constexpr std::int64_t kPreferredEquipmentWeight =
        integralWeight<PreferredPatientEquipmentCost>();

// Every term is scored on its component's default level.
static_assert(BedConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      FemaleInMaleRoomCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaleInFemaleRoomCost::kDefaultLevel == optimaru::Level::Hard &&
                      MixedGenderRoomCost::kDefaultLevel == optimaru::Level::Hard &&
                      DepartmentMinAgeCost::kDefaultLevel == optimaru::Level::Hard &&
                      DepartmentMaxAgeCost::kDefaultLevel == optimaru::Level::Hard &&
                      RequiredPatientEquipmentCost::kDefaultLevel == optimaru::Level::Hard &&
                      UnassignedStaysCost::kDefaultLevel == optimaru::Level::Medium &&
                      PreferredMaxRoomCapacityCost::kDefaultLevel == optimaru::Level::Soft &&
                      DepartmentSpecialtyCost::kDefaultLevel == optimaru::Level::Soft &&
                      DepartmentSpecialtyPriorityCost::kDefaultLevel == optimaru::Level::Soft &&
                      PreferredPatientEquipmentCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference scores every term on its component's default level");

// Penalties, as positive numbers, of one stay on `value` (a bed or "no bed"; -1 costs nothing).
struct SingleImpact {
    std::int64_t hard = 0;
    std::int64_t medium = 0;
    std::int64_t soft = 0;
};

inline SingleImpact singleStayImpact(const BedPlan& plan, int stayIndex, int value) {
    SingleImpact impact;
    if (value < 0) return impact;  // uninitialized: contributes nothing

    const Stay& stay = plan.stays[stayIndex];
    const std::int64_t nights = stay.departureDay - stay.arrivalDay + 1;

    if (value == plan.noBedValue()) {
        impact.medium += kUnassignedStaysWeight * nights;
        return impact;
    }

    const Room& room = plan.rooms[plan.beds[value].room];
    const Department& department = plan.departments[room.department];

    if (stay.patientGender == Gender::FEMALE &&
        room.genderLimitation == GenderLimitation::MALE_ONLY) {
        impact.hard += kFemaleInMaleRoomWeight * nights;
    }
    if (stay.patientGender == Gender::MALE &&
        room.genderLimitation == GenderLimitation::FEMALE_ONLY) {
        impact.hard += kMaleInFemaleRoomWeight * nights;
    }

    if (department.minimumAge && stay.patientAge < *department.minimumAge)
        impact.hard += kDepartmentMinAgeWeight * nights;
    if (department.maximumAge && stay.patientAge > *department.maximumAge)
        impact.hard += kDepartmentMaxAgeWeight * nights;

    // Counts the required equipment the room has, not what it lacks (see
    // RequiredPatientEquipmentCost).
    const int roomIndex = plan.beds[value].room;
    std::int64_t requiredPresent = 0;
    for (const int equipmentId : stay.requiredEquipmentIds) {
        if (plan.roomHasEquipment(roomIndex, equipmentId)) ++requiredPresent;
    }
    if (requiredPresent < static_cast<std::int64_t>(stay.requiredEquipmentIds.size())) {
        impact.hard += kRequiredEquipmentWeight * nights * requiredPresent;
    }

    if (stay.patientPreferredMaximumRoomCapacity &&
        *stay.patientPreferredMaximumRoomCapacity < room.capacity) {
        impact.soft += kPreferredCapacityWeight * nights;
    }

    const int priority = stay.specialtyPriorityByDept[room.department];
    if (priority < 0)
        impact.soft += kDepartmentSpecialtyWeight * nights;
    else if (priority > 1)
        impact.soft += kSpecialtyPriorityWeight * (priority - 1) * nights;

    std::int64_t preferredMissing = 0;
    for (const int equipmentId : stay.preferredEquipmentIds) {
        if (!plan.roomHasEquipment(roomIndex, equipmentId)) ++preferredMissing;
    }
    impact.soft += kPreferredEquipmentWeight * nights * preferredMissing;

    return impact;
}

// The nights both stays are in house.
inline std::int64_t sharedNights(const Stay& a, const Stay& b) {
    return std::max(
            0, std::min(a.departureDay, b.departureDay) - std::max(a.arrivalDay, b.arrivalDay) + 1);
}

// The score of the plan at the default weights. An unassigned stay (bed == -1) costs nothing.
inline Score score(BedPlan& plan) {
    ScoreCalculator::prepare(plan);

    std::int64_t hard = 0;
    std::int64_t medium = 0;
    std::int64_t soft = 0;

    for (std::size_t s = 0; s < plan.stays.size(); ++s) {
        const SingleImpact impact = singleStayImpact(plan, static_cast<int>(s), plan.stays[s].bed);
        hard += impact.hard;
        medium += impact.medium;
        soft += impact.soft;
    }

    // The pairs, over the stays in real beds.
    std::vector<std::vector<int>> bedStays(plan.beds.size());
    std::vector<std::vector<int>> roomStays(plan.rooms.size());
    for (std::size_t s = 0; s < plan.stays.size(); ++s) {
        const int bed = plan.stays[s].bed;
        if (bed < 0 || bed >= plan.bedCount()) continue;
        bedStays[bed].push_back(static_cast<int>(s));
        roomStays[plan.beds[bed].room].push_back(static_cast<int>(s));
    }
    for (const std::vector<int>& occupants : bedStays) {
        for (std::size_t i = 0; i < occupants.size(); ++i) {
            for (std::size_t j = i + 1; j < occupants.size(); ++j) {
                hard += kBedConflictWeight *
                        sharedNights(plan.stays[occupants[i]], plan.stays[occupants[j]]);
            }
        }
    }
    for (std::size_t r = 0; r < roomStays.size(); ++r) {
        if (plan.rooms[r].genderLimitation != GenderLimitation::SAME_GENDER) continue;
        const std::vector<int>& occupants = roomStays[r];
        for (std::size_t i = 0; i < occupants.size(); ++i) {
            for (std::size_t j = i + 1; j < occupants.size(); ++j) {
                const Stay& a = plan.stays[occupants[i]];
                const Stay& b = plan.stays[occupants[j]];
                if (a.patientGender != b.patientGender)
                    hard += kMixedGenderRoomWeight * sharedNights(a, b);
            }
        }
    }

    return Score{-hard, -medium, -soft};
}

}  // namespace ba::reference

#endif  // BA_TEST_REFERENCE_HPP
