#ifndef FAB_DECODER_HPP
#define FAB_DECODER_HPP

#include <climits>
#include <cstdint>
#include <utility>
#include <vector>

#include "fab/model/domain.hpp"

namespace fab {

// Turns a machine option and a priority rank per operation row into a schedule. The Python
// reference `construct` (tests/semiconductor_scheduling/reference_semiconductor_scheduling.py)
// decodes the same.
//
//   - Pins are placed first, in pinnedAssignments order, as obstacles on their machine and
//     resources.
//   - Each step picks, among the next operation of every lot, the smallest (rank, -lot priority,
//     lot id). A pinned one stays at its pin.
//   - On a batch tool the pick takes up to capacity - 1 other ready rows along, in the same order,
//     whose option has the same machine, family and duration.
//   - Ready = max over the batch of the release time (first step) or the previous end +
//     max(transport time, previous min queue time).
//   - earliestStart moves the start past machine downtime, the resources' downtime and capacity,
//     overlaps, other batch families and the setup after the latest-ending earlier item (none for
//     a batch that continues the same family). std::runtime_error after 10 000 passes.
//   - Batch ids B001.. are numbered per batch machine, by (start, end) and family.
//
// An option < 0 means unassigned: that row and the rest of its lot's route get no assignment.
//
// Incremental: a row's option and rank are first read at its readyStep, the first step at which it
// is its lot's next operation. So after a change of some rows, truncate(their least readyStep) and
// run() give the same schedule as a decode from scratch.
//
// Reuse: redecode() does that and also stops early. A step depends only on which rows are placed
// where and on the options and ranks of the rest. Once every changed row is placed and the placed
// set (compared by a 64-bit hash) is the one the previous decode had at the same length, the rest
// of that decode is copied. With pins or zero durations two items of a machine can end together and
// the order of placing matters, so the decode then always runs to the end.
class Decoder {
public:
    static constexpr int kNever = INT_MAX;

    struct Placement {
        int step = -1;  // -1 = not placed
        int machine = -1;
        Time start = 0;
        Time end = 0;
        std::int64_t seq = -1;  // position in the assignment list
        bool pinned = false;    // placed at its pin (selected as a pinned row)
        int entry = -1;         // its item in the machine's list
    };

    // Binds a prepared schedule and places the pins. Decodes nothing yet.
    void bind(const SemiconductorSchedule& schedule);
    // Forgets the steps >= step.
    void truncate(int step);
    // Decodes on until no lot has a ready row. option[row]: the option index (< 0 = unassigned);
    // rank[row]: in [0, 2^31).
    void run(const int* option, const std::int64_t* rank);
    // truncate(step) and run() after the `changed` rows took a new option or rank (step = the least
    // of their readySteps). Returns the output index from which the previous decode was reused, or
    // output().size().
    int redecode(int step, const std::vector<int>& changed, const int* option,
                 const std::int64_t* rank);

    // Back to the decode before the last redecode(), once. The caller restores the options and
    // ranks.
    void restore();

    int stepCount() const { return static_cast<int>(steps_.size()); }
    // Steps decided since bind(), without the reused ones.
    std::int64_t decidedSteps() const { return decidedSteps_; }
    int readyStep(int row) const { return readyStep_[static_cast<std::size_t>(row)]; }
    const Placement& placement(int row) const { return placement_[static_cast<std::size_t>(row)]; }
    // Rows in the order they were placed.
    const std::vector<int>& output() const { return output_; }
    // The output index of the first row placed at `step`.
    int outputStartOf(int step) const {
        return step >= stepCount() ? static_cast<int>(output_.size())
                                   : steps_[static_cast<std::size_t>(step)].output;
    }
    // The decoded schedule with its batch ids.
    std::vector<Assignment> assignments() const;

private:
    struct MachineItem {
        Time start;
        Time end;
        int family;
        int stamp;  // the step that placed it; -1 = a pin
        int row;
        int latest;  // the first latest-ending item up to here
        // Its neighbours in time order, -1 at the ends; only on a unary machine and with apart_.
        int previous = -1;
        int next = -1;
    };
    struct ResourceItem {
        Time start;
        Time end;
        int stamp;
        Time latestEnd;  // of the items up to here
    };
    struct Step {
        int output;          // the output index of its first row
        std::uint64_t hash;  // of the rows placed before it
    };

