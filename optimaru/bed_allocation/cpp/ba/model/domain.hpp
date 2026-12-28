#ifndef BA_DOMAIN_HPP
#define BA_DOMAIN_HPP

#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"

namespace ba {

// The score has three levels, the engine's (int64 hard, double soft) two:
//
//   engine.hard = hard
//   engine.soft = medium * kMediumUnit + soft
//
// Medium and soft are integers at the default weights (all constraints count nights). Medium
// dominates while |soft| < 10^9, and the double is exact up to 2^53: |soft| is at most ~228 per
// stay-night, so any plan below ~4.3 million stay-nights is safe.
//
// MediumFoldOf<BedPlan> at the end of this header gives the same unit to the calculator. The weight
// of a medium constraint is in medium units, without the 10^9.
constexpr std::int64_t kMediumUnit = 1000000000LL;  // 10^9
constexpr optimaru::MediumFold kMediumFold =
        optimaru::MediumFold::into_soft(static_cast<double>(kMediumUnit));

using Score = optimaru::HardMediumSoftScore;

// On the medium or soft level of Solver::Config::target_score: compare hard only.
// stop_at_first_feasible passes (0, kNoLevelFloor, kNoLevelFloor).
using optimaru::kNoLevelFloor;

inline optimaru::Score toEngineScore(const Score& s) {
    return optimaru::to_engine_score(kMediumFold, s);
}

// A best-score limit (Solver::Config::target_score) in engine terms.
inline optimaru::Score toEngineScoreLimit(const Score& limit) {
    return optimaru::to_engine_score_limit(kMediumFold, limit);
}

// Inverse of toEngineScore.
inline Score fromEngineScore(const optimaru::Score& e) {
    return optimaru::from_engine_score(kMediumFold, e);
}

enum class Gender { MALE, FEMALE };

enum class GenderLimitation {
    ANY_GENDER,  // mixed
    MALE_ONLY,
    FEMALE_ONLY,
    SAME_GENDER  // dependent on the first occupant
};

// A department. No minimumAge / maximumAge = no limit.
struct Department {
    std::string id;
    std::string name;
    std::map<std::string, int> specialtyToPriority;
    std::optional<int> minimumAge;
    std::optional<int> maximumAge;
};

struct Room {
    std::string id;
    std::string name;
    int department = 0;  // index into BedPlan::departments
    int capacity = 0;
    GenderLimitation genderLimitation = GenderLimitation::ANY_GENDER;
    std::vector<std::string> equipment;
};

struct Bed {
    std::string id;
    int room = 0;  // index into BedPlan::rooms
    int indexInRoom = 0;
};

// A patient stay. `bed` is the decision variable:
//
//   -1                unassigned: costs nothing, the construction places it
//   [0, bedCount)     index into BedPlan::beds
//   bedCount          "no bed": left without one, unassignedStaysCost per night
//
// "No bed" is an ordinary value to the engine, so the search can move a stay there when every bed
// is a hard conflict.
//
// Days are integer indices; nightCount is departureDay - arrivalDay + 1.
struct Stay {
    std::string id;
    std::string patientName;
    Gender patientGender = Gender::MALE;
    int patientAge = 0;
    std::optional<int> patientPreferredMaximumRoomCapacity;
    std::vector<std::string> patientRequiredEquipment;
    std::vector<std::string> patientPreferredEquipment;
    int arrivalDay = 0;
    int departureDay = 0;
    std::string specialty;

    int bed = -1;  // decision variable (see the encoding above)

    // Set by ScoreCalculator::prepare: equipment names as ids, and the priority of `specialty` per
    // department.
    std::vector<int> requiredEquipmentIds;
    std::vector<int> preferredEquipmentIds;
    std::vector<int> specialtyPriorityByDept;  // -1 == specialty not offered

    int nightCount() const { return departureDay - arrivalDay + 1; }

    // The nights both stays are in house.
    int sameNightCount(const Stay& other) const {
        const int maxArrival = arrivalDay > other.arrivalDay ? arrivalDay : other.arrivalDay;
        const int minDeparture =
                departureDay < other.departureDay ? departureDay : other.departureDay;
        const int nights = minDeparture - maxArrival + 1;
        return nights > 0 ? nights : 0;
    }
};

struct BedPlan {
    std::vector<Department> departments;
    std::vector<Room> rooms;
    std::vector<Bed> beds;
    std::vector<Stay> stays;

    Score score;

    // Set by ScoreCalculator::prepare, which then does nothing on a second call.
    bool prepared = false;

    // Set by ScoreCalculator::prepare.
    int equipmentTypeCount = 0;
    // roomEquipmentFlat[room * equipmentTypeCount + equipmentId] != 0: the room has that equipment.
    std::vector<char> roomEquipmentFlat;

    int bedCount() const { return static_cast<int>(beds.size()); }
    // The value of a stay left without a bed.
    int noBedValue() const { return bedCount(); }

    bool roomHasEquipment(int roomIndex, int equipmentId) const {
        return roomEquipmentFlat[static_cast<std::size_t>(roomIndex) * equipmentTypeCount +
                                 equipmentId] != 0;
    }
};

}  // namespace ba

// Entities are stays, the variable is Stay::bed, the values are the beds and "no bed".
template <>
struct optimaru::SolutionTraits<ba::BedPlan> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const ba::BedPlan& p) { return static_cast<int>(p.stays.size()); }
    static int value_count(const ba::BedPlan& p) { return p.bedCount() + 1; }
    static int unassigned_value(const ba::BedPlan& p) { return p.noBedValue(); }
    static int value_of(const ba::BedPlan& p, int stayIndex) { return p.stays[stayIndex].bed; }
    static void assign(ba::BedPlan& p, int stayIndex, int bed) { p.stays[stayIndex].bed = bed; }
};

// The decomposed calculator folds the medium level with the domain's kMediumFold.
template <>
struct optimaru::MediumFoldOf<ba::BedPlan> {
    static constexpr optimaru::MediumFold value = ba::kMediumFold;
};

#endif  // BA_DOMAIN_HPP
