#ifndef FAB_SCORE_CALCULATION_EVALUATOR_HPP
#define FAB_SCORE_CALCULATION_EVALUATOR_HPP

#include <cstdint>
#include <vector>

#include "fab/model/decoder.hpp"
#include "fab/model/domain.hpp"
#include "fab/score/calculation/score_terms.hpp"

namespace fab {

// ---------------------------------------------------------------------------
// ScheduleEvaluator — the incremental raw costs of a schedule
// ---------------------------------------------------------------------------
// The engine behind the shared schedule view of the constraint assembly
// (fab/score/constraint/common.hpp). Data mode: the raw costs of
// `assignments`, computed once per reset. Search mode (schedule.searching):
//
//   1. a decision-value change only records the row (markChanged);
//   2. totals() re-decodes lazily, once, from the earliest readyStep of the
//      changed rows (Decoder: the steps before it cannot change);
//   3. every row whose placement changed (machine, start, end or list
//      position) marks its row, lot, old and new machine, their groups, the
//      resources it uses and its pin dirty; only those units are re-costed,
//      through the components' own unit formulas, and the totals move by
//      the difference;
//   4. while every row holds its seed value and the seed was complete, the
//      totals are the seed's (the supplied assignments, never decoded).
//
// Equal to rawCostsOf(decode(values)) — or of the seed — by construction:
// the unit formulas are the same and a unit is re-costed whenever anything it
// reads changed. The tests check it on random move sequences.
class ScheduleEvaluator {
public:
    ScheduleEvaluator() = default;
    // Not copyable: current_ points into this object's own totals.
    ScheduleEvaluator(const ScheduleEvaluator&) = delete;
    ScheduleEvaluator& operator=(const ScheduleEvaluator&) = delete;

    void reset(const SemiconductorSchedule& schedule);
    // `row`'s decision value is changing (or has changed): before or after
    // the write, any number of times.
    void markChanged(int row);
    const RawTotals& totals() { return current_ != nullptr ? *current_ : refresh(); }

    // Steps decoded since reset (diagnostics: the incremental saving).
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

    // decode state
    Decoder decoder_;
    std::vector<int> option_;
    std::vector<std::int64_t> rank_;
    std::vector<int> decodedValue_;  // the value option_/rank_ hold per row
    int decodeFrom_ = Decoder::kNever;
    // The rows whose value changed since the last decode, with the value each
    // had; and those of the last decode, for restoreRejected().
    std::vector<int> changed_, changedFrom_;
    std::vector<int> lastChanged_, lastChangedFrom_;
    int lastFirst_ = 0, lastEnd_ = 0;  // the output range the last decode decided
    std::vector<int> pending_;
    std::vector<char> isPending_;
    std::vector<char> matchesSeed_;
    int seedMismatches_ = 0;
    // The totals of the values as last marked (data mode: of `assignments`),
    // until the next markChanged() or reset(): the twenty components each ask
    // once per score, and only the first call decodes and re-costs.
    const RawTotals* current_ = nullptr;

    // scoring view of the decoded schedule
    std::vector<ScorePlacement> place_;
    std::vector<char> placed_;
    std::vector<std::vector<int>> machineRows_;
    std::vector<int> positionOnMachine_;
    std::vector<std::vector<int>> machinesOfGroup_;

    // unit caches (raw, per term)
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

    // dirty units
    std::vector<char> dirtyRow_, dirtyLot_, dirtyMachine_, dirtyResource_, dirtyPin_, dirtyGroup_;
    std::vector<int> dirtyRows_, dirtyLots_, dirtyMachines_, dirtyResources_, dirtyPins_,
            dirtyGroups_;
    bool dirtyMakespan_ = false;

    // scratch
    std::vector<int> movedRows_;  // rows whose placement may have changed since recost()
    PlacementList scratch_;
};

}  // namespace fab

#endif  // FAB_SCORE_CALCULATION_EVALUATOR_HPP
