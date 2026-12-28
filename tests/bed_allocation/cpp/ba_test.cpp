// Unit tests of the bed allocation solver.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "ba/model/domain.hpp"
#include "ba/constraints.hpp"
#include "ba/score/calculation/score_calculator.hpp"
#include "ba/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace ba;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkScore(const std::string& label, const Score& actual, long expectedHard,
                long expectedMedium, long expectedSoft) {
    const bool ok = (actual.hard == expectedHard && actual.medium == expectedMedium &&
                     actual.soft == expectedSoft);
    std::printf("  [%s] %-44s got=%s expected=%ldhard/%ldmedium/%ldsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedMedium, expectedSoft);
    if (!ok) ++failures;
}

// One department with the specialty "default" at priority 1, so the specialty constraints cost 0
// unless a test sets one.
BedPlan makeBase() {
    BedPlan plan;
    Department department;
    department.id = "d0";
    department.name = "Dept";
    department.specialtyToPriority = {{"default", 1}};
    plan.departments.push_back(department);
    return plan;
}

int addRoom(BedPlan& plan, GenderLimitation genderLimitation = GenderLimitation::ANY_GENDER,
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

int addBed(BedPlan& plan, int roomIndex) {
    Bed bed;
    bed.id = "b" + std::to_string(plan.beds.size());
    bed.room = roomIndex;
    bed.indexInRoom = 0;
    plan.beds.push_back(bed);
    return static_cast<int>(plan.beds.size()) - 1;
}

// Days 0..5 are a 6-night stay (nightCount 6).
int addStay(BedPlan& plan, int arrivalDay, int departureDay, Gender gender = Gender::MALE,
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

// Each constraint alone, by hand: 6 nights (or the shared nights) x the weight.
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint in isolation ==\n");

    // femaleInMaleRoomCost: 50 * 6.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::MALE_ONLY));
        addStay(plan, 0, 5, Gender::FEMALE, bed);
        checkScore("femaleInMaleRoomCost", ScoreCalculator::score(plan), -300, 0, 0);
    }
    // maleInFemaleRoomCost: 50 * 6.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::FEMALE_ONLY));
        addStay(plan, 0, 5, Gender::MALE, bed);
        checkScore("maleInFemaleRoomCost", ScoreCalculator::score(plan), -300, 0, 0);
    }
    // The matching gender costs nothing.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::FEMALE_ONLY));
        addStay(plan, 0, 5, Gender::FEMALE, bed);
        checkScore("female in FEMALE_ONLY ok", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // bedConflictCost, full overlap: 1000 * 6.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan));
        addStay(plan, 0, 5, Gender::MALE, bed);
        addStay(plan, 0, 5, Gender::MALE, bed);
        checkScore("bedConflictCost full overlap", ScoreCalculator::score(plan), -6000, 0, 0);
    }
    // Partial overlap, [0,5] and [3,9]: 3 shared nights.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan));
        addStay(plan, 0, 5, Gender::MALE, bed);
        addStay(plan, 3, 9, Gender::MALE, bed);
        checkScore("bedConflictCost partial overlap", ScoreCalculator::score(plan), -3000, 0, 0);
    }
    // One after the other in one bed: no cost.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan));
        addStay(plan, 0, 2, Gender::MALE, bed);
        addStay(plan, 4, 6, Gender::MALE, bed);
        checkScore("bedConflictCost disjoint", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // mixedGenderRoomCost: 1000 * 6.
    {
        BedPlan plan = makeBase();
        const int room = addRoom(plan, GenderLimitation::SAME_GENDER, /*capacity*/ 2);
        addStay(plan, 0, 5, Gender::FEMALE, addBed(plan, room));
        addStay(plan, 0, 5, Gender::MALE, addBed(plan, room));
        checkScore("mixedGenderRoomCost", ScoreCalculator::score(plan), -6000, 0, 0);
    }
    // One gender in a SAME_GENDER room: no cost.
    {
        BedPlan plan = makeBase();
        const int room = addRoom(plan, GenderLimitation::SAME_GENDER, /*capacity*/ 2);
        addStay(plan, 0, 5, Gender::MALE, addBed(plan, room));
        addStay(plan, 0, 5, Gender::MALE, addBed(plan, room));
        checkScore("same gender in SAME_GENDER room ok", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // Both genders in an ANY_GENDER room: no cost.
    {
        BedPlan plan = makeBase();
        const int room = addRoom(plan, GenderLimitation::ANY_GENDER, /*capacity*/ 2);
        addStay(plan, 0, 5, Gender::FEMALE, addBed(plan, room));
        addStay(plan, 0, 5, Gender::MALE, addBed(plan, room));
        checkScore("mixed genders in ANY_GENDER room ok", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // departmentMinAgeCost: 100 * 6.
    {
        BedPlan plan = makeBase();
        plan.departments[0].minimumAge = 18;
        const int bed = addBed(plan, addRoom(plan));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientAge = 5;
        checkScore("departmentMinAgeCost", ScoreCalculator::score(plan), -600, 0, 0);
    }
    // departmentMaxAgeCost: 100 * 6.
    {
        BedPlan plan = makeBase();
        plan.departments[0].maximumAge = 18;
        const int bed = addBed(plan, addRoom(plan));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientAge = 42;
        checkScore("departmentMaxAgeCost", ScoreCalculator::score(plan), -600, 0, 0);
    }
    // requiredPatientEquipmentCost: the room lacks "television" and has "telemetry": 50 * 6 * 1
    // present.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, 1, {"telemetry"}));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientRequiredEquipment = {"television", "telemetry"};
        checkScore("requiredPatientEquipmentCost partial", ScoreCalculator::score(plan), -300, 0,
                   0);
    }
    // None of the required equipment: 0 items present, so no cost.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientRequiredEquipment = {"television"};
        checkScore("requiredPatientEquipmentCost none present", ScoreCalculator::score(plan), 0, 0,
                   0);
    }
    // All of the required equipment: no cost.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(
                plan, addRoom(plan, GenderLimitation::ANY_GENDER, 1, {"telemetry", "television"}));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientRequiredEquipment = {"television"};
        checkScore("requiredPatientEquipmentCost all present", ScoreCalculator::score(plan), 0, 0,
                   0);
    }
    // unassignedStaysCost, on "no bed".
    {
        BedPlan plan = makeBase();
        addBed(plan, addRoom(plan));
        addStay(plan, 0, 5, Gender::MALE, /*bed*/ 1);  // noBedValue() == 1
        checkScore("unassignedStaysCost (no bed)", ScoreCalculator::score(plan), 0, -6, 0);
    }
    // An unassigned stay (bed == -1) costs nothing.
    {
        BedPlan plan = makeBase();
        addBed(plan, addRoom(plan));
        addStay(plan, 0, 5, Gender::MALE, -1);
        checkScore("uninitialized contributes nothing", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // preferredMaxRoomCapacityCost: 8 * 6.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, /*capacity*/ 6));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientPreferredMaximumRoomCapacity = 3;
        checkScore("preferredMaxRoomCapacityCost", ScoreCalculator::score(plan), 0, 0, -48);
    }
    // A room within the preferred capacity: no cost.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, /*capacity*/ 3));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientPreferredMaximumRoomCapacity = 3;
        checkScore("preferredMaxRoomCapacityCost within", ScoreCalculator::score(plan), 0, 0, 0);
    }
    // departmentSpecialtyCost: 10 * 6 for the stay with spec2; the department offers only spec1.
    {
        BedPlan plan = makeBase();
        plan.departments[0].specialtyToPriority = {{"spec1", 1}};
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, 2));
        addStay(plan, 0, 5, Gender::MALE, bed, "spec1");
        const int bed2 = addBed(plan, plan.beds[bed].room);
        addStay(plan, 0, 5, Gender::MALE, bed2, "spec2");
        checkScore("departmentSpecialtyCost", ScoreCalculator::score(plan), 0, 0, -60);
    }
    // A stay without a specialty: neither specialty cost charges it, in the full recompute and
    // incrementally.
    {
        BedPlan plan = makeBase();
        plan.departments[0].specialtyToPriority = {{"spec1", 2}};
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, 2));
        addStay(plan, 0, 5, Gender::MALE, bed, "");
        checkScore("departmentSpecialtyCost: no specialty (zero)", ScoreCalculator::score(plan), 0,
                   0, 0);
        DecomposedCalculator calc;
        addDefaultConstraints(calc);
        ScoreCalculator::prepare(plan);
        optimaru::Editor<BedPlan> editor(plan, calc);
        const optimaru::Score incremental = editor.score();
        check(incremental.hard == 0 && incremental.soft == 0.0,
              "departmentSpecialtyCost: no specialty, incremental (zero)");
    }
    // departmentSpecialtyPriorityCost: 10 * (2 - 1) * 6 at priority 2, nothing at priority 1.
    {
        BedPlan plan = makeBase();
        plan.departments[0].specialtyToPriority = {{"spec1", 2}, {"spec2", 1}};
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, 2));
        addStay(plan, 0, 5, Gender::MALE, bed, "spec1");
        const int bed2 = addBed(plan, plan.beds[bed].room);
        addStay(plan, 0, 5, Gender::MALE, bed2, "spec2");
        checkScore("departmentSpecialtyPriorityCost", ScoreCalculator::score(plan), 0, 0, -60);
    }
    // preferredPatientEquipmentCost: 50 * 6 * 1 missing.
    {
        BedPlan plan = makeBase();
        const int bed = addBed(plan, addRoom(plan, GenderLimitation::ANY_GENDER, 1, {"telemetry"}));
        const int stay = addStay(plan, 0, 5, Gender::MALE, bed);
        plan.stays[stay].patientPreferredEquipment = {"television", "telemetry"};
        checkScore("preferredPatientEquipmentCost", ScoreCalculator::score(plan), 0, 0, -300);
    }
    std::printf("\n");
}

