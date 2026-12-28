#ifndef FAB_SCORE_CALCULATION_EVALUATOR_HPP
#define FAB_SCORE_CALCULATION_EVALUATOR_HPP

#include <cstdint>
#include <vector>

#include "fab/model/decoder.hpp"
#include "fab/model/domain.hpp"
#include "fab/score/calculation/score_terms.hpp"

namespace fab {

// The incremental raw costs behind the constraint components (fab/score/constraint/common.hpp).
//
// In data mode: the raw costs of `assignments`, computed once per reset. In search mode a changed
// value is only recorded, and totals() decodes once, from the earliest readyStep of the changed
// rows. Every row whose placement changed marks its row, lot, machines, groups, resources and pin
// as dirty, and only those units are priced again, with the components' own formulas. While every
// row holds its seed value and the seed was complete, the totals are those of the seed as given,
// never decoded.
class ScheduleEvaluator {
public:
    ScheduleEvaluator() = default;
    // Not copyable: current_ points to its own totals.
    ScheduleEvaluator(const ScheduleEvaluator&) = delete;
    ScheduleEvaluator& operator=(const ScheduleEvaluator&) = delete;

    void reset(const SemiconductorSchedule& schedule);
    // Call it before or after the write to `row`'s value, any number of times.
    void markChanged(int row);
    const RawTotals& totals() { return current_ != nullptr ? *current_ : refresh(); }

    // Steps decoded since the reset.
    std::int64_t decodedSteps() const { return decoder_.decidedSteps(); }

private:
    const RawTotals& refresh();
    void applyPending();
    void restoreRejected();
    void redecode(int fromStep);
    void noteMoved(int first, int end);
    void updatePlacement(int row);
    void markRowDirty(int row);
    void markMachineDirty(int machine);
    void recost();

    const SemiconductorSchedule* schedule_ = nullptr;
    bool dataMode_ = true;
    RawTotals dataTotals_{};
    RawTotals seedTotals_{};
    RawTotals totals_{};

    Decoder decoder_;
    std::vector<int> option_;
    std::vector<std::int64_t> rank_;
    std::vector<int> decodedValue_;  // the value option_/rank_ hold per row
    int decodeFrom_ = Decoder::kNever;
    // The rows changed since the last decode with their values before, and those of the last
    // decode, for restoreRejected().
    std::vector<int> changed_, changedFrom_;
    std::vector<int> lastChanged_, lastChangedFrom_;
    int lastFirst_ = 0, lastEnd_ = 0;  // the output range the last decode decided
    std::vector<int> pending_;
    std::vector<char> isPending_;
    std::vector<char> matchesSeed_;
    int seedMismatches_ = 0;
    // The totals until the next markChanged() or reset(): twenty components ask per score, and only
    // the first call decodes.
    const RawTotals* current_ = nullptr;

    // The decoded schedule as the terms read it.
    std::vector<ScorePlacement> place_;
    std::vector<char> placed_;
    std::vector<std::vector<int>> machineRows_;
    std::vector<int> positionOnMachine_;
    std::vector<std::vector<int>> machinesOfGroup_;

    // Raw costs per unit.
    std::vector<std::int64_t> rowEligibility_, rowPreference_;
    struct LotCache {
        std::int64_t precedence = 0, maxQueue = 0, minQueue = 0, transport = 0;
        std::int64_t maxCycle = 0, tardiness = 0, cycle = 0;
        bool completed = false;
        Time completion = 0;
    };
    std::vector<LotCache> lot_;
    struct MachineCache {
        std::int64_t capacity = 0, batchCapacity = 0, familyConflict = 0, setup = 0;
        std::int64_t unavailability = 0, minBatch = 0, load = 0;
    };
    std::vector<MachineCache> machine_;
    std::vector<std::int64_t> resourceCapacity_, resourceUnavailability_;
    std::vector<std::int64_t> pin_;
    std::vector<std::int64_t> group_;

    // Units to price again.
    std::vector<char> dirtyRow_, dirtyLot_, dirtyMachine_, dirtyResource_, dirtyPin_, dirtyGroup_;
    std::vector<int> dirtyRows_, dirtyLots_, dirtyMachines_, dirtyResources_, dirtyPins_,
            dirtyGroups_;
    bool dirtyMakespan_ = false;

    // Buffers.
    std::vector<int> movedRows_;  // rows whose placement may have changed since recost()
    PlacementList scratch_;
};

}  // namespace fab

#endif  // FAB_SCORE_CALCULATION_EVALUATOR_HPP