    // Whether the machine's items are kept as a list in time order (see apart_).
    bool inTimeOrder(int machine) const {
        return apart_ && !schedule_->machines[static_cast<std::size_t>(machine)].isBatch();
    }
    Time earliestStart(int machine, const Operation& operation, Time ready, Time duration) const;
    void addMachineItem(int machine, Time start, Time end, int family, int step, int row);
    void linkInTime(int machine, int before, int following, int next, int previous);
    void addResourceItems(const Operation& operation, Time start, Time end, int step);
    // Offers the lot's next operation for selection, if it has one.
    void offerLot(int lot, const int* option, const std::int64_t* rank);
    // Appends the previous decode from previousSteps_[from] on.
    void reuseFrom(std::size_t from);
    void placeRow(int row, int machine, Time start, Time end, bool pinned, int entry, int step);

    const SemiconductorSchedule* schedule_ = nullptr;
    std::vector<std::vector<MachineItem>> machineItems_;
    std::vector<int> lastInTime_;  // per machine, into its items
    std::vector<std::vector<ResourceItem>> resourceItems_;
    std::vector<int> pinEntry_;  // per pin: its item index on its machine
    std::vector<Placement> placement_;
    std::vector<int> readyStep_;
    std::vector<int> nextOperation_;  // per lot
    std::vector<Step> steps_;
    std::vector<int> output_;
    std::uint64_t hash_ = 0;  // of the rows placed
    std::int64_t decidedSteps_ = 0;

    // Bound with the schedule.
    std::vector<std::int64_t> tieOrder_;  // per row: (-lot priority, lot id, row)
    std::vector<int> rowOfTie_;
    // The option run for (row, option index): the last one that names the machine, as the scorer
    // reads it (Operation::lastOptionOn). The first one's duration would cost
    // machineEligibilityCost.
    std::vector<const MachineOption*> runOption_;
    std::vector<int> firstOption_;  // per row, into runOption_
    // No pins and no zero durations: outside batches a machine's items never overlap and no two end
    // together. Reuse and the time order need it.
    bool apart_ = false;

    // The state of one run.
    std::vector<std::int64_t> lotKey_;  // selection key of the lot's next row
    std::vector<std::pair<std::int64_t, int>> candidates_;
    std::vector<int> batch_;
    // The previous decode from previousFrom_ on.
    std::vector<Step> previousSteps_;
    std::vector<int> previousOutput_;
    std::vector<Placement> previousPlacement_;
    int previousFrom_ = 0;
    int previousStart_ = 0;  // output index of previousOutput_[0]
    int changedToPlace_ = 0;
    std::vector<char> isChanged_;
    bool reusing_ = false;
    int reusedFrom_ = 0;
};

// The start of a solve: per row the option with the lowest (preference cost, duration), the first
// on ties.
std::vector<int> defaultChoices(const SemiconductorSchedule& schedule);

// `schedule.assignments` as a (choices, ranks) state. An assigned row takes the last option with
// its machine and duration (else keeps choices[row]). Ranks follow (unassigned last, start, row).
void seedState(const SemiconductorSchedule& schedule, const std::vector<int>& choices,
               std::vector<int>& selected, std::vector<int>& ranks);

// Decodes an option index (< 0 = unassigned) and a rank per row.
std::vector<Assignment> decode(const SemiconductorSchedule& schedule,
                               const std::vector<int>& option,
                               const std::vector<std::int64_t>& rank);

// Decodes the values of schedule.rows.
std::vector<Assignment> decodeValues(const SemiconductorSchedule& schedule);

// The option and rank per row of the current values.
void valuesToState(const SemiconductorSchedule& schedule, std::vector<int>& option,
                   std::vector<std::int64_t>& rank);

}  // namespace fab

#endif  // FAB_DECODER_HPP
