// The default score counted from nothing, without the components. A constraint that is on by
// default has its term here too.
#ifndef MS_TEST_REFERENCE_HPP
#define MS_TEST_REFERENCE_HPP

#include <cstdint>

#include "ms/constraints.hpp"
#include "ms/model/domain.hpp"
#include "ms/score/calculation/score_calculator.hpp"

namespace ms::reference {

// The raw cost of every constraint over the whole schedule. Each member has its constraint's
// registry name.
struct Breakdown {
    std::int64_t roomConflictCost = 0;                // overlap grains per room pair
    std::int64_t overtimeCost = 0;                    // sum of lastTimeGrainIndex
    std::int64_t requiredAttendanceConflictCost = 0;  // shared-required grains
    std::int64_t roomCapacityCost = 0;                // requiredCapacity - capacity
    std::int64_t dayCrossingCost = 0;                 // last grains on another day

    // Medium, folded into soft by kMediumFold.
    std::int64_t requiredAndPreferredAttendanceConflictCost = 0;
    std::int64_t preferredAttendanceConflictCost = 0;

    std::int64_t meetingEndTimeCost = 0;       // sum of lastTimeGrainIndex
    std::int64_t consecutiveMeetingsCost = 0;  // back-to-back pairs, no break
    std::int64_t meetingOverlapCost = 0;       // any-meeting overlap grains
    std::int64_t largerRoomCapacityCost = 0;   // capacity of larger rooms
    std::int64_t roomChangeCost = 0;           // attendee room switches
};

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
constexpr std::int64_t kMediumWeight = wholeWeight<Component, optimaru::Level::Medium>();
template <typename Component>
constexpr std::int64_t kSoftWeight = wholeWeight<Component, optimaru::Level::Soft>();

// The overlap of two intervals [start, end) of grain indices.
inline std::int64_t overlapGrains(int start1, int end1, int start2, int end2) {
    const int lo = start1 > start2 ? start1 : start2;
    const int hi = end1 < end2 ? end1 : end2;
    return hi > lo ? hi - lo : 0;
}

// By dayOfYear, then startingMinuteOfDay.
inline int compareTimeGrains(const TimeGrain& a, const TimeGrain& b) {
    if (a.dayOfYear != b.dayOfYear) return a.dayOfYear < b.dayOfYear ? -1 : 1;
    if (a.startingMinuteOfDay != b.startingMinuteOfDay)
        return a.startingMinuteOfDay < b.startingMinuteOfDay ? -1 : 1;
    return 0;
}

inline std::int64_t hardTotal(const Breakdown& b) {
    return kHardWeight<RoomConflictCost> * b.roomConflictCost +
           kHardWeight<OvertimeCost> * b.overtimeCost +
           kHardWeight<RequiredAttendanceConflictCost> * b.requiredAttendanceConflictCost +
           kHardWeight<RoomCapacityCost> * b.roomCapacityCost +
           kHardWeight<DayCrossingCost> * b.dayCrossingCost;
}

inline std::int64_t mediumTotal(const Breakdown& b) {
    return kMediumWeight<RequiredAndPreferredAttendanceConflictCost> *
                   b.requiredAndPreferredAttendanceConflictCost +
           kMediumWeight<PreferredAttendanceConflictCost> * b.preferredAttendanceConflictCost;
}

inline std::int64_t softTotal(const Breakdown& b) {
    return kSoftWeight<MeetingEndTimeCost> * b.meetingEndTimeCost +
           kSoftWeight<ConsecutiveMeetingsCost> * b.consecutiveMeetingsCost +
           kSoftWeight<MeetingOverlapCost> * b.meetingOverlapCost +
           kSoftWeight<LargerRoomCapacityCost> * b.largerRoomCapacityCost +
           kSoftWeight<RoomChangeCost> * b.roomChangeCost;
}

inline Breakdown count(MeetingSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    Breakdown b;
    const int assignmentCount = static_cast<int>(schedule.meetingAssignments.size());

    // Constraints on one meeting.
    for (const MeetingAssignment& assignment : schedule.meetingAssignments) {
        if (assignment.grainRoom < 0) continue;  // unassigned: contributes nothing
        const int pos = schedule.timeGrainPosOf(assignment.grainRoom);
        const int room = schedule.roomIndexOf(assignment.grainRoom);
        const Meeting& meeting = schedule.meetings[assignment.meeting];
        const int startIndex = schedule.timeGrains[pos].grainIndex;
        const int lastIndex = startIndex + meeting.durationInGrains - 1;
        const int lastOffset = lastIndex - schedule.grainIndexBase;

        if (schedule.grainCountAtOffset(lastOffset) == 0) b.overtimeCost += lastIndex;
        const int shortage =
                schedule.requiredCapacityOf[assignment.meeting] - schedule.rooms[room].capacity;
        if (shortage > 0) b.roomCapacityCost += shortage;
        // The grains at the last index on another day than the start.
        b.dayCrossingCost +=
                schedule.grainCountAtOffset(lastOffset) -
                schedule.grainCountAtOffsetOnDay(lastOffset, schedule.timeGrains[pos].dayOfYear);
        b.meetingEndTimeCost += lastIndex;
        b.largerRoomCapacityCost += schedule.largerRoomPenalty[room];
        // A person listed twice in one meeting conflicts over its whole duration.
        b.requiredAttendanceConflictCost +=
                schedule.selfRequiredPairs[assignment.meeting] * meeting.durationInGrains;
        b.preferredAttendanceConflictCost +=
                schedule.selfPreferredPairs[assignment.meeting] * meeting.durationInGrains;
        b.requiredAndPreferredAttendanceConflictCost +=
                schedule.selfRequiredPreferred[assignment.meeting] * meeting.durationInGrains;
    }

    // Pairs of meetings.
    for (int i = 0; i < assignmentCount; ++i) {
        const MeetingAssignment& left = schedule.meetingAssignments[i];
        if (left.grainRoom < 0) continue;
        const int startI = schedule.timeGrains[schedule.timeGrainPosOf(left.grainRoom)].grainIndex;
        const int durationI = schedule.meetings[left.meeting].durationInGrains;
        const int roomI = schedule.roomIndexOf(left.grainRoom);
        for (int j = i + 1; j < assignmentCount; ++j) {
            const MeetingAssignment& right = schedule.meetingAssignments[j];
            if (right.grainRoom < 0) continue;
            const int startJ =
                    schedule.timeGrains[schedule.timeGrainPosOf(right.grainRoom)].grainIndex;
            const int durationJ = schedule.meetings[right.meeting].durationInGrains;
            const std::int64_t overlap =
                    overlapGrains(startI, startI + durationI, startJ, startJ + durationJ);
            if (overlap > 0) {
                b.meetingOverlapCost += overlap;
                if (roomI == schedule.roomIndexOf(right.grainRoom)) b.roomConflictCost += overlap;
            }
            // At most one of the two can hold.
            if (startI + durationI == startJ) ++b.consecutiveMeetingsCost;
            if (startJ + durationJ == startI) ++b.consecutiveMeetingsCost;
        }
    }

    // Pairs of meetings with an attendee in common.
    for (const ConflictArc& arc : schedule.conflictArcs) {
        const int i = schedule.assignmentOfMeeting[arc.meeting1];
        const int j = schedule.assignmentOfMeeting[arc.meeting2];
        if (i < 0 || j < 0) continue;
        const MeetingAssignment& left = schedule.meetingAssignments[i];
        const MeetingAssignment& right = schedule.meetingAssignments[j];
        if (left.grainRoom < 0 || right.grainRoom < 0) continue;
        const int posI = schedule.timeGrainPosOf(left.grainRoom);
        const int posJ = schedule.timeGrainPosOf(right.grainRoom);
        const int startI = schedule.timeGrains[posI].grainIndex;
        const int startJ = schedule.timeGrains[posJ].grainIndex;
        const int durationI = schedule.meetings[arc.meeting1].durationInGrains;
        const int durationJ = schedule.meetings[arc.meeting2].durationInGrains;
        const std::int64_t overlap =
                overlapGrains(startI, startI + durationI, startJ, startJ + durationJ);
        if (overlap > 0) {
            b.requiredAttendanceConflictCost += arc.requiredWeight * overlap;
            b.preferredAttendanceConflictCost += arc.preferredWeight * overlap;
            b.requiredAndPreferredAttendanceConflictCost +=
                    (arc.reqPrefForward + arc.reqPrefReverse) * overlap;
        }
        // The later meeting starts at most 2 grains after the earlier one ends, in another room.
        // Meetings that start together have no order and cost nothing.
        if (schedule.roomIndexOf(left.grainRoom) != schedule.roomIndexOf(right.grainRoom)) {
            const int order =
                    compareTimeGrains(schedule.timeGrains[posI], schedule.timeGrains[posJ]);
            if (order != 0) {
                const int firstStart = order < 0 ? startI : startJ;
                const int firstDuration = order < 0 ? durationI : durationJ;
                const int secondStart = order < 0 ? startJ : startI;
                if (secondStart - firstDuration - firstStart <= 2)
                    b.roomChangeCost += arc.attendanceWeight;
            }
        }
    }
    return b;
}

// Medium is folded into soft with kMediumFold.
inline Score score(MeetingSchedule& schedule) {
    const Breakdown b = count(schedule);
    return kMediumFold.to_engine(-hardTotal(b), -static_cast<double>(mediumTotal(b)),
                                 -static_cast<double>(softTotal(b)));
}

}  // namespace ms::reference

#endif  // MS_TEST_REFERENCE_HPP
