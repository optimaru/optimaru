// The default score counted from nothing, pair by pair, without the tallies and the components. A
// constraint that is on by default has its term here too.
#ifndef CS_TEST_REFERENCE_HPP
#define CS_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstdint>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/score/calculation/tallies.hpp"

namespace cs::reference {

// A component's default weight, which must be whole and on the level it is added to.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t wholeWeight() {
    static_assert(Component::kDefaultLevel == kLevel, "summed into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight, "the weight is not whole");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = wholeWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kSoftWeight = wholeWeight<Component, optimaru::Level::Soft>();

inline std::int64_t hardTotal(const Breakdown& b) {
    return kHardWeight<TalkTypeIncompatibilityCost> * b.talkTypeIncompatibilityCost +
           kHardWeight<RoomUnavailabilityCost> * b.roomUnavailabilityCost +
           kHardWeight<RoomConflictCost> * b.roomConflictCost +
           kHardWeight<SpeakerUnavailabilityCost> * b.speakerUnavailabilityCost +
           kHardWeight<SpeakerConflictCost> * b.speakerConflictCost +
           kHardWeight<TalkPrerequisiteTalksCost> * b.talkPrerequisiteTalksCost +
           kHardWeight<TalkMutuallyExclusiveTalksTagsCost> * b.talkMutuallyExclusiveTalksTagsCost +
           kHardWeight<ConsecutiveTalksPauseCost> * b.consecutiveTalksPauseCost +
           kHardWeight<CrowdControlRiskCost> * b.crowdControlRiskCost +
           kHardWeight<SpeakerRequiredTimeslotTagsCost> * b.speakerRequiredTimeslotTagsCost +
           kHardWeight<SpeakerProhibitedTimeslotTagsCost> * b.speakerProhibitedTimeslotTagsCost +
           kHardWeight<TalkRequiredTimeslotTagsCost> * b.talkRequiredTimeslotTagsCost +
           kHardWeight<TalkProhibitedTimeslotTagsCost> * b.talkProhibitedTimeslotTagsCost +
           kHardWeight<SpeakerRequiredRoomTagsCost> * b.speakerRequiredRoomTagsCost +
           kHardWeight<SpeakerProhibitedRoomTagsCost> * b.speakerProhibitedRoomTagsCost +
           kHardWeight<TalkRequiredRoomTagsCost> * b.talkRequiredRoomTagsCost +
           kHardWeight<TalkProhibitedRoomTagsCost> * b.talkProhibitedRoomTagsCost;
}

inline std::int64_t softPenaltyTotal(const Breakdown& b) {
    return kSoftWeight<ThemeTrackConflictCost> * b.themeTrackConflictCost +
           kSoftWeight<ThemeTrackRoomChangeCost> * b.themeTrackRoomChangeCost +
           kSoftWeight<SectorConflictCost> * b.sectorConflictCost +
           kSoftWeight<AudienceTypeThemeTrackConflictCost> * b.audienceTypeThemeTrackConflictCost +
           kSoftWeight<ContentAudienceLevelFlowViolationCost> *
                   b.contentAudienceLevelFlowViolationCost +
           kSoftWeight<ContentConflictCost> * b.contentConflictCost +
           kSoftWeight<DifferentDayTalksCost> * b.differentDayTalksCost +
           kSoftWeight<PopularTalksRoomSizeCost> * b.popularTalksRoomSizeCost +
           kSoftWeight<SpeakerPreferredTimeslotTagsCost> * b.speakerPreferredTimeslotTagsCost +
           kSoftWeight<SpeakerUndesiredTimeslotTagsCost> * b.speakerUndesiredTimeslotTagsCost +
           kSoftWeight<TalkPreferredTimeslotTagsCost> * b.talkPreferredTimeslotTagsCost +
           kSoftWeight<TalkUndesiredTimeslotTagsCost> * b.talkUndesiredTimeslotTagsCost +
           kSoftWeight<SpeakerPreferredRoomTagsCost> * b.speakerPreferredRoomTagsCost +
           kSoftWeight<SpeakerUndesiredRoomTagsCost> * b.speakerUndesiredRoomTagsCost +
           kSoftWeight<TalkPreferredRoomTagsCost> * b.talkPreferredRoomTagsCost +
           kSoftWeight<TalkUndesiredRoomTagsCost> * b.talkUndesiredRoomTagsCost +
           kSoftWeight<SpeakerMakespanCost> * b.speakerMakespanCost;
}

inline std::int64_t softRewardTotal(const Breakdown& b) {
    return kSoftWeight<AudienceTypeDiversityCost> * b.audienceTypeDiversityCost +
           kSoftWeight<AudienceLevelDiversityCost> * b.audienceLevelDiversityCost +
           kSoftWeight<LanguageDiversityCost> * b.languageDiversityCost;
}

// The size of the intersection of two sorted id lists.
inline int overlappingCount(const std::vector<int>& left, const std::vector<int>& right) {
    int count = 0;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < left.size() && j < right.size()) {
        if (left[i] < right[j])
            ++i;
        else if (right[j] < left[i])
            ++j;
        else {
            ++count;
            ++i;
            ++j;
        }
    }
    return count;
}

inline int missingCount(const std::vector<int>& required, const std::vector<int>& available) {
    return static_cast<int>(required.size()) - overlappingCount(required, available);
}

inline std::int64_t overlapMinutes(const ConferenceSchedule& s, int slotA, int slotB) {
    const std::int64_t lo = std::max(s.slotStart[slotA], s.slotStart[slotB]);
    const std::int64_t hi = std::min(s.slotEnd[slotA], s.slotEnd[slotB]);
    return hi > lo ? hi - lo : 0;
}

// Whether two slots leave a pause of pauseInMinutes. Overlapping slots do not; slots on
// different days always do.
inline bool pauseExists(const ConferenceSchedule& s, int slotA, int slotB, int pauseInMinutes) {
    if (slotA == slotB || overlapMinutes(s, slotA, slotB) > 0) return false;
    if (s.slotDay[slotA] != s.slotDay[slotB]) return true;
    const std::int64_t gap = s.slotStart[slotA] >= s.slotEnd[slotB]
                                     ? s.slotStart[slotA] - s.slotEnd[slotB]
                                     : s.slotStart[slotB] - s.slotEnd[slotA];
    return gap >= pauseInMinutes;
}

// The totals the tallies keep. `schedule` must be prepared.
inline Breakdown count(const ConferenceSchedule& schedule) {
    Breakdown b;
    const int slotCount = schedule.timeslotCount();
    const int talkCount = schedule.talkCount();
    const int speakerCount = static_cast<int>(schedule.speakers.size());
    const int pause = schedule.minimumConsecutiveTalksPauseInMinutes;

    // Risky talks per timeslot, and each speaker's first and last day.
    std::vector<int> crowdCnt(slotCount, 0);
    std::vector<std::int64_t> speakerMinDay(speakerCount, 0);
    std::vector<std::int64_t> speakerMaxDay(speakerCount, 0);
    std::vector<char> speakerHasTalk(speakerCount, 0);

    for (int i = 0; i < talkCount; ++i) {
        const Talk& talk = schedule.talks[i];
        if (talk.slotRoom < 0) continue;  // unassigned: contributes nothing
        const int s = schedule.timeslotIndexOf(talk.slotRoom);
        const int r = schedule.roomIndexOf(talk.slotRoom);
        const std::int64_t dur = schedule.slotDur[s];

        if (!ScoreCalculator::typeAllowsSlot(schedule, talk.talkType, s))
            b.talkTypeIncompatibilityCost += std::max<std::int64_t>(dur, 1);
        if (!ScoreCalculator::typeAllowsRoom(schedule, talk.talkType, r))
            b.talkTypeIncompatibilityCost += std::max<std::int64_t>(dur, 1);

        if (ScoreCalculator::roomUnavailableAt(schedule, r, s)) b.roomUnavailabilityCost += dur;

        for (int k : schedule.talkSpeakersSorted[i]) {
            if (ScoreCalculator::speakerUnavailableAt(schedule, k, s))
                b.speakerUnavailabilityCost += dur;
        }

        const PreferenceTagIds& tp = schedule.talkPrefIds[i];
        const std::vector<int>& slotTags = schedule.slotTagIds[s];
        const std::vector<int>& roomTags = schedule.roomTagIds[r];
        b.talkRequiredTimeslotTagsCost += missingCount(tp.requiredTimeslot, slotTags) * dur;
        b.talkProhibitedTimeslotTagsCost += overlappingCount(tp.prohibitedTimeslot, slotTags) * dur;
        b.talkPreferredTimeslotTagsCost += missingCount(tp.preferredTimeslot, slotTags) * dur;
        b.talkUndesiredTimeslotTagsCost += overlappingCount(tp.undesiredTimeslot, slotTags) * dur;
        b.talkRequiredRoomTagsCost += missingCount(tp.requiredRoom, roomTags) * dur;
        b.talkProhibitedRoomTagsCost += overlappingCount(tp.prohibitedRoom, roomTags) * dur;
        b.talkPreferredRoomTagsCost += missingCount(tp.preferredRoom, roomTags) * dur;
        b.talkUndesiredRoomTagsCost += overlappingCount(tp.undesiredRoom, roomTags) * dur;
        for (int k : talk.speakers) {
            const PreferenceTagIds& sp = schedule.speakerPrefIds[k];
            b.speakerRequiredTimeslotTagsCost += missingCount(sp.requiredTimeslot, slotTags) * dur;
            b.speakerProhibitedTimeslotTagsCost +=
                    overlappingCount(sp.prohibitedTimeslot, slotTags) * dur;
            b.speakerPreferredTimeslotTagsCost +=
                    missingCount(sp.preferredTimeslot, slotTags) * dur;
            b.speakerUndesiredTimeslotTagsCost +=
                    overlappingCount(sp.undesiredTimeslot, slotTags) * dur;
            b.speakerRequiredRoomTagsCost += missingCount(sp.requiredRoom, roomTags) * dur;
            b.speakerProhibitedRoomTagsCost += overlappingCount(sp.prohibitedRoom, roomTags) * dur;
            b.speakerPreferredRoomTagsCost += missingCount(sp.preferredRoom, roomTags) * dur;
            b.speakerUndesiredRoomTagsCost += overlappingCount(sp.undesiredRoom, roomTags) * dur;
        }

        if (talk.crowdControlRisk > 0) ++crowdCnt[s];

        const std::int64_t day = schedule.slotDay[s];
        for (int k : talk.speakers) {
            if (!speakerHasTalk[k]) {
                speakerHasTalk[k] = 1;
                speakerMinDay[k] = day;
                speakerMaxDay[k] = day;
            } else {
                speakerMinDay[k] = std::min(speakerMinDay[k], day);
                speakerMaxDay[k] = std::max(speakerMaxDay[k], day);
            }
        }
    }

    for (int i = 0; i < talkCount; ++i) {
        const Talk& talk = schedule.talks[i];
        if (talk.slotRoom < 0 || talk.crowdControlRisk <= 0) continue;
        const int s = schedule.timeslotIndexOf(talk.slotRoom);
        if (crowdCnt[s] >= 3) b.crowdControlRiskCost += schedule.slotDur[s];
    }

    // 480 minutes for each day beyond the second.
    for (int k = 0; k < speakerCount; ++k) {
        if (!speakerHasTalk[k]) continue;
        const std::int64_t span = speakerMaxDay[k] - speakerMinDay[k];
        if (span > 1) b.speakerMakespanCost += (span - 1) * 8 * 60;
    }

    for (int i = 0; i < talkCount; ++i) {
        const Talk& a = schedule.talks[i];
        if (a.slotRoom < 0) continue;
        const int sa = schedule.timeslotIndexOf(a.slotRoom);
        const int ra = schedule.roomIndexOf(a.slotRoom);
        for (int j = i + 1; j < talkCount; ++j) {
            const Talk& c = schedule.talks[j];
            if (c.slotRoom < 0) continue;
            const int sb = schedule.timeslotIndexOf(c.slotRoom);
            const int rb = schedule.roomIndexOf(c.slotRoom);
            const std::int64_t overlap = overlapMinutes(schedule, sa, sb);
            const std::int64_t combined = schedule.slotDur[sa] + schedule.slotDur[sb];
            const bool sameSlot = sa == sb;
            const bool sameDay = schedule.slotDay[sa] == schedule.slotDay[sb];

            const int themes = overlappingCount(schedule.talkThemeIds[i], schedule.talkThemeIds[j]);
            const int sectors =
                    overlappingCount(schedule.talkSectorIds[i], schedule.talkSectorIds[j]);
            const int audiences =
                    overlappingCount(schedule.talkAudienceIds[i], schedule.talkAudienceIds[j]);
            const int contents =
                    overlappingCount(schedule.talkContentIds[i], schedule.talkContentIds[j]);

            if (overlap > 0) {
                if (ra == rb) b.roomConflictCost += overlap;
                const int shared = overlappingCount(schedule.talkSpeakersSorted[i],
                                                    schedule.talkSpeakersSorted[j]);
                if (shared > 0) b.speakerConflictCost += shared * overlap;
                const int mutex =
                        overlappingCount(schedule.talkMutexIds[i], schedule.talkMutexIds[j]);
                if (mutex > 0) b.talkMutuallyExclusiveTalksTagsCost += mutex * overlap;
                b.themeTrackConflictCost += themes * overlap;
                b.sectorConflictCost += sectors * overlap;
                b.audienceTypeThemeTrackConflictCost += overlap * themes * audiences;
                b.contentConflictCost += contents * overlap;
            }

            // Both orders: a prerequisite must end by the time the other talk starts.
            if (std::binary_search(schedule.talkPrereqSorted[j].begin(),
                                   schedule.talkPrereqSorted[j].end(), i) &&
                schedule.slotEnd[sa] > schedule.slotStart[sb])
                b.talkPrerequisiteTalksCost += combined;
            if (std::binary_search(schedule.talkPrereqSorted[i].begin(),
                                   schedule.talkPrereqSorted[i].end(), j) &&
                schedule.slotEnd[sb] > schedule.slotStart[sa])
                b.talkPrerequisiteTalksCost += combined;

            if (overlappingCount(schedule.talkSpeakersSorted[i], schedule.talkSpeakersSorted[j]) >
                        0 &&
                !pauseExists(schedule, sa, sb, pause))
                b.consecutiveTalksPauseCost += combined;

            if (sameDay && themes > 0 && ra != rb) b.themeTrackRoomChangeCost += themes * combined;

            if (sameSlot) {
                const std::int64_t slotDur = schedule.slotDur[sa];
                if (audiences > 0) b.audienceTypeDiversityCost += audiences * slotDur;
                if (a.audienceLevel != c.audienceLevel) b.audienceLevelDiversityCost += slotDur;
                if (schedule.talkLanguageId[i] != schedule.talkLanguageId[j])
                    b.languageDiversityCost += slotDur;
            }

            // Both orders.
            if (contents > 0) {
                if (a.audienceLevel < c.audienceLevel &&
                    schedule.slotEnd[sa] > schedule.slotStart[sb])
                    b.contentAudienceLevelFlowViolationCost += contents * combined;
                if (c.audienceLevel < a.audienceLevel &&
                    schedule.slotEnd[sb] > schedule.slotStart[sa])
                    b.contentAudienceLevelFlowViolationCost += contents * combined;
            }

            if (!sameDay && (contents > 0 || themes > 0))
                b.differentDayTalksCost += (contents + themes) * combined;

            // Both orders: the more popular talk is in the smaller room.
            if (a.favoriteCount < c.favoriteCount &&
                schedule.rooms[ra].capacity > schedule.rooms[rb].capacity)
                b.popularTalksRoomSizeCost += combined;
            if (c.favoriteCount < a.favoriteCount &&
                schedule.rooms[rb].capacity > schedule.rooms[ra].capacity)
                b.popularTalksRoomSizeCost += combined;
        }
    }

    return b;
}

// `schedule` must be prepared.
inline Score score(const ConferenceSchedule& schedule) {
    const Breakdown b = count(schedule);
    return Score{-hardTotal(b), static_cast<double>(softRewardTotal(b) - softPenaltyTotal(b))};
}

}  // namespace cs::reference

#endif  // CS_TEST_REFERENCE_HPP
