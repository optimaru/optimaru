#include "ms/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ms/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/utils/value_range.hpp"

namespace ms {

namespace {

std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

// How often one person is required and preferred in one meeting.
struct PersonMeetingEntry {
    int meeting = 0;
    int required = 0;
    int preferred = 0;
};

}  // namespace

void ScoreCalculator::prepare(MeetingSchedule& schedule) {
    if (schedule.prepared) return;

    optimaru::require_unique_ids(schedule.people, "person");
    optimaru::require_unique_ids(schedule.timeGrains, "time grain");
    optimaru::require_unique_ids(schedule.rooms, "room");
    optimaru::require_unique_ids(schedule.meetings, "meeting");
    optimaru::require_unique_ids(schedule.meetingAssignments, "meeting assignment");
    optimaru::require_values_in_range(schedule.meetingAssignments, &MeetingAssignment::grainRoom,
                                      schedule.grainRoomCount(), "meeting assignment",
                                      "grain_room");

    const int personCount = static_cast<int>(schedule.people.size());
    const int meetingCount = static_cast<int>(schedule.meetings.size());

    for (const Meeting& meeting : schedule.meetings) {
        if (meeting.durationInGrains < 1) {
            throw std::invalid_argument("meeting " + meeting.id +
                                        ": durationInGrains must be >= 1");
        }
        for (int person : meeting.requiredAttendees) {
            if (person < 0 || person >= personCount)
                throw std::invalid_argument("meeting " + meeting.id +
                                            ": required attendee index out of range");
        }
        for (int person : meeting.preferredAttendees) {
            if (person < 0 || person >= personCount)
                throw std::invalid_argument("meeting " + meeting.id +
                                            ": preferred attendee index out of range");
        }
    }
    // overtimeCost charges the last grain index, so a negative index would be a reward.
    for (const TimeGrain& grain : schedule.timeGrains) {
        if (grain.grainIndex < 0)
            throw std::invalid_argument("time grain " + grain.id + ": grainIndex must be >= 0");
    }
    schedule.assignmentOfMeeting.assign(meetingCount, -1);
    for (int i = 0; i < static_cast<int>(schedule.meetingAssignments.size()); ++i) {
        const MeetingAssignment& assignment = schedule.meetingAssignments[i];
        if (assignment.meeting < 0 || assignment.meeting >= meetingCount) {
            throw std::invalid_argument("assignment " + assignment.id +
                                        ": meeting index out of range");
        }
        if (schedule.assignmentOfMeeting[assignment.meeting] >= 0) {
            throw std::invalid_argument("meeting " + schedule.meetings[assignment.meeting].id +
                                        " has more than one MeetingAssignment (the model is 1:1)");
        }
        schedule.assignmentOfMeeting[assignment.meeting] = i;
    }

    schedule.maxDurationInGrains = 1;
    for (const Meeting& meeting : schedule.meetings) {
        schedule.maxDurationInGrains =
                std::max(schedule.maxDurationInGrains, meeting.durationInGrains);
    }
    int minIndex = 0;
    int maxIndex = -1;
    if (!schedule.timeGrains.empty()) {
        minIndex = schedule.timeGrains.front().grainIndex;
        maxIndex = schedule.timeGrains.front().grainIndex;
        for (const TimeGrain& grain : schedule.timeGrains) {
            minIndex = std::min(minIndex, grain.grainIndex);
            maxIndex = std::max(maxIndex, grain.grainIndex);
        }
    }
    schedule.grainIndexBase = minIndex;
    schedule.occupancySpan = (maxIndex - minIndex + 1) + schedule.maxDurationInGrains;
    schedule.grainDaysAtOffset.assign(schedule.occupancySpan, {});
    for (const TimeGrain& grain : schedule.timeGrains) {
        schedule.grainDaysAtOffset[grain.grainIndex - minIndex].push_back(grain.dayOfYear);
    }

    const int roomCount = schedule.roomCount();
    schedule.largerRoomPenalty.assign(roomCount, 0);
    for (int r = 0; r < roomCount; ++r) {
        for (int other = 0; other < roomCount; ++other) {
            const int diff = schedule.rooms[other].capacity - schedule.rooms[r].capacity;
            if (diff > 0) schedule.largerRoomPenalty[r] += diff;
        }
    }

    schedule.requiredCapacityOf.assign(meetingCount, 0);
    for (int m = 0; m < meetingCount; ++m) {
        schedule.requiredCapacityOf[m] = schedule.meetings[m].requiredCapacity();
    }

    // The meetings of each person, then the attendance pairs of each two meetings. A person listed
    // twice counts twice, so the counts multiply.
    std::vector<std::vector<PersonMeetingEntry>> byPerson(personCount);
    for (int m = 0; m < meetingCount; ++m) {
        const Meeting& meeting = schedule.meetings[m];
        for (int person : meeting.requiredAttendees) {
            auto& entries = byPerson[person];
            if (entries.empty() || entries.back().meeting != m) entries.push_back({m, 0, 0});
            ++entries.back().required;
        }
        for (int person : meeting.preferredAttendees) {
            auto& entries = byPerson[person];
            if (entries.empty() || entries.back().meeting != m) entries.push_back({m, 0, 0});
            ++entries.back().preferred;
        }
    }
    schedule.selfRequiredPairs.assign(meetingCount, 0);
    schedule.selfPreferredPairs.assign(meetingCount, 0);
    schedule.selfRequiredPreferred.assign(meetingCount, 0);
    std::map<std::pair<int, int>, ConflictArc> arcByPair;
    for (const auto& entries : byPerson) {
        for (std::size_t a = 0; a < entries.size(); ++a) {
            const PersonMeetingEntry& e1 = entries[a];
            schedule.selfRequiredPairs[e1.meeting] += pairs(e1.required);
            schedule.selfPreferredPairs[e1.meeting] += pairs(e1.preferred);
            schedule.selfRequiredPreferred[e1.meeting] +=
                    static_cast<std::int64_t>(e1.required) * e1.preferred;
            for (std::size_t b = a + 1; b < entries.size(); ++b) {
                const PersonMeetingEntry& e2 = entries[b];
                const PersonMeetingEntry& lo = e1.meeting < e2.meeting ? e1 : e2;
                const PersonMeetingEntry& hi = e1.meeting < e2.meeting ? e2 : e1;
                ConflictArc& arc = arcByPair[{lo.meeting, hi.meeting}];
                arc.meeting1 = lo.meeting;
                arc.meeting2 = hi.meeting;
                arc.requiredWeight += static_cast<std::int64_t>(lo.required) * hi.required;
                arc.preferredWeight += static_cast<std::int64_t>(lo.preferred) * hi.preferred;
                arc.reqPrefForward += static_cast<std::int64_t>(lo.required) * hi.preferred;
                arc.reqPrefReverse += static_cast<std::int64_t>(hi.required) * lo.preferred;
                arc.attendanceWeight += static_cast<std::int64_t>(lo.required + lo.preferred) *
                                        (hi.required + hi.preferred);
            }
        }
    }
    schedule.conflictArcs.clear();
    schedule.conflictArcs.reserve(arcByPair.size());
    schedule.roomChangeNeighbors.assign(meetingCount, {});
    for (const auto& [key, arc] : arcByPair) {
        schedule.conflictArcs.push_back(arc);
        schedule.roomChangeNeighbors[arc.meeting1].push_back({arc.meeting2, arc.attendanceWeight});
        schedule.roomChangeNeighbors[arc.meeting2].push_back({arc.meeting1, arc.attendanceWeight});
    }

    schedule.prepared = true;
}

// kHardWeight / kMediumWeight / kSoftWeight check that each default weight is integral and on the
// level it is added to.
std::int64_t Breakdown::hardTotal() const {
    return kHardWeight<RoomConflictCost> * roomConflictCost +
           kHardWeight<OvertimeCost> * overtimeCost +
           kHardWeight<RequiredAttendanceConflictCost> * requiredAttendanceConflictCost +
           kHardWeight<RoomCapacityCost> * roomCapacityCost +
           kHardWeight<DayCrossingCost> * dayCrossingCost;
}

std::int64_t Breakdown::mediumTotal() const {
    return kMediumWeight<RequiredAndPreferredAttendanceConflictCost> *
                   requiredAndPreferredAttendanceConflictCost +
           kMediumWeight<PreferredAttendanceConflictCost> * preferredAttendanceConflictCost;
}

std::int64_t Breakdown::softTotal() const {
    return kSoftWeight<MeetingEndTimeCost> * meetingEndTimeCost +
           kSoftWeight<ConsecutiveMeetingsCost> * consecutiveMeetingsCost +
           kSoftWeight<MeetingOverlapCost> * meetingOverlapCost +
           kSoftWeight<LargerRoomCapacityCost> * largerRoomCapacityCost +
           kSoftWeight<RoomChangeCost> * roomChangeCost;
}

Breakdown ScoreCalculator::computeBreakdown(MeetingSchedule& schedule) {
    prepare(schedule);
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

Score ScoreCalculator::score(MeetingSchedule& schedule) {
    const Score score = toScore(computeBreakdown(schedule));
    schedule.score = score;
    return score;
}

}  // namespace ms
