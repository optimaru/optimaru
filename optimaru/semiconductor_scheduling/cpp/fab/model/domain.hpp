#ifndef FAB_DOMAIN_HPP
#define FAB_DOMAIN_HPP

#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace fab {

// Lots follow a route of operations. Each runs on one of its eligible machines (with its own
// duration and preference cost), on a batch tool together with others, uses auxiliary resources and
// has queue-time limits before the next step. Machines and resources have downtime, runs of
// different recipe families need a setup, and moving between machine groups takes transport time. A
// pin freezes an operation on its machine and time.
//
// Times, durations and costs are int64.
using Time = std::int64_t;

// int64 arithmetic for derived times and summed costs that throws std::overflow_error
// (OverflowError in Python) instead of wrapping.
namespace checked {

[[noreturn]] inline void overflow() {
    throw std::overflow_error(
            "semiconductor scheduling: a time or cost does not fit in int64 "
            "(scale the times or priorities down)");
}

inline std::int64_t add(std::int64_t a, std::int64_t b) {
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
    if (b > 0 ? a > kMax - b : a < kMin - b) overflow();
    return a + b;
}

inline std::int64_t sub(std::int64_t a, std::int64_t b) {
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
    if (b < 0 ? a > kMax + b : a < kMin + b) overflow();
    return a - b;
}

inline std::int64_t mul(std::int64_t a, std::int64_t b) {
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
    if (a == 0 || b == 0) return 0;
    const bool out =
            a > 0 ? (b > 0 ? a > kMax / b : b < kMin / a) : (b > 0 ? a < kMin / b : a < kMax / b);
    if (out) overflow();
    return a * b;
}

}  // namespace checked

// The engine's own score, without a medium level.
using Score = optimaru::Score;

// [start, end), end > start.
struct TimeWindow {
    Time start = 0;
    Time end = 0;
};

struct Machine {
    std::string id;
    std::string group;                    // equipment group, e.g. LITHO or ETCH
    int batchCapacity = 1;                // simultaneous compatible lots; 1 = a unary tool
    int minimumBatchSize = 1;             // preferred minimum lots in one batch run
    std::vector<TimeWindow> unavailable;  // maintenance / downtime

    // Filled by ScoreCalculator::prepare:
    int groupIndex = -1;
    std::vector<TimeWindow> unavailableByStart;  // stable sort by start

    bool isBatch() const { return batchCapacity > 1; }
};

// Reusable operator, reticle, fixture or transport resource.
struct AuxiliaryResource {
    std::string id;
    int capacity = 1;
    std::vector<TimeWindow> unavailable;
};

struct MachineOption {
    int machine = 0;  // index into SemiconductorSchedule::machines
    Time duration = 0;
    std::int64_t preferenceCost = 0;
};

struct Operation {
    std::string id;
    std::string family;  // recipe family: batching and setup transitions
    std::vector<MachineOption> eligibleMachines;
    // Indices into auxiliaryResources; one listed twice is used twice.
    std::vector<int> requiredResources;
    Time minQueueTime = 0;             // minimum wait after this step
    std::optional<Time> maxQueueTime;  // maximum wait after this step

    // Filled by ScoreCalculator::prepare:
    int familyIndex = -1;
    // (machine, option index): the last eligible option on each machine, which is the one the
    // scorer reads.
    std::vector<std::pair<int, int>> lastOptionOfMachine;

    // The last option on `machine`; nullptr when it is not eligible.
    const MachineOption* lastOptionOn(int machine) const {
        for (const auto& [m, index] : lastOptionOfMachine) {
            if (m == machine) return &eligibleMachines[static_cast<std::size_t>(index)];
        }
        return nullptr;
    }
};

struct Lot {
    std::string id;
    std::string product;
    Time releaseTime = 0;
    Time dueTime = 0;
    std::int64_t priority = 1;
    std::optional<Time> maxCycleTime;
    std::vector<Operation> operations;  // the route, >= 1 step

    // Filled by ScoreCalculator::prepare:
    int firstRow = 0;  // row of operations[0]
    int idOrder = 0;   // rank of `id` among the lot ids (byte order)
};

struct SetupTime {
    std::string machineGroup;
    std::string fromFamily;
    std::string toFamily;
    Time duration = 0;
};

struct TransportTime {
    std::string fromGroup;
    std::string toGroup;
    Time duration = 0;
};

// One operation on a machine; all three are indices.
struct Assignment {
    int lot = 0;
    int operation = 0;
    int machine = 0;
    Time start = 0;
    Time end = 0;
    std::optional<std::string> batchId;
};

