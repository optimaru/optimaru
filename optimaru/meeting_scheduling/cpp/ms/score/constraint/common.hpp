#ifndef MS_SCORE_CONSTRAINT_COMMON_HPP
#define MS_SCORE_CONSTRAINT_COMMON_HPP

#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ms/model/domain.hpp"
#include "ms/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/occupancy_grid.hpp"

namespace ms {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The twelve meeting-scheduling constraints, one small component each on
// the engine's DecomposedObjective — an optional assembly path NEXT TO
// the monolithic MeetingSchedulingIncrementalScoreCalculator, which stays the
// tuned default fast path.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one composite grainRoom — a (starting time grain, room) cell; members
// are the meeting assignments placed there. Unassigned assignments
// (grainRoom == -1) belong to no unit and contribute nothing.
//
// Five constraints judge one assignment against its own cell and derive from
// PerAssignmentConstraint below, with an exact O(1) delta. The other seven
// compare assignments that are generally in DIFFERENT cells, so they run as
// GlobalConstraints. Three compare by time alone — meetings overlapping in
// time, sharing a room, running back to back — and read the counts of one
// shared context (GrainOccupancy). Four compare meetings that share an
// attendee and read the totals of another (AttendanceArcs), which tracks
// where each assignment currently sits and prices one placement against the
// meetings it shares attendees with, for all four in one walk of the arcs.
//
// The three attendance-conflict terms fold their same-meeting "self" term
// (a meeting whose attendee list lists someone twice conflicts with itself)
// into that marginal, so each constraint stays exactly one component.
//
// Names and defaults: every component is one `<Subject>Cost` struct in
// score/constraint/<subject>_cost.hpp whose registry name is the struct name with a
// lower-case first letter ("roomConflictCost"; Python sees it as
// room_conflict_cost). Its default level and weight are declared ONCE, as
// `kDefaultLevel` / `kDefaultWeight`; the constructor takes the weight first
// and defaults it to kDefaultWeight. constraint_info() and the CP-SAT
// reference read them from there, and the monolithic calculators read the
// same constants (score_calculator.cpp / incremental_calculator.cpp).
//
// Score levels: hard, medium and soft. This domain
// keeps the engine's Score and declares how its medium level folds
// into soft ONCE, in domain.hpp (kMediumFold = into_soft(kMediumScale = 1e6),
// registered through optimaru::MediumFoldOf<MeetingSchedule>). The two medium
// components are `Level::Medium` at weight 1 in medium units, the decomposed
// calculator keeps a separate medium accumulator and folds it with that
// constant; the soft ones carry the x 1 / x 100 / x 10 factors.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/extending.md. An assembly of all twelve components at
// their default weights scores bit-for-bit like ScoreCalculator::score.
//
// The level and the weight of each component are DEFAULTS — assembly-time
// metadata, not part of the cost. Override them per instance through the
// assembly's knob setters (`weight` / `level` (or its `hard` / `soft`
// shorthands) / `exponent` / `offset` / `clip`) or the validated
// `set_weight` / `set_level` / `set_exponent` / `set_offset` of the component
// (`component->set_level(optimaru::Level::Medium)`). Any component may take
// any of the three levels. A medium component moved to hard costs 1 hard per
// raw unit, moved to soft 1 soft per raw unit (outside the fold); an explicit
// weight stays in units of the level in effect.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (the solve() overload and the monolithic path both call it).

using DecomposedCalculator = optimaru::DecomposedObjective<MeetingSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<MeetingSchedule>;
using MsUnitConstraint = optimaru::UnitConstraint<MeetingSchedule>;

// A component's kDefaultWeight as an exact integer, for the monolithic
// calculators (Breakdown's weighted totals and the incremental calculator),
// which are the default assembly computed in int64. Fails to compile if a
// default weight stops being integral or if a component leaves the level the
// monolith sums it into.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t monolithicWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the monolithic calculators sum this constraint into "
                  "another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the monolithic calculators assume integral default "
                  "weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = monolithicWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kMediumWeight = monolithicWeight<Component, optimaru::Level::Medium>();
template <typename Component>
constexpr std::int64_t kSoftWeight = monolithicWeight<Component, optimaru::Level::Soft>();

namespace detail {

inline void requirePrepared(const MeetingSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "ms constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

// The grain-index interval [start, end) an assignment occupies when placed in
// `unit` (a composite grainRoom).
inline void spanOf(const MeetingSchedule& schedule, int unit, int assignmentIndex, int& start,
                   int& end) {
    const int pos = schedule.timeGrainPosOf(unit);
    start = schedule.timeGrains[pos].grainIndex;
    end = start +
          schedule.meetings[schedule.meetingAssignments[assignmentIndex].meeting].durationInGrains;
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Per-assignment unit constraints
// ---------------------------------------------------------------------------
// Shared base of the five constraints that judge one assignment against its own
// cell: their cost is a sum of independent per-(assignment, cell) terms, so
// the subclass writes `assignmentCost` only and both the full re-cost and the
// exact O(1) delta follow from it.
struct PerAssignmentConstraint : MsUnitConstraint {
    using MsUnitConstraint::MsUnitConstraint;

    // The penalty units assignment `assignmentIndex` incurs in cell `unit`.
    virtual double assignmentCost(const MeetingSchedule& schedule, int unit,
                                  int assignmentIndex) const = 0;

    void on_reset(const MeetingSchedule& schedule) override { detail::requirePrepared(schedule); }
    double cost(const MeetingSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int assignmentIndex : members)
            total += assignmentCost(schedule, unit, assignmentIndex);
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const MeetingSchedule& schedule, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return assignmentCost(schedule, unit, entity);
    }
};

// ---------------------------------------------------------------------------
// Occupancy per grain
// ---------------------------------------------------------------------------
// The shared context of the three constraints that compare meetings by time alone,
// whatever their attendees (roomConflictCost, meetingOverlapCost,
// consecutiveMeetingsCost): how many placed meetings cover each grain offset
// of every room and of the calendar as a whole (the engine's OccupancyGrid),
// and how many start and end at each offset, kept from the joins and leaves
// the context hears itself, before the constraints. A placement moves each
// pair total by one pass over its own grains, or two reads for the
// back-to-back pairs, instead of a pass over every other assignment. The
// totals are what the components report.
class GrainOccupancy final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ms.grains";

    // Rebuilt once per calculator reset, from the assignments' current cells.
    void resetOnce(const MeetingSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        rooms_.reset(schedule.roomCount(), schedule.occupancySpan);
        calendar_.reset(1, schedule.occupancySpan);
        starts_.assign(static_cast<std::size_t>(schedule.occupancySpan) + 1, 0);
        ends_.assign(static_cast<std::size_t>(schedule.occupancySpan) + 1, 0);
        placed_.assign(schedule.meetingAssignments.size(), -1);
        roomPairs_ = 0;
        calendarPairs_ = 0;
        backToBack_ = 0;
        for (int index = 0; index < static_cast<int>(schedule.meetingAssignments.size()); ++index) {
            const int unit = schedule.meetingAssignments[index].grainRoom;
            if (unit >= 0) join(unit, index);
        }
    }

    bool hears_member_changes() const override { return true; }
    // A join first takes the assignment out of the cell it is counted in,
    // and a leave counts only while it is counted in that cell, so the order
    // in which a move's join and leave arrive does not matter.
    void on_member_changed(int unit, int assignmentIndex, bool joined) override {
        if (!joined) {
            if (placed_[assignmentIndex] == unit) leave(unit, assignmentIndex);
            return;
        }
        if (placed_[assignmentIndex] >= 0) leave(placed_[assignmentIndex], assignmentIndex);
        join(unit, assignmentIndex);
    }

    // Overlapping grains summed over the pairs of meetings in one room.
    std::int64_t roomPairs() const { return roomPairs_; }
    // Overlapping grains summed over every pair of meetings.
    std::int64_t calendarPairs() const { return calendarPairs_; }
    // The pairs of meetings where one ends at the grain the other starts.
    std::int64_t backToBack() const { return backToBack_; }

private:
    void runOf(int unit, int assignmentIndex, int& first, int& end) const {
        int start = 0;
        detail::spanOf(*schedule_, unit, assignmentIndex, start, end);
        first = start - schedule_->grainIndexBase;
        end -= schedule_->grainIndexBase;
    }
    void join(int unit, int assignmentIndex) {
        int first = 0;
        int end = 0;
        runOf(unit, assignmentIndex, first, end);
        roomPairs_ += rooms_.join(schedule_->roomIndexOf(unit), first, end);
        calendarPairs_ += calendar_.join(0, first, end);
        backToBack_ += ends_[first] + starts_[end];
        ++starts_[first];
        ++ends_[end];
        placed_[assignmentIndex] = unit;
    }
    void leave(int unit, int assignmentIndex) {
        int first = 0;
        int end = 0;
        runOf(unit, assignmentIndex, first, end);
        roomPairs_ -= rooms_.leave(schedule_->roomIndexOf(unit), first, end);
        calendarPairs_ -= calendar_.leave(0, first, end);
        --starts_[first];
        --ends_[end];
        backToBack_ -= ends_[first] + starts_[end];
        placed_[assignmentIndex] = -1;
    }

    const MeetingSchedule* schedule_ = nullptr;
    optimaru::OccupancyGrid rooms_;     // room x grain offset
    optimaru::OccupancyGrid calendar_;  // one row x grain offset
    std::vector<int> starts_;           // grain offset -> meetings starting there
    std::vector<int> ends_;             // grain offset -> meetings ending there (exclusive end)
    std::vector<int> placed_;           // assignment -> the cell it is counted in, or -1
    std::int64_t roomPairs_ = 0;
    std::int64_t calendarPairs_ = 0;
    std::int64_t backToBack_ = 0;
};

// Shared base of the three constraints whose whole cost is one GrainOccupancy total:
// the subclass names the total. The context hears every change, so the
// component is sent none (notified_through_context).
struct GrainOccupancyConstraint
    : optimaru::ContextGlobalConstraint<MeetingSchedule, GrainOccupancy> {
    using ContextGlobalConstraint::ContextGlobalConstraint;

    virtual std::int64_t total(const GrainOccupancy& grains) const = 0;
    double cost() const override { return static_cast<double>(total(context())); }
};

// ---------------------------------------------------------------------------
// Cross-cell pair constraints
// ---------------------------------------------------------------------------
// Shared base of the four constraints that compare two placed assignments through
// their attendees. It
// tracks where each assignment currently sits — the solution's own variable
// cannot be read for that, because on a leave notification it already holds
// the NEW value — and asks the subclass for the marginal of one placement
// against every other. Join adds the marginal before the placement is
// recorded, leave subtracts it after the placement is cleared, so the
// aggregate is exactly reversible.
struct AssignmentPairConstraint : optimaru::MemberChangeGlobalConstraint<MeetingSchedule> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;

