#include "fab/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <initializer_list>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "fab/constraints.hpp"
#include "fab/model/decoder.hpp"

namespace fab {

namespace {

[[noreturn]] void invalid(const std::string& message) { throw std::invalid_argument(message); }

void checkWindows(const std::vector<TimeWindow>& windows, const std::string& owner) {
    for (const TimeWindow& window : windows) {
        if (window.start < 0 || window.end <= window.start)
            invalid("time window of " + owner + " must have 0 <= start < end");
    }
}

std::string keyText(const SemiconductorSchedule& schedule, int lot, int operation) {
    return "('" + schedule.lots[static_cast<std::size_t>(lot)].id + "', '" +
           schedule.lots[static_cast<std::size_t>(lot)]
                   .operations[static_cast<std::size_t>(operation)]
                   .id +
           "')";
}

void checkReference(const SemiconductorSchedule& schedule, const Assignment& a, const char* what) {
    if (a.lot < 0 || a.lot >= static_cast<int>(schedule.lots.size()) || a.operation < 0 ||
        a.operation >= static_cast<int>(
                               schedule.lots[static_cast<std::size_t>(a.lot)].operations.size())) {
        invalid(std::string(what) + " references unknown operation");
    }
    if (a.machine < 0 || a.machine >= static_cast<int>(schedule.machines.size()))
        invalid(std::string(what) + " references unknown machine");
    if (a.start < 0 || a.end <= a.start)
        invalid(std::string(what) + " end must be after start (start >= 0)");
}

}  // namespace

void ScoreCalculator::validateAssignments(const SemiconductorSchedule& schedule,
                                          const std::vector<Assignment>& assignments) {
    std::unordered_set<int> assigned;
    for (const Assignment& a : assignments) {
        checkReference(schedule, a, "assignment");
        const int row = schedule.rowOf(a.lot, a.operation);
        if (!assigned.insert(row).second)
            invalid("operation is assigned more than once: " +
                    keyText(schedule, a.lot, a.operation));
    }
}

void ScoreCalculator::prepare(SemiconductorSchedule& schedule) {
    if (schedule.prepared) return;

    std::unordered_map<std::string, int> groupIndex;
    std::unordered_set<std::string> machineIds;
    schedule.groupNames.clear();
    for (Machine& machine : schedule.machines) {
        if (!machineIds.insert(machine.id).second) invalid("machine ids must be unique");
        if (machine.batchCapacity < 1)
            invalid("batch_capacity of machine '" + machine.id + "' must be >= 1");
        if (machine.minimumBatchSize < 1 || machine.minimumBatchSize > machine.batchCapacity)
            invalid("minimum_batch_size must be >= 1 and must not exceed batch_capacity");
        checkWindows(machine.unavailable, "machine '" + machine.id + "'");
        auto [it, inserted] =
                groupIndex.try_emplace(machine.group, static_cast<int>(schedule.groupNames.size()));
        if (inserted) schedule.groupNames.push_back(machine.group);
        machine.groupIndex = it->second;
        machine.unavailableByStart = machine.unavailable;
        std::stable_sort(
                machine.unavailableByStart.begin(), machine.unavailableByStart.end(),
                [](const TimeWindow& a, const TimeWindow& b) { return a.start < b.start; });
    }

    std::unordered_set<std::string> resourceIds;
    for (const AuxiliaryResource& resource : schedule.auxiliaryResources) {
        if (!resourceIds.insert(resource.id).second)
            invalid("auxiliary resource ids must be unique");
        if (resource.capacity < 1)
            invalid("capacity of auxiliary resource '" + resource.id + "' must be >= 1");
        checkWindows(resource.unavailable, "auxiliary resource '" + resource.id + "'");
    }

    std::unordered_map<std::string, int> familyIndex;
    std::unordered_set<std::string> lotIds;
    std::map<std::pair<int, int>, Time> batchDuration;  // (machine, family)
    schedule.familyNames.clear();
    schedule.maxOptionCount = 1;
    int row = 0;
    for (Lot& lot : schedule.lots) {
        if (!lotIds.insert(lot.id).second) invalid("lot ids must be unique");
        if (lot.operations.empty()) invalid("lot '" + lot.id + "' needs at least one operation");
        if (lot.priority < 1) invalid("priority of lot '" + lot.id + "' must be >= 1");
        lot.firstRow = row;
        std::unordered_set<std::string> operationIds;
        for (Operation& operation : lot.operations) {
            if (!operationIds.insert(operation.id).second)
                invalid("operation ids must be unique inside lot '" + lot.id + "'");
            if (operation.eligibleMachines.empty())
                invalid("operation '" + operation.id + "' of lot '" + lot.id +
                        "' needs an eligible machine");
            auto [fit, finserted] = familyIndex.try_emplace(
                    operation.family, static_cast<int>(schedule.familyNames.size()));
            if (finserted) schedule.familyNames.push_back(operation.family);
            operation.familyIndex = fit->second;
            for (int resource : operation.requiredResources) {
                if (resource < 0 ||
                    resource >= static_cast<int>(schedule.auxiliaryResources.size()))
                    invalid("unknown required resource");
            }
            operation.lastOptionOfMachine.clear();
            for (std::size_t i = 0; i < operation.eligibleMachines.size(); ++i) {
                const MachineOption& option = operation.eligibleMachines[i];
                if (option.machine < 0 ||
                    option.machine >= static_cast<int>(schedule.machines.size()))
                    invalid("unknown eligible machine");
                if (option.duration <= 0) invalid("machine option duration must be > 0");
                if (schedule.machines[static_cast<std::size_t>(option.machine)].isBatch()) {
                    auto [dit, dinserted] = batchDuration.try_emplace(
                            {option.machine, operation.familyIndex}, option.duration);
                    if (!dinserted && dit->second != option.duration)
                        invalid("operations in the same machine/family batch must have equal "
                                "duration");
                }
                auto last = std::find_if(
                        operation.lastOptionOfMachine.begin(), operation.lastOptionOfMachine.end(),
                        [&](const auto& entry) { return entry.first == option.machine; });
                if (last == operation.lastOptionOfMachine.end())
                    operation.lastOptionOfMachine.emplace_back(option.machine, static_cast<int>(i));
                else
                    last->second = static_cast<int>(i);
            }
            schedule.maxOptionCount = std::max(schedule.maxOptionCount,
                                               static_cast<int>(operation.eligibleMachines.size()));
            ++row;
        }
    }
    std::vector<int> byId(schedule.lots.size());
    std::iota(byId.begin(), byId.end(), 0);
    std::sort(byId.begin(), byId.end(), [&](int a, int b) {
        return schedule.lots[static_cast<std::size_t>(a)].id <
               schedule.lots[static_cast<std::size_t>(b)].id;
    });
    for (std::size_t i = 0; i < byId.size(); ++i)
        schedule.lots[static_cast<std::size_t>(byId[i])].idOrder = static_cast<int>(i);

    if (static_cast<int>(schedule.rows.size()) != row) {
        schedule.rows.clear();
        for (int l = 0; l < static_cast<int>(schedule.lots.size()); ++l) {
            for (int o = 0;
                 o < static_cast<int>(schedule.lots[static_cast<std::size_t>(l)].operations.size());
                 ++o)
                schedule.rows.push_back({l, o, -1});
        }
    }

    // The last entry wins. An entry for a group or family nothing uses is never read.
    schedule.setupByKey.clear();
    const std::size_t families = schedule.familyNames.size();
    for (const SetupTime& setup : schedule.setupTimes) {
        const auto g = groupIndex.find(setup.machineGroup);
        const auto from = familyIndex.find(setup.fromFamily);
        const auto to = familyIndex.find(setup.toFamily);
        if (g == groupIndex.end() || from == familyIndex.end() || to == familyIndex.end()) continue;
        const std::size_t key = (static_cast<std::size_t>(g->second) * families +
                                 static_cast<std::size_t>(from->second)) *
                                        families +
                                static_cast<std::size_t>(to->second);
        schedule.setupByKey[key] = setup.duration;
    }
    const std::size_t groups = schedule.groupNames.size();
    schedule.transportByGroup.assign(groups * groups, 0);
    for (const TransportTime& transport : schedule.transportTimes) {
        const auto from = groupIndex.find(transport.fromGroup);
        const auto to = groupIndex.find(transport.toGroup);
        if (from == groupIndex.end() || to == groupIndex.end()) continue;
        schedule.transportByGroup[static_cast<std::size_t>(from->second) * groups +
                                  static_cast<std::size_t>(to->second)] = transport.duration;
    }

    schedule.pinOfRow.assign(static_cast<std::size_t>(row), -1);
    for (std::size_t p = 0; p < schedule.pinnedAssignments.size(); ++p) {
        const Assignment& pin = schedule.pinnedAssignments[p];
        checkReference(schedule, pin, "pinned assignment");
        const int pinnedRow = schedule.rowOf(pin.lot, pin.operation);
        const MachineOption* option = schedule.operationOfRow(pinnedRow).lastOptionOn(pin.machine);
        if (option == nullptr || pin.end - pin.start != option->duration)
            invalid("pinned assignments must use an eligible machine and duration");
        if (schedule.pinOfRow[static_cast<std::size_t>(pinnedRow)] >= 0)
            invalid("an operation may only be pinned once");
        schedule.pinOfRow[static_cast<std::size_t>(pinnedRow)] = static_cast<int>(p);
    }

    schedule.rowsUsingResource.assign(schedule.auxiliaryResources.size(), {});
    for (int r = 0; r < row; ++r) {
        for (int resource : schedule.operationOfRow(r).requiredResources)
            schedule.rowsUsingResource[static_cast<std::size_t>(resource)].push_back(r);
    }

    validateAssignments(schedule, schedule.assignments);
    validateAssignments(schedule, schedule.seedAssignments);
    schedule.prepared = true;
}

RawTotals rawCostsOf(const SemiconductorSchedule& schedule,
                     const std::vector<Assignment>& assignments, RawItems* items) {
    if (items != nullptr) items->assign(CatalogConstraints::kSize, {});
    auto list = [items](std::size_t term) -> std::vector<std::int64_t>* {
        return items == nullptr ? nullptr : &(*items)[term];
    };
    RawTotals total(CatalogConstraints::kSize, 0);
    auto add = [&total](std::size_t term, std::int64_t value) {
        total[term] = checked::add(total[term], value);
    };

    const int n = schedule.rowCount();
    std::vector<ScorePlacement> placements(assignments.size());
    std::vector<const ScorePlacement*> ofRow(static_cast<std::size_t>(n), nullptr);
    std::vector<PlacementList> byMachine(schedule.machines.size());
    std::vector<PlacementList> byResource(schedule.auxiliaryResources.size());
    std::unordered_map<std::string, std::int64_t> batchIds;
    for (std::size_t i = 0; i < assignments.size(); ++i) {
        const Assignment& a = assignments[i];
        ScorePlacement& p = placements[i];
        p.row = schedule.rowOf(a.lot, a.operation);
        p.machine = a.machine;
        p.start = a.start;
        p.end = a.end;
        p.seq = static_cast<std::int64_t>(i);
        if (a.batchId && !a.batchId->empty()) {
            auto [it, inserted] =
                    batchIds.try_emplace(*a.batchId, static_cast<std::int64_t>(batchIds.size()));
            p.batchKey = {true, it->second, 0};
        } else {
            p.batchKey = {false, a.start, 0};
        }
    }
    for (const ScorePlacement& p : placements) {
        ofRow[static_cast<std::size_t>(p.row)] = &p;
        byMachine[static_cast<std::size_t>(p.machine)].push_back(&p);
        for (int resource : schedule.operationOfRow(p.row).requiredResources)
            byResource[static_cast<std::size_t>(resource)].push_back(&p);
    }

    for (int row = 0; row < n; ++row) {
        const ScorePlacement* p = ofRow[static_cast<std::size_t>(row)];
        forEachPer<Per::Operation>([&](auto tag, std::size_t term) {
            add(term, terms::emit(list(term), decltype(tag)::type::rowCost(schedule, row, p)));
        });
    }
    for (int lot = 0; lot < static_cast<int>(schedule.lots.size()); ++lot) {
        const ScorePlacement* const* route =
                ofRow.data() + schedule.lots[static_cast<std::size_t>(lot)].firstRow;
        forEachPer<Per::Lot>([&](auto tag, std::size_t term) {
            add(term, decltype(tag)::type::lotCost(schedule, lot, route, list(term)));
        });
    }
    for (int resource = 0; resource < static_cast<int>(schedule.auxiliaryResources.size());
         ++resource) {
        const PlacementList& users = byResource[static_cast<std::size_t>(resource)];
        forEachPer<Per::Resource>([&](auto tag, std::size_t term) {
            add(term, decltype(tag)::type::resourceCost(schedule, resource, users, list(term)));
        });
    }
    for (int pin = 0; pin < static_cast<int>(schedule.pinnedAssignments.size()); ++pin) {
        const Assignment& expected = schedule.pinnedAssignments[static_cast<std::size_t>(pin)];
        const ScorePlacement* actual =
                ofRow[static_cast<std::size_t>(schedule.rowOf(expected.lot, expected.operation))];
        forEachPer<Per::Pin>([&](auto tag, std::size_t term) {
            add(term, terms::emit(list(term), decltype(tag)::type::pinCost(schedule, pin, actual)));
        });
    }

    std::vector<std::vector<std::int64_t>> loadsOfGroup(schedule.groupNames.size());
    for (int machine = 0; machine < static_cast<int>(schedule.machines.size()); ++machine) {
        PlacementList& rows = byMachine[static_cast<std::size_t>(machine)];
        terms::sortMachineRows(schedule, rows);
        forEachPer<Per::Machine>([&](auto tag, std::size_t term) {
            add(term, decltype(tag)::type::machineCost(schedule, machine, rows, list(term)));
        });
        const int group = schedule.machines[static_cast<std::size_t>(machine)].groupIndex;
        loadsOfGroup[static_cast<std::size_t>(group)].push_back(terms::loadOf(rows));
    }
    for (const std::vector<std::int64_t>& loads : loadsOfGroup) {
        forEachPer<Per::MachineGroup>([&](auto tag, std::size_t term) {
            add(term, decltype(tag)::type::groupCost(loads, list(term)));
        });
    }
    forEachPer<Per::Schedule>([&](auto tag, std::size_t term) {
        add(term, decltype(tag)::type::scheduleCost(schedule, ofRow.data(), list(term)));
    });
    return total;
}

RawTotals ScoreCalculator::rawCosts(const SemiconductorSchedule& schedule, RawItems* items) {
    return rawCostsOf(schedule, schedule.assignments, items);
}

Score ScoreCalculator::defaultScore(SemiconductorSchedule& schedule) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    return calculator.score();
}

void ScoreCalculator::storeTotals(SemiconductorSchedule& schedule) {
    const RawTotals raw = rawCosts(schedule);
    schedule.makespan = raw[termOf<MakespanCost>()];
    schedule.totalWeightedTardiness = raw[termOf<WeightedTardinessCost>()];
    schedule.totalCycleTime = raw[termOf<CycleTimeCost>()];
}

Score ScoreCalculator::score(SemiconductorSchedule& schedule) {
    prepare(schedule);
    schedule.score = defaultScore(schedule);
    schedule.scored = true;
    storeTotals(schedule);
    return schedule.score;
}

}  // namespace fab
