#ifndef CS_SCORE_CALCULATION_TALLIES_HPP
#define CS_SCORE_CALCULATION_TALLIES_HPP

#include <cstdint>
#include <vector>

#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"

namespace cs {

// Every constraint's raw units (a Breakdown) kept up from the talks' joins and
// leaves, without a full recompute. Both scoring paths read it: the
// incremental calculator folds it with the default weights, and the
// constraint assembly's 37 components each select their own term out of it
// (cs/score/constraint/common.hpp), so a component keeps its own weight and level.
//
// Every constraint is either
//   - unary (the tag/availability/compatibility family): a pure function of
//     (talk, timeslot, room). reset precompiles per-(talk, timeslot) and
//     per-(talk, room) count tables, so a change is O(1);
//   - pairwise (conflicts, diversity, prerequisites, pause, ...): summed
//     against AGGREGATES of the other assigned talks instead of talk by
//     talk. Every pairwise term is a sum over the other slot of
//     (slot-pair coefficient) x (count of matching talks in that slot), so
//     per-slot per-tag occupancy counters answer a whole change in
//     O(timeslots x tags-of-the-talk): tag-conflict terms read per-slot
//     per-tag counts (theme/sector/content/mutex, the theme x audience joint
//     table, per-level content counts for the flow constraint, per-level and
//     per-language counts for the diversity rewards), roomConflictCost reads
//     a (slot, room) occupancy grid, and popularTalksRoomSizeCost reads
//     per-capacity-class Fenwick trees over the favorite-count ranks (count +
//     duration-sum prefixes). The only per-talk sweeps left are the genuinely
//     sparse relations: talks sharing a speaker (speakerConflictCost, pause)
//     and the prerequisite adjacency, both walked over precompiled short
//     lists. All sums are integer, so every term equals the full recompute's
//     (ScoreCalculator::breakdownOfPrepared) exactly;
//   - occupancy-shaped (crowdControlRiskCost): per-timeslot risk>0 counters
//     with the slot total maintained under the counter change, O(1);
//   - grouped (speakerMakespanCost): per-speaker day counters; a change
//     refreshes only the changed talk's speakers, O(speakers x days).
//
// Unassigned talks contribute nothing, so a partly built schedule scores.
class ConferenceTallies {
public:
    // Builds the tables for a prepared schedule (ScoreCalculator::prepare)
    // and inserts every assigned talk. The schedule must outlive the tallies'
    // use; only its facts are read after this (the values come through
    // insert/retract).
    void reset(const ConferenceSchedule& schedule);
    // `talk` joins `slotRoom` (leaving first the value it holds) / leaves the
    // value it holds (no-op when it holds none). retract does not check which
    // value that is: a caller that hears a move's join before its leave
    // checks valueOf first (BreakdownProjection does).
    void insert(int talk, int slotRoom);
    void retract(int talk);

    const Breakdown& breakdown() const { return breakdown_; }
    int valueOf(int talk) const { return assign_[talk]; }

    // O(1) check whether the talk's CURRENT value visibly carries hard units:
    // a type-incompatible cell, a required/prohibited tag violation, an
    // unavailable speaker or room, or a shared (slot, room) cell. Sparse
    // cross-cell families (speaker conflict across rooms, prerequisites,
    // pause, mutex, crowd) are not checked: a selection bias for the search,
    // not a score term. False when unassigned.
    bool isHotTalk(int talk) const;

private:
    // Per (talk, timeslot) and per (talk, room) tag counts, one per
    // constraint (the four hard then the four soft ones).
    struct TagCounts {
        int talkRequired = 0;
        int talkProhibited = 0;
        int speakerRequired = 0;
        int speakerProhibited = 0;
        int talkPreferred = 0;
        int talkUndesired = 0;
        int speakerPreferred = 0;
        int speakerUndesired = 0;
        bool anyHard() const {
            return talkRequired + talkProhibited + speakerRequired + speakerProhibited > 0;
        }
    };

    const ConferenceSchedule* schedule_ = nullptr;
    int slotCount_ = 0;
    int roomCount_ = 0;
    int talkCount_ = 0;
    int dayCount_ = 0;
    std::vector<int> assign_;  // slotRoom per talk (-1 == unassigned)
    Breakdown breakdown_;

    // Unary count tables.
    std::vector<TagCounts> slotTags_;  // talk x slot
    std::vector<TagCounts> roomTags_;  // talk x room
    std::vector<int> unavailSpkCnt_;   // talk x slot: unavailable speakers
    std::vector<char> slotCompat_;     // talk x slot
    std::vector<char> roomCompat_;     // talk x room