// One row per (lot, operation), in lot and route order. The decision:
//
//   value = rank * K + slot     (K = maxOptionCount, the most eligible machines of any operation)
//   rank in [0, rows)  the decode priority (ties: the lot's priority, then its id)
//   slot in [0, K)     the machine option (option index = slot % the row's option count)
//   -1                 unassigned: this row and the rest of its route get no assignment
//
// The decoder (fab/model/decoder.hpp) turns the values into assignments. A pinned row is not pinned
// for the engine: its rank still decides when the lot's next step becomes ready.
struct OperationRow {
    int lot = 0;
    int operation = 0;
    int value = -1;
};

// The problem and its solution, scored in one of two modes:
//   data mode (searching == false, the default): `assignments` as given;
//   search mode (searching == true, inside Solver::solve): the decoded values, or
//     `seedAssignments` as given while the seed was complete and every row holds its seed value.
struct SemiconductorSchedule {
    std::vector<Machine> machines;
    std::vector<AuxiliaryResource> auxiliaryResources;
    std::vector<SetupTime> setupTimes;
    std::vector<TransportTime> transportTimes;
    std::vector<Lot> lots;
    std::vector<Assignment> pinnedAssignments;  // one per operation at most

    std::vector<Assignment> assignments;
    // Start the search from `assignments`. A solve resets it to false.
    bool warmStart = false;
    Time makespan = 0;
    std::int64_t totalWeightedTardiness = 0;
    std::int64_t totalCycleTime = 0;
    Score score;
    bool scored = false;  // false: makespan / totals / score are not set

    // The search state (Solver::solve).
    std::vector<OperationRow> rows;
    bool searching = false;
    bool seedComplete = false;
    std::vector<int> seedValues;
    std::vector<Assignment> seedAssignments;

    // Filled by ScoreCalculator::prepare:
    bool prepared = false;
    int maxOptionCount = 1;                           // K
    std::vector<std::string> groupNames;              // machine groups, first appearance
    std::vector<std::string> familyNames;             // operation families, first appearance
    std::vector<int> pinOfRow;                        // index into pinnedAssignments, -1
    std::vector<std::vector<int>> rowsUsingResource;  // with multiplicity

    int rowCount() const { return static_cast<int>(rows.size()); }
    int rowOf(int lot, int operation) const {
        return lots[static_cast<std::size_t>(lot)].firstRow + operation;
    }
    const Lot& lotOfRow(int row) const {
        return lots[static_cast<std::size_t>(rows[static_cast<std::size_t>(row)].lot)];
    }
    const Operation& operationOfRow(int row) const {
        const OperationRow& r = rows[static_cast<std::size_t>(row)];
        return lots[static_cast<std::size_t>(r.lot)]
                .operations[static_cast<std::size_t>(r.operation)];
    }
    int optionCountOfRow(int row) const {
        return static_cast<int>(operationOfRow(row).eligibleMachines.size());
    }

    int value_count() const { return rowCount() * maxOptionCount; }
    int valueOf(int rank, int slot) const { return rank * maxOptionCount + slot; }
    int rankOf(int value) const { return value / maxOptionCount; }
    int slotOf(int value) const { return value % maxOptionCount; }
    // The option index of a value on `row`; -1 when unassigned.
    int optionIndexOf(int row, int value) const {
        return value < 0 ? -1 : slotOf(value) % optionCountOfRow(row);
    }

    // Setup time between two families on a machine group. The last setupTimes entry wins; none = 0.
    Time setupTime(int group, int fromFamily, int toFamily) const {
        if (group < 0 || fromFamily < 0 || toFamily < 0) return 0;
        const std::size_t f = familyNames.size();
        const std::size_t key =
                (static_cast<std::size_t>(group) * f + static_cast<std::size_t>(fromFamily)) * f +
                static_cast<std::size_t>(toFamily);
        const auto it = setupByKey.find(key);
        return it == setupByKey.end() ? 0 : it->second;
    }
    // Transport time between two machine groups. The last entry wins; none = 0.
    Time transportTime(int fromGroup, int toGroup) const {
        return transportByGroup[static_cast<std::size_t>(fromGroup) * groupNames.size() +
                                static_cast<std::size_t>(toGroup)];
    }

    std::unordered_map<std::size_t, Time> setupByKey;
    std::vector<Time> transportByGroup;  // [from * groups + to]
};

}  // namespace fab

// Entities are the operation rows, the variable is OperationRow::value, the values are the (rank,
// slot) pairs. The engine pins none (see OperationRow). value_count reads maxOptionCount, so
// ScoreCalculator::prepare must have run.
template <>
struct optimaru::SolutionTraits<fab::SemiconductorSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const fab::SemiconductorSchedule& s) { return s.rowCount(); }
    static int value_count(const fab::SemiconductorSchedule& s) { return s.value_count(); }
    static int value_of(const fab::SemiconductorSchedule& s, int row) {
        return s.rows[static_cast<std::size_t>(row)].value;
    }
    static void assign(fab::SemiconductorSchedule& s, int row, int value) {
        s.rows[static_cast<std::size_t>(row)].value = value;
    }
};

#endif  // FAB_DOMAIN_HPP