    void reset(const MeetingSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(schedule);
        placed_.assign(schedule.meetingAssignments.size(), -1);
        total_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int assignmentIndex : members_per_unit[unit]) {
                total_ += marginal(schedule, assignmentIndex, static_cast<int>(unit));
                placed_[assignmentIndex] = static_cast<int>(unit);
            }
        }
    }

    void on_member_changed(const MeetingSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        if (joined) {
            total_ += marginal(schedule, entity, unit);
            placed_[entity] = unit;
            return;
        }
        placed_[entity] = -1;
        total_ -= marginal(schedule, entity, unit);
    }

    double cost() const override { return static_cast<double>(total_); }

protected:
    // The cell assignment `assignmentIndex` currently occupies, or -1 — never
    // including the assignment whose marginal is being computed.
    int placedUnit(int assignmentIndex) const { return placed_[assignmentIndex]; }

    // The pair terms `assignmentIndex` contributes when placed in `unit`,
    // against every OTHER currently placed assignment.
    virtual std::int64_t marginal(const MeetingSchedule& schedule, int assignmentIndex,
                                  int unit) const = 0;

private:
    std::vector<int> placed_;  // assignment -> its current cell, or -1
    std::int64_t total_ = 0;
};

// ---------------------------------------------------------------------------
// Attendance-arc constraints
// ---------------------------------------------------------------------------
// Base of a new constraint keyed by a shared attendee: it reads
// MeetingSchedule::conflictArcs (built by ScoreCalculator::prepare, one entry
// per meeting pair with at least one attendee in common) rather than every
// other assignment, so its marginal is O(arcs of this meeting). This base
// only builds the per-meeting index; the component writes its own marginal.
// The four built-in attendance constraints read AttendanceArcs below instead, which
// walks the arcs once for all of them.
struct AttendanceArcConstraint : AssignmentPairConstraint {
    using AssignmentPairConstraint::AssignmentPairConstraint;

