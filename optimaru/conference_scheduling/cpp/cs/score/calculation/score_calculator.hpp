#ifndef CS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define CS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "cs/model/domain.hpp"

namespace cs {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in schedule.score too. Unassigned
    // talks contribute nothing.
    static Score score(ConferenceSchedule& schedule);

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