    // Dense per-family tag indices (the shared interned pool remapped to
    // 0..familySize-1 so per-slot count tables stay small).
    int themeDim_ = 1;                        // T
    int sectorDim_ = 1;                       // Sec
    int audDim_ = 1;                          // A
    int contentDim_ = 1;                      // C
    int mutexDim_ = 1;                        // M
    int levelDim_ = 1;                        // L (distinct audienceLevels, ascending)
    int langDim_ = 1;                         // G
    std::vector<std::vector<int>> themeD_;    // per talk, dense theme ids
    std::vector<std::vector<int>> sectorD_;   // per talk
    std::vector<std::vector<int>> audD_;      // per talk
    std::vector<std::vector<int>> contentD_;  // per talk
    std::vector<std::vector<int>> mutexD_;    // per talk
    std::vector<int> lvlD_;                   // per talk, dense level index
    std::vector<int> langD_;                  // per talk, dense language

    // Sparse relations.
    std::vector<std::vector<int>> spkTalks_;   // speaker -> talks
    std::vector<std::vector<int>> prereqRev_;  // i -> talks that require i
    std::vector<std::uint64_t> seen_;          // epoch stamps, per talk
    std::uint64_t epoch_ = 0;

    // Assignment aggregates (updated on every insert/retract).
    std::vector<int> slotCnt_;        // talks per slot
    std::vector<int> cellCnt_;        // talks per (slot, room)
    std::vector<int> themeCnt_;       // slot x T
    std::vector<int> sectorCnt_;      // slot x Sec
    std::vector<int> audCnt_;         // slot x A
    std::vector<int> contentCnt_;     // slot x C
    std::vector<int> mutexCnt_;       // slot x M
    std::vector<int> themeAudCnt_;    // slot x T x A (joint occupancy)
    std::vector<int> themeCellCnt_;   // (slot, room) x T
    std::vector<int> contentLvlCnt_;  // slot x C x L
    std::vector<int> levelCnt_;       // slot x L
    std::vector<int> langCnt_;        // slot x G

    // popularTalksRoomSizeCost: per capacity class (distinct room capacities,
    // ascending), Fenwick trees over the dense favorite-count rank storing
    // talk counts and slot-duration sums.
    int capDim_ = 0;                         // K distinct capacities
    int favDim_ = 0;                         // F distinct favoriteCounts
    std::vector<int> capVal_;                // class -> capacity
    std::vector<int> capCls_;                // room -> class
    std::vector<int> favRank_;               // talk -> 1-based rank
    std::vector<int> favCntBit_;             // K x (F + 1)
    std::vector<std::int64_t> favDurBit_;    // K x (F + 1)
    std::vector<int> capTotalCnt_;           // K
    std::vector<std::int64_t> capTotalDur_;  // K

    // crowdControlRiskCost occupancy: risk>0 talks per timeslot.
    std::vector<int> crowdCnt_;
    // speakerMakespanCost: assigned-talk counts per (speaker, dense day).
    std::vector<int> speakerDayCnt_;

    // Adds sign x the pairwise units of talk i at (slot, room) against every
    // OTHER assigned talk, read from the aggregates (which must not contain
    // i at call time).
    void addPairUnits(int talk, int slot, int room, std::int64_t sign);
    // Adds (sign=+1) / removes (sign=-1) talk i at (slot, room) to/from the
    // aggregates.
    void applyAggregates(int talk, int slot, int room, int sign);
    void addUnaryUnits(int talk, int slot, int room, std::int64_t sign);
    // crowdControlRiskCost slot units under a counter change (f(k) = k >= 3 ?
    // k * slotDur : 0).
    void applyCrowdDelta(int slot, int newCount, int oldCount);
    // The talk's speakers' makespan units around one day-counter change.
    void applySpeakerDays(int talk, int slot, int sign);
    std::int64_t makespanUnitsOf(int speaker) const;

    // Fenwick helpers over the flattened per-class trees.
    void favAdd(int capClass, int rank, int cnt, std::int64_t dur);
    // Sum of counts / durations with rank <= the given rank.
    void favPrefix(int capClass, int rank, int& cnt, std::int64_t& dur) const;
};

}  // namespace cs

#endif  // CS_SCORE_CALCULATION_TALLIES_HPP
