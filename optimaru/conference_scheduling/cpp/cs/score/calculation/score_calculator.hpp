#ifndef CS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define CS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "cs/model/domain.hpp"

namespace cs {

// The raw units of every constraint over the whole schedule. Each member has its constraint's
// registry name. All are positive, the rewards too: their components negate them.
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

    // The totals at the components' default weights.
    std::int64_t hardTotal() const;
    std::int64_t softPenaltyTotal() const;
    std::int64_t softRewardTotal() const;
    Score toScore() const {
        return Score{-hardTotal(), static_cast<double>(softRewardTotal() - softPenaltyTotal())};
    }
};

// The conference-scheduling score as one full recompute, the reference for the tallies. Unassigned
// talks contribute nothing. The formulas are at the components (cs/score/constraint/).
class ScoreCalculator {
public:
    static Score score(ConferenceSchedule& schedule);
    static Breakdown computeBreakdown(ConferenceSchedule& schedule);

    // The same on a schedule that is already prepared; undefined on another.
    static Breakdown breakdownOfPrepared(const ConferenceSchedule& schedule);

    // Checks the schedule, turns tags and languages into ids and fills the tables of
    // ConferenceSchedule. Runs once per schedule and must run before scoring.
    static void prepare(ConferenceSchedule& schedule);

    // The size of the intersection of two sorted id lists.
    static int overlappingCount(const std::vector<int>& left, const std::vector<int>& right);
    static int missingCount(const std::vector<int>& required, const std::vector<int>& available);

    static std::int64_t overlapMinutes(const ConferenceSchedule& s, int slotA, int slotB) {
        const std::int64_t lo = std::max(s.slotStart[slotA], s.slotStart[slotB]);
        const std::int64_t hi = std::min(s.slotEnd[slotA], s.slotEnd[slotB]);
        return hi > lo ? hi - lo : 0;
    }

    // Whether two slots leave a pause of pauseInMinutes. Overlapping slots do not; slots on
    // different days always do.
    static bool pauseExists(const ConferenceSchedule& s, int slotA, int slotB, int pauseInMinutes) {
        if (slotA == slotB || overlapMinutes(s, slotA, slotB) > 0) return false;
        if (s.slotDay[slotA] != s.slotDay[slotB]) return true;
        const std::int64_t gap = s.slotStart[slotA] >= s.slotEnd[slotB]
                                         ? s.slotStart[slotA] - s.slotEnd[slotB]
                                         : s.slotStart[slotB] - s.slotEnd[slotA];
        return gap >= pauseInMinutes;
    }

    static bool typeAllowsSlot(const ConferenceSchedule& s, int talkType, int slot) {
        return s.typeSlotAllowed[static_cast<std::size_t>(talkType) * s.timeslotCount() + slot] !=
               0;
    }
    static bool typeAllowsRoom(const ConferenceSchedule& s, int talkType, int room) {
        return s.typeRoomAllowed[static_cast<std::size_t>(talkType) * s.roomCount() + room] != 0;
    }
    static bool roomUnavailableAt(const ConferenceSchedule& s, int room, int slot) {
        return s.roomUnavailableFlat[static_cast<std::size_t>(room) * s.timeslotCount() + slot] !=
               0;
    }
    static bool speakerUnavailableAt(const ConferenceSchedule& s, int speaker, int slot) {
        return s.speakerUnavailableFlat[static_cast<std::size_t>(speaker) * s.timeslotCount() +
                                        slot] != 0;
    }
};

}  // namespace cs

#endif  // CS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
