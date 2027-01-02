#include "ba/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "ba/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/utils/value_range.hpp"

namespace ba {

void ScoreCalculator::prepare(BedPlan& plan) {
    if (plan.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(plan.departments, "department");
    optimaru::require_unique_ids(plan.rooms, "room");
    optimaru::require_unique_ids(plan.beds, "bed");
    optimaru::require_unique_ids(plan.stays, "stay");
    // The bed count is a value too: "no bed".
    optimaru::require_values_in_range(plan.stays, &Stay::bed, plan.bedCount() + 1, "stay", "bed");

    // A dense id for every equipment name of the rooms and stays.
    std::map<std::string, int> equipmentIds;
    const auto internEquipment = [&](const std::string& name) {
        const auto [it, inserted] =
                equipmentIds.emplace(name, static_cast<int>(equipmentIds.size()));
        return it->second;
    };
    for (const Room& room : plan.rooms) {
        for (const std::string& equipment : room.equipment) internEquipment(equipment);
    }
    const auto internedUnique = [&](const std::vector<std::string>& names) {
        std::vector<int> ids;
        ids.reserve(names.size());
        for (const std::string& name : names) {
            const int id = internEquipment(name);
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        }
        return ids;
    };
    for (Stay& stay : plan.stays) {
        stay.requiredEquipmentIds = internedUnique(stay.patientRequiredEquipment);
        stay.preferredEquipmentIds = internedUnique(stay.patientPreferredEquipment);
    }
    plan.equipmentTypeCount = static_cast<int>(equipmentIds.size());

    plan.roomEquipmentFlat.assign(plan.rooms.size() * std::max(1, plan.equipmentTypeCount), 0);
    for (std::size_t r = 0; r < plan.rooms.size(); ++r) {
        for (const std::string& equipment : plan.rooms[r].equipment) {
            plan.roomEquipmentFlat[r * plan.equipmentTypeCount + equipmentIds[equipment]] = 1;
        }
    }

    // Each stay's specialty priority per department (-1 = not offered). A stay without a specialty
    // has priority 1 everywhere, so no specialty cost charges it.
    for (Stay& stay : plan.stays) {
        if (stay.specialty.empty()) {
            stay.specialtyPriorityByDept.assign(plan.departments.size(), 1);
            continue;
        }
        stay.specialtyPriorityByDept.assign(plan.departments.size(), -1);
        for (std::size_t d = 0; d < plan.departments.size(); ++d) {
            const auto& priorities = plan.departments[d].specialtyToPriority;
            const auto it = priorities.find(stay.specialty);
            if (it != priorities.end()) stay.specialtyPriorityByDept[d] = it->second;
        }
    }

    plan.prepared = true;
}

Score ScoreCalculator::levelsOf(const optimaru::DecomposedObjective<BedPlan>& calculator) {
    const auto levels = calculator.level_scores();
    return Score{static_cast<std::int64_t>(levels.hard),
                 optimaru::round_score_level(levels.medium, "medium"),
                 optimaru::round_score_level(levels.soft, "soft")};
}

Score ScoreCalculator::score(BedPlan& plan) {
    prepare(plan);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    calculator.score();
    plan.score = levelsOf(calculator);
    return plan.score;
}

}  // namespace ba