    void reset(const MeetingSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        arcsByMeeting_.assign(schedule.meetings.size(), {});
        for (std::size_t i = 0; i < schedule.conflictArcs.size(); ++i) {
            const ConflictArc& arc = schedule.conflictArcs[i];
            arcsByMeeting_[arc.meeting1].push_back(static_cast<int>(i));
            if (arc.meeting2 != arc.meeting1)
                arcsByMeeting_[arc.meeting2].push_back(static_cast<int>(i));
        }
        AssignmentPairConstraint::reset(schedule, members_per_unit);
    }

protected:
    // The arcs touching `meeting`, each listed once.
    const std::vector<int>& arcsOf(int meeting) const { return arcsByMeeting_[meeting]; }

    // The other end of `arc` seen from `meeting`, resolved to its assignment
    // and current cell. Returns false when the partner is this meeting itself
    // or is not currently placed.
    bool partnerOf(const MeetingSchedule& schedule, const ConflictArc& arc, int meeting,
                   int& partnerAssignment, int& partnerUnit) const {
        const int partnerMeeting = arc.meeting1 == meeting ? arc.meeting2 : arc.meeting1;
        if (partnerMeeting == meeting) return false;
        partnerAssignment = schedule.assignmentOfMeeting[partnerMeeting];
        if (partnerAssignment < 0) return false;
        partnerUnit = placedUnit(partnerAssignment);
        return partnerUnit >= 0;
    }

private:
    std::vector<std::vector<int>> arcsByMeeting_;
};

