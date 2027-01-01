// Instances and checks shared by the C++ tests.
#ifndef BA_TEST_FIXTURES_HPP
#define BA_TEST_FIXTURES_HPP

#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "ba/model/domain.hpp"
#include "optimaru/testing/check.hpp"

namespace ba_test {

using namespace ba;

using optimaru::testing::check;
using optimaru::testing::failures;

// One department with the specialty "default" at priority 1, so the specialty constraints cost 0
// unless a test sets one.
inline BedPlan makeBase() {
    BedPlan plan;
    Department department;
    department.id = "d0";
    department.name = "Dept";
    department.specialtyToPriority = {{"default", 1}};
    plan.departments.push_back(department);
    return plan;
}

inline int addRoom(BedPlan& plan, GenderLimitation genderLimitation = GenderLimitation::ANY_GENDER,
                   int capacity = 1, std::vector<std::string> equipment = {}, int department = 0) {
    Room room;
    room.id = "r" + std::to_string(plan.rooms.size());
    room.name = room.id;
    room.department = department;
    room.capacity = capacity;
    room.genderLimitation = genderLimitation;
    room.equipment = std::move(equipment);
    plan.rooms.push_back(room);
    return static_cast<int>(plan.rooms.size()) - 1;
}

inline int addBed(BedPlan& plan, int roomIndex) {
    Bed bed;
    bed.id = "b" + std::to_string(plan.beds.size());
    bed.room = roomIndex;
    bed.indexInRoom = 0;
    plan.beds.push_back(bed);
    return static_cast<int>(plan.beds.size()) - 1;
}

// Days 0..5 are a 6-night stay (nightCount 6).
inline int addStay(BedPlan& plan, int arrivalDay, int departureDay, Gender gender = Gender::MALE,
                   int bedValue = -1, const std::string& specialty = "default") {
    Stay stay;
    stay.id = "s" + std::to_string(plan.stays.size());
    stay.patientName = stay.id;
    stay.patientGender = gender;
    stay.patientAge = 30;
    stay.arrivalDay = arrivalDay;
    stay.departureDay = departureDay;
    stay.specialty = specialty;
    stay.bed = bedValue;
    plan.stays.push_back(stay);
    return static_cast<int>(plan.stays.size()) - 1;
}

// Two departments with age limits, six rooms with every gender limitation, mixed equipment.
inline BedPlan buildRandomInstance(int stayCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    BedPlan plan;

    Department young;
    young.id = "d0";
    young.name = "Underage";
    young.maximumAge = 20;
    young.specialtyToPriority = {{"spec1", 1}, {"spec2", 2}};
    plan.departments.push_back(young);

    Department adult;
    adult.id = "d1";
    adult.name = "Adult";
    adult.minimumAge = 18;
    adult.specialtyToPriority = {{"spec2", 1}};
    plan.departments.push_back(adult);

    const std::vector<std::string> equipmentPool = {"telemetry", "television", "oxygen",
                                                    "nitrogen"};
    const GenderLimitation limitations[] = {
            GenderLimitation::ANY_GENDER,  GenderLimitation::MALE_ONLY,
            GenderLimitation::FEMALE_ONLY, GenderLimitation::SAME_GENDER,
            GenderLimitation::SAME_GENDER, GenderLimitation::SAME_GENDER};
    for (int r = 0; r < 6; ++r) {
        std::vector<std::string> roomEquipment;
        for (const std::string& equipment : equipmentPool) {
            if (rng() % 2 == 0) roomEquipment.push_back(equipment);
        }
        const int capacity = 1 + static_cast<int>(rng() % 3);
        const int room =
                addRoom(plan, limitations[r], capacity, roomEquipment, static_cast<int>(rng() % 2));
        for (int i = 0; i < capacity; ++i) addBed(plan, room);
    }

    const std::vector<std::string> specialties = {"spec1", "spec2", "spec3"};
    for (int s = 0; s < stayCount; ++s) {
        const int arrival = static_cast<int>(rng() % 18);
        const int departure = arrival + static_cast<int>(rng() % 5);
        const int stay =
                addStay(plan, arrival, departure, rng() % 2 == 0 ? Gender::MALE : Gender::FEMALE,
                        -1, specialties[rng() % specialties.size()]);
        plan.stays[stay].patientAge = 1 + static_cast<int>(rng() % 99);
        if (rng() % 2 == 0) {
            plan.stays[stay].patientPreferredMaximumRoomCapacity = 1 + static_cast<int>(rng() % 3);
        }
        for (const std::string& equipment : equipmentPool) {
            if (rng() % 4 == 0) plan.stays[stay].patientRequiredEquipment.push_back(equipment);
            if (rng() % 3 == 0) plan.stays[stay].patientPreferredEquipment.push_back(equipment);
        }
    }
    return plan;
}

}  // namespace ba_test

#endif  // BA_TEST_FIXTURES_HPP
