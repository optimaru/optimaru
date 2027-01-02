#ifndef CS_SCORE_CALCULATION_TALLIES_HPP
#define CS_SCORE_CALCULATION_TALLIES_HPP

#include <cstdint>
#include <vector>

#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"

namespace cs {

// What the tallies count: one raw total per constraint that reads them, with its registry name. All
// are positive, the rewards too: their components negate them.
struct Breakdown {
    // Hard. The formulas are at the components (cs/score/constraint/).
    std::int64_t talkTypeIncompatibilityCost = 0;         // max(duration, 1), slot and room
    std::int64_t roomUnavailabilityCost = 0;              // duration
    std::int64_t roomConflictCost = 0;                    // overlap minutes
    std::int64_t speakerUnavailabilityCost = 0;           // duration per speaker
    std::int64_t speakerConflictCost = 0;                 // overlap minutes per shared speaker
    std::int64_t talkPrerequisiteTalksCost = 0;           // combined duration
    std::int64_t talkMutuallyExclusiveTalksTagsCost = 0;  // tags x overlap
    std::int64_t consecutiveTalksPauseCost = 0;           // combined duration
    std::int64_t crowdControlRiskCost = 0;                // duration
    std::int64_t speakerRequiredTimeslotTagsCost = 0;     // missing x duration
    std::int64_t speakerProhibitedTimeslotTagsCost = 0;   // prevailing x minutes
    std::int64_t talkRequiredTimeslotTagsCost = 0;
    std::int64_t talkProhibitedTimeslotTagsCost = 0;
    std::int64_t speakerRequiredRoomTagsCost = 0;
    std::int64_t speakerProhibitedRoomTagsCost = 0;
    std::int64_t talkRequiredRoomTagsCost = 0;
    std::int64_t talkProhibitedRoomTagsCost = 0;

    // Soft penalties.
    std::int64_t themeTrackConflictCost = 0;                 // themes x overlap
    std::int64_t themeTrackRoomChangeCost = 0;               // themes x combined duration
    std::int64_t sectorConflictCost = 0;                     // sectors x overlap
    std::int64_t audienceTypeThemeTrackConflictCost = 0;     // th x aud x overlap
    std::int64_t contentAudienceLevelFlowViolationCost = 0;  // content x comb.
    std::int64_t contentConflictCost = 0;                    // content x overlap
    std::int64_t differentDayTalksCost = 0;                  // (themes + content) x combined
    std::int64_t popularTalksRoomSizeCost = 0;               // combined duration
    std::int64_t speakerPreferredTimeslotTagsCost = 0;       // missing x duration
    std::int64_t speakerUndesiredTimeslotTagsCost = 0;       // prevailing x duration
    std::int64_t talkPreferredTimeslotTagsCost = 0;
    std::int64_t talkUndesiredTimeslotTagsCost = 0;
    std::int64_t speakerPreferredRoomTagsCost = 0;
    std::int64_t speakerUndesiredRoomTagsCost = 0;
    std::int64_t talkPreferredRoomTagsCost = 0;
    std::int64_t talkUndesiredRoomTagsCost = 0;
    std::int64_t speakerMakespanCost = 0;  // (day span - 1) x 8h per speaker

    // Soft rewards.
    std::int64_t audienceTypeDiversityCost = 0;   // audiences x slot duration
    std::int64_t audienceLevelDiversityCost = 0;  // slot duration
    std::int64_t languageDiversityCost = 0;       // slot duration
};

// Keeps the totals of a Breakdown up to date as talks join and leave cells. All sums are integers,
// so they equal a count from nothing exactly (cs_test.cpp checks every one).
//
//   - One talk (tags, availability, type): tag counts per (talk, slot) and per (talk, room), built
//     by reset. O(1).
//   - Pairs: counts per slot and tag of the other talks, O(slots x tags of the talk). Popularity
//     uses Fenwick trees over the favorite ranks. Shared speakers and prerequisites walk short
//     lists.
//   - Crowd risk: a counter per slot. Speaker makespan: day counters per speaker.
class ConferenceTallies {
public:
    // Builds the tables for a prepared schedule and inserts every assigned talk. `schedule` must
    // outlive the tallies.
    void reset(const ConferenceSchedule& schedule);
    // `talk` joins `slotRoom`, leaving first the value it holds; retract leaves the value it holds,
    // if any. retract does not check which value that is: compare valueOf first.
    void insert(int talk, int slotRoom);
    void retract(int talk);

    const Breakdown& breakdown() const { return breakdown_; }
    int valueOf(int talk) const { return assign_[talk]; }

    // Whether the talk's cell visibly breaks a hard constraint: type, required or prohibited tags,
    // availability, or a shared (slot, room) cell. O(1). A bias for the search, so conflicts across
    // cells are not checked.
    bool isHotTalk(int talk) const;

private:
    // One count per tag constraint, for one talk in one timeslot or room.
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

    std::vector<TagCounts> slotTags_;  // talk x slot
    std::vector<TagCounts> roomTags_;  // talk x room
    std::vector<int> unavailSpkCnt_;   // talk x slot: unavailable speakers
    std::vector<char> slotCompat_;     // talk x slot
    std::vector<char> roomCompat_;     // talk x room

    // Tag ids per family, 0..size-1.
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

    std::vector<std::vector<int>> spkTalks_;   // speaker -> talks
    std::vector<std::vector<int>> prereqRev_;  // i -> talks that require i
    std::vector<std::uint64_t> seen_;          // epoch stamps, per talk
    std::uint64_t epoch_ = 0;

    // Counts of the assigned talks.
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

    // popularTalksRoomSizeCost: per distinct room capacity (ascending), Fenwick trees over the
    // favorite ranks with talk counts and duration sums.
    int capDim_ = 0;                         // K distinct capacities
    int favDim_ = 0;                         // F distinct favoriteCounts
    std::vector<int> capVal_;                // class -> capacity
    std::vector<int> capCls_;                // room -> class
    std::vector<int> favRank_;               // talk -> 1-based rank
    std::vector<int> favCntBit_;             // K x (F + 1)
    std::vector<std::int64_t> favDurBit_;    // K x (F + 1)
    std::vector<int> capTotalCnt_;           // K
    std::vector<std::int64_t> capTotalDur_;  // K

    // Talks with risk > 0 per timeslot.
    std::vector<int> crowdCnt_;
    // Assigned talks per (speaker, day).
    std::vector<int> speakerDayCnt_;

    // Adds sign x the pair units of `talk` at (slot, room) against the other assigned talks. The
    // counts must not contain `talk`.
    void addPairUnits(int talk, int slot, int room, std::int64_t sign);
    // Adds (sign = 1) or removes (sign = -1) `talk` in the counts.
    void applyAggregates(int talk, int slot, int room, int sign);
    void addUnaryUnits(int talk, int slot, int room, std::int64_t sign);
    // A slot with k risky talks costs k * its duration when k >= 3, else 0.
    void applyCrowdDelta(int slot, int newCount, int oldCount);
    void applySpeakerDays(int talk, int slot, int sign);
    std::int64_t makespanUnitsOf(int speaker) const;

    // One of the Fenwick trees above.
    void favAdd(int capClass, int rank, int cnt, std::int64_t dur);
    // Sums over the ranks <= `rank`.
    void favPrefix(int capClass, int rank, int& cnt, std::int64_t& dur) const;
};

}  // namespace cs

#endif  // CS_SCORE_CALCULATION_TALLIES_HPP