// ---------------------------------------------------------------------------
// The four built-in attendance constraints, in one pass
// ---------------------------------------------------------------------------
// requiredAttendanceConflictCost, preferredAttendanceConflictCost,
// requiredAndPreferredAttendanceConflictCost and roomChangeCost walk the same
// arcs of the moved meeting and look up the same partners. One context hears
// every change and walks the arcs once for all four, so a move pays one walk
// however many of them are picked. Each term is the marginal its constraint wrote on
// AttendanceArcConstraint; a new constraint over shared attendees still derives from
// that base and walks the arcs itself.
class AttendanceArcs final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ms.arcs";

    enum Term : int { Required = 0, Preferred, RequiredAndPreferred, RoomChange, kTermCount };

    void resetOnce(const MeetingSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        arcsByMeeting_.assign(schedule.meetings.size(), {});
        for (std::size_t i = 0; i < schedule.conflictArcs.size(); ++i) {
            const ConflictArc& arc = schedule.conflictArcs[i];
            arcsByMeeting_[arc.meeting1].push_back(static_cast<int>(i));
            if (arc.meeting2 != arc.meeting1)
                arcsByMeeting_[arc.meeting2].push_back(static_cast<int>(i));
        }
        placed_.assign(schedule.meetingAssignments.size(), -1);
        totals_.fill(0);
        for (int index = 0; index < static_cast<int>(schedule.meetingAssignments.size()); ++index) {
            const int unit = schedule.meetingAssignments[index].grainRoom;
            if (unit >= 0) join(unit, index);
        }
    }

    bool hears_member_changes() const override { return true; }
    // Order-proof as GrainOccupancy: a join first takes the assignment out of
    // the cell it is counted in, a leave counts only from that cell.
    void on_member_changed(int unit, int assignmentIndex, bool joined) override {
        if (!joined) {
            if (placed_[assignmentIndex] == unit) leave(unit, assignmentIndex);
            return;
        }
        if (placed_[assignmentIndex] >= 0) leave(placed_[assignmentIndex], assignmentIndex);
        join(unit, assignmentIndex);
    }

    std::int64_t total(Term term) const { return totals_[term]; }