// A random instance for the incremental check and the solves.
BedPlan buildRandomInstance(int stayCount, std::uint64_t seed) {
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

// Random change and swap moves through the engine's Editor, to -1 and "no bed" too: incremental ==
// full recompute.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    BedPlan plan = buildRandomInstance(/*stayCount*/ 30, /*seed*/ 7);

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    ScoreCalculator::prepare(plan);
    optimaru::Editor<BedPlan> editor(plan, calc);
    BedPlan shadow = plan;

    std::mt19937_64 rng(123);
    const int stayCount = static_cast<int>(plan.stays.size());
    const int value_count = plan.bedCount() + 1;  // beds + "no bed" sentinel
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change move; 10% go back to unassigned (-1), the construction's starting state.
            const int stay = static_cast<int>(rng() % stayCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(stay, value);
        } else {
            const int a = static_cast<int>(rng() % stayCount);
            const int b = static_cast<int>(rng() % stayCount);
            const int va = plan.stays[a].bed;
            const int vb = plan.stays[b].bed;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        // A full recompute on the same beds.
        for (int i = 0; i < stayCount; ++i) shadow.stays[i].bed = plan.stays[i].bed;
        const optimaru::Score full = ScoreCalculator::calculateEngineScore(shadow);
        const optimaru::Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");

    // The three levels survive the round trip through the engine's score.
    const Score decoded = fromEngineScore(ScoreCalculator::calculateEngineScore(plan));
    ScoreCalculator::score(plan);
    check(decoded == plan.score, "fromEngineScore(toEngineScore(s)) == s");
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    BedPlan plan = buildRandomInstance(/*stayCount*/ 20, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ScoreChecks::Full covers ruin and recreate too.
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    bool corrupted = false;
    Score finalScore{};
    try {
        Solver solver(config);
        solver.solve(plan);
        finalScore = plan.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(plan);
        check(finalScore == recomputed, "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// "No bed" guarantees that hard 0 can be reached. No stay is left at -1.
void verifyFeasibleSolve() {
    std::printf("== (d) Plain solve reaches hard 0 ==\n");
    BedPlan plan = buildRandomInstance(/*stayCount*/ 24, /*seed*/ 21);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 5;
    Solver solver(config);
    solver.solve(plan);

    check(plan.score.hard == 0, "small instance reaches 0hard");
    bool allInitialized = true;
    for (const Stay& stay : plan.stays) {
        if (stay.bed < 0 || stay.bed > plan.bedCount()) allInitialized = false;
    }
    check(allInitialized, "every stay holds a bed or the \"no bed\" sentinel");
    std::printf("\n");
}

// Every start solves its own copy with its own calculator; the winner's score still equals a full
// recompute.
void verifyParallelSolve() {
    std::printf("== (e) Parallel multi-start solve ==\n");
    BedPlan plan = buildRandomInstance(/*stayCount*/ 24, /*seed*/ 31);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.seed = 5;
    config.parallel_solver_count = 4;
    Solver solver(config);
    solver.solve(plan);

    BedPlan recomputed = plan;
    check(ScoreCalculator::score(recomputed) == plan.score,
          "4 workers: reported score == full recompute");
    check(plan.score.hard == 0, "4 workers: reaches 0hard");
    bool allInitialized = true;
    for (const Stay& stay : plan.stays) {
        if (stay.bed < 0 || stay.bed > plan.bedCount()) allInitialized = false;
    }
    check(allInitialized, "4 workers: every stay initialized");
    std::printf("\n");
}

// Stays with departureDay < arrivalDay have no nights: the occupancy counters skip them, as
// Stay::sameNightCount returns 0 for them.
void verifyEmptyNightStays() {
    std::printf("== (f) Stays without a night ==\n");
    BedPlan plan = makeBase();
    const int room = addRoom(plan, GenderLimitation::SAME_GENDER, 2);
    const int bed = addBed(plan, room);
    addBed(plan, room);
    // Two stays without nights and a normal one in the same bed.
    addStay(plan, 5, 4, Gender::MALE, bed);
    addStay(plan, 5, 4, Gender::FEMALE, bed);
    addStay(plan, 0, 9, Gender::MALE, bed);

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    ScoreCalculator::prepare(plan);
    optimaru::Editor<BedPlan> editor(plan, calc);
    BedPlan shadow = plan;
    check(ScoreCalculator::calculateEngineScore(shadow).hard == editor.score().hard,
          "zero-night stays: incremental == full recompute");

    editor.assign(0, plan.noBedValue());
    editor.assign(1, bed + 1);
    for (std::size_t i = 0; i < plan.stays.size(); ++i) shadow.stays[i].bed = plan.stays[i].bed;
    const optimaru::Score full = ScoreCalculator::calculateEngineScore(shadow);
    const optimaru::Score incremental = editor.score();
    check(full.hard == incremental.hard && std::fabs(full.soft - incremental.soft) < 1e-9,
          "zero-night stays: incremental == full after moves");
    std::printf("\n");
}

// stop_at_first_feasible's limit (0, INT64_MIN, INT64_MIN) compares hard only: no soft score,
// however low, misses the stop.
void verifyStopAtFirstFeasibleLimit() {
    std::printf("== stop_at_first_feasible's limit is hard-only ==\n");
    const optimaru::Score limit = toEngineScoreLimit(Score{0, kNoLevelFloor, kNoLevelFloor});
    check(limit.hard == 0 && std::isinf(limit.soft) && limit.soft < 0.0,
          "(0, INT64_MIN, INT64_MIN) -> engine limit (0, -inf)");
    check(optimaru::Score{0, -1e30} >= limit && toEngineScore(Score{0, -5, -(1LL << 62)}) >= limit,
          "a feasible score with any soft (-1e30; medium -5, soft -2^62) reaches it");
    check(!(optimaru::Score{-1, 0.0} >= limit), "an infeasible score does not");
    check(toEngineScoreLimit(Score{0, kNoLevelFloor, 0}).soft ==
                          -std::numeric_limits<double>::infinity() &&
                  toEngineScoreLimit(Score{0, 0, kNoLevelFloor}).soft ==
                          -std::numeric_limits<double>::infinity(),
          "INT64_MIN on medium or on soft drops the soft-side floor");
    const Score other{-2, -3, -5};
    check(toEngineScoreLimit(other) == toEngineScore(other), "any other limit folds like a score");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyStopAtFirstFeasibleLimit();
    verifyConstraints();
    verifyIncremental();
    verifyFullAssertSolve();
    verifyFeasibleSolve();
    verifyParallelSolve();
    verifyEmptyNightStays();

    if (failures == 0) {
        std::printf("All bed-allocation checks PASSED.\n");
        return 0;
    }
    std::printf("%d bed-allocation check(s) FAILED.\n", failures);
    return 1;
}