private:
    using Terms = std::array<std::int64_t, kTermCount>;

    void join(int unit, int assignmentIndex) {
        const Terms terms = marginal(unit, assignmentIndex);
        for (int t = 0; t < kTermCount; ++t) totals_[t] += terms[t];
        placed_[assignmentIndex] = unit;
    }
    void leave(int unit, int assignmentIndex) {
        placed_[assignmentIndex] = -1;
        const Terms terms = marginal(unit, assignmentIndex);
        for (int t = 0; t < kTermCount; ++t) totals_[t] -= terms[t];
    }

    // What `assignmentIndex` placed in `unit` adds to each term, against every
    // other placed meeting it shares an attendee with (never itself: its own
    // placement is not recorded while this runs).
    Terms marginal(int unit, int assignmentIndex) const {
        const MeetingSchedule& schedule = *schedule_;
        const int meeting = schedule.meetingAssignments[assignmentIndex].meeting;
        int start = 0;
        int end = 0;
        detail::spanOf(schedule, unit, assignmentIndex, start, end);
        const std::int64_t length = end - start;
        Terms terms{schedule.selfRequiredPairs[meeting] * length,
                    schedule.selfPreferredPairs[meeting] * length,
                    schedule.selfRequiredPreferred[meeting] * length, 0};
        const int room = schedule.roomIndexOf(unit);
        const TimeGrain& grain = schedule.timeGrains[schedule.timeGrainPosOf(unit)];
        for (int arcIndex : arcsByMeeting_[meeting]) {
            const ConflictArc& arc = schedule.conflictArcs[arcIndex];
            const int partnerMeeting = arc.meeting1 == meeting ? arc.meeting2 : arc.meeting1;
            if (partnerMeeting == meeting) continue;
            const int partnerAssignment = schedule.assignmentOfMeeting[partnerMeeting];
            if (partnerAssignment < 0) continue;
            const int partnerUnit = placed_[partnerAssignment];
            if (partnerUnit < 0) continue;
            int partnerStart = 0;
            int partnerEnd = 0;
            detail::spanOf(schedule, partnerUnit, partnerAssignment, partnerStart, partnerEnd);
            const std::int64_t overlap =
                    ScoreCalculator::overlapGrains(start, end, partnerStart, partnerEnd);
            terms[Required] += arc.requiredWeight * overlap;
            terms[Preferred] += arc.preferredWeight * overlap;
            terms[RequiredAndPreferred] += (arc.reqPrefForward + arc.reqPrefReverse) * overlap;
            if (arc.attendanceWeight == 0 || room == schedule.roomIndexOf(partnerUnit)) continue;
            const int order = ScoreCalculator::compareTimeGrains(
                    grain, schedule.timeGrains[schedule.timeGrainPosOf(partnerUnit)]);
            if (order == 0) continue;
            const int firstEnd = order < 0 ? end : partnerEnd;
            const int secondStart = order < 0 ? partnerStart : start;
            if (secondStart - firstEnd <= 2) terms[RoomChange] += arc.attendanceWeight;
        }
        return terms;
    }

    const MeetingSchedule* schedule_ = nullptr;
    std::vector<std::vector<int>> arcsByMeeting_;
    std::vector<int> placed_;  // assignment -> the cell it is counted in, or -1
    Terms totals_{};
};

// Shared base of the four built-in attendance constraints: the subclass names its
// AttendanceArcs term.
struct AttendanceTermConstraint
    : optimaru::ContextGlobalConstraint<MeetingSchedule, AttendanceArcs> {
    AttendanceTermConstraint(std::string name, double weight, optimaru::Level level,
                             AttendanceArcs::Term term)
        : ContextGlobalConstraint(std::move(name), weight, level), term_(term) {}
    double cost() const override { return static_cast<double>(context().total(term_)); }

private:
    AttendanceArcs::Term term_;
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_COMMON_HPP
