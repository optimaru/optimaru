#ifndef MS_SCORE_CONSTRAINT_COMMON_HPP
#define MS_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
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

// The bases of the constraint components. A unit is one grainRoom value, a (starting time grain,
// room) cell; its members are the assignments placed there. All components answer change previews.
//
//   - One meeting in its cell: PerAssignmentConstraint.
//   - Meetings compared by time alone: GrainOccupancyConstraint, a total of the shared
//     GrainOccupancy.
//   - Meetings with an attendee in common: AttendanceTermConstraint, a total of the shared
//     AttendanceArcs.
//
// ScoreCalculator::prepare must have run.

using DecomposedCalculator = optimaru::DecomposedObjective<MeetingSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<MeetingSchedule>;
using MsUnitConstraint = optimaru::UnitConstraint<MeetingSchedule>;

// A component's kDefaultWeight as an integer, for the full recompute in int64. Fails to compile
// when a default weight is not integral or the component is on another level.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t fullRecomputeWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the full recompute sums this constraint into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the full recompute assumes integral default weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = fullRecomputeWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kMediumWeight = fullRecomputeWeight<Component, optimaru::Level::Medium>();
template <typename Component>
constexpr std::int64_t kSoftWeight = fullRecomputeWeight<Component, optimaru::Level::Soft>();

namespace detail {

inline void requirePrepared(const MeetingSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "ms constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

// The grain indices [start, end) of an assignment placed in `unit`.
inline void spanOf(const MeetingSchedule& schedule, int unit, int assignmentIndex, int& start,
                   int& end) {
    const int pos = schedule.timeGrainPosOf(unit);
    start = schedule.timeGrains[pos].grainIndex;
    end = start +
          schedule.meetings[schedule.meetingAssignments[assignmentIndex].meeting].durationInGrains;
}

// The answer to the last change a shared context previewed: its constraints ask about the same
// change one after the other. The context forgets it whenever an assignment moves. For one thread
// only.
template <typename Value>
struct LastPreview {
    const Value& value() const { return value_; }

    // Whether value() is the answer for this change.
    bool answers(int assignmentIndex, int from, int to) const {
        return assignment_ == assignmentIndex && from_ == from && to_ == to;
    }
    void keep(int assignmentIndex, int from, int to, const Value& value) {
        value_ = value;
        assignment_ = assignmentIndex;
        from_ = from;
        to_ = to;
    }
    void forget() { assignment_ = -1; }

private:
    Value value_{};
    int assignment_ = -1;
    int from_ = -1;
    int to_ = -1;
};

}  // namespace detail

// Base of the constraints on one meeting in its cell. A subclass writes assignmentCost only; the
// full cost and the O(1) delta follow from it.
struct PerAssignmentConstraint : MsUnitConstraint {
    using MsUnitConstraint::MsUnitConstraint;

    // The raw cost of the assignment in cell `unit`.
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
    bool supports_change_preview() const override { return true; }
};

// Shared by roomConflictCost, meetingOverlapCost and consecutiveMeetingsCost: how many meetings
// cover each grain of every room and of the calendar, and how many start and end at each grain. A
// placement changes the totals in one pass over its own grains.
class GrainOccupancy final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ms.grains";

    // Runs once per calculator reset.
    void reset_once(const MeetingSchedule& schedule) {
        if (!claim_reset()) return;
        after_.forget();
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
    // A leave counts only while the assignment is still in that cell, so a move's join and leave
    // may arrive in either order.
    void on_member_changed(int unit, int assignmentIndex, bool joined) override {
        after_.forget();
        if (!joined) {
            if (placed_[assignmentIndex] == unit) leave(unit, assignmentIndex);
            return;
        }
        if (placed_[assignmentIndex] >= 0) leave(placed_[assignmentIndex], assignmentIndex);
        join(unit, assignmentIndex);
    }

    struct Totals {
        std::int64_t roomPairs;
        std::int64_t calendarPairs;
        std::int64_t backToBack;
    };
    // The totals with the assignment in cell `to` instead of `from` (-1 = in none).
    const Totals& totalsAfter(int assignmentIndex, int from, int to) const {
        if (!after_.answers(assignmentIndex, from, to)) {
            after_.keep(assignmentIndex, from, to, previewed(assignmentIndex, from, to));
        }
        return after_.value();
    }

    // Overlapping grains of the pairs of meetings in one room.
    const std::int64_t& roomPairs() const { return roomPairs_; }
    // Overlapping grains of all pairs of meetings.
    const std::int64_t& calendarPairs() const { return calendarPairs_; }
    // Pairs of meetings where one ends at the grain the other starts.
    const std::int64_t& backToBack() const { return backToBack_; }

private:
    Totals previewed(int assignmentIndex, int from, int to) const {
        Totals totals{roomPairs_, calendarPairs_, backToBack_};
        int left = -1;  // the grains the assignment leaves: none
        int leftEnd = -1;
        // Other meetings that end, or start, at a grain.
        const auto endsAt = [&](int grain) { return ends_[grain] - (grain == leftEnd ? 1 : 0); };
        const auto startsAt = [&](int grain) { return starts_[grain] - (grain == left ? 1 : 0); };
        if (from >= 0) {
            runOf(from, assignmentIndex, left, leftEnd);
            const int length = leftEnd - left;
            totals.roomPairs -= rooms_.sum(schedule_->roomIndexOf(from), left, leftEnd) - length;
            totals.calendarPairs -= calendar_.sum(0, left, leftEnd) - length;
            totals.backToBack -= endsAt(left) + startsAt(leftEnd);
        }
        if (to >= 0) {
            int first = 0;
            int end = 0;
            runOf(to, assignmentIndex, first, end);
            // The assignment is still counted on the grains it leaves.
            const int own = std::max(0, std::min(end, leftEnd) - std::max(first, left));
            const int room = schedule_->roomIndexOf(to);
            const bool sameRoom = from >= 0 && room == schedule_->roomIndexOf(from);
            totals.roomPairs += rooms_.sum(room, first, end) - (sameRoom ? own : 0);
            totals.calendarPairs += calendar_.sum(0, first, end) - own;
            totals.backToBack += endsAt(first) + startsAt(end);
        }
        return totals;
    }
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
    mutable detail::LastPreview<Totals> after_;
};

// Base of the constraints that cost one GrainOccupancy total, named by the subclass. The context
// hears every change, and the score reads the total directly (raw_source).
struct GrainOccupancyConstraint
    : optimaru::ContextGlobalConstraint<MeetingSchedule, GrainOccupancy> {
    using ContextGlobalConstraint::ContextGlobalConstraint;

    virtual const std::int64_t& total(const GrainOccupancy& grains) const = 0;
    virtual std::int64_t total(const GrainOccupancy::Totals& totals) const = 0;

    double cost() const override { return static_cast<double>(total(context())); }
    RawSource raw_source() const override { return {&total(context()), 1}; }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const MeetingSchedule& /*schedule*/, int entity, int from_unit,
                               int to_unit) const override {
        return static_cast<double>(total(context().totalsAfter(entity, from_unit, to_unit)));
    }
};

// Base for a new constraint that compares placed meetings pair by pair; the built-in ones read the
// shared contexts. A subclass writes marginal(). The base keeps each assignment's cell itself,
// because at a leave the solution already holds the new value.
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

    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const MeetingSchedule& schedule, int entity, int from_unit,
                               int to_unit) const override {
        // Puts the assignment back, also when marginal() throws.
        struct PutBack {
            int& place;
            int was;
            ~PutBack() { place = was; }
        } const putBack{placed_[entity], std::exchange(placed_[entity], -1)};
        std::int64_t total = total_;
        if (from_unit >= 0) total -= marginal(schedule, entity, from_unit);
        if (to_unit >= 0) total += marginal(schedule, entity, to_unit);
        return static_cast<double>(total);
    }

protected:
    // The assignment's cell, or -1; also -1 for the one marginal() is asked about.
    int placedUnit(int assignmentIndex) const { return placed_[assignmentIndex]; }

    // What `assignmentIndex` costs in `unit` against every other placed assignment.
    virtual std::int64_t marginal(const MeetingSchedule& schedule, int assignmentIndex,
                                  int unit) const = 0;

private:
    // Per assignment: its cell, or -1. Mutable because change_preview_cost takes one out and puts
    // it back.
    mutable std::vector<int> placed_;
    std::int64_t total_ = 0;
};

// Base for a new constraint between meetings with an attendee in common. marginal() walks the
// meeting's arcs (MeetingSchedule::conflictArcs) instead of every other assignment.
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
    // Each arc once.
    const std::vector<int>& arcsOf(int meeting) const { return arcsByMeeting_[meeting]; }

    // The assignment and cell of the other meeting of `arc`. False when that is `meeting` itself or
    // is not placed.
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

// Shared by the four attendance constraints: their totals, kept up to date in one walk over the
// arcs of the moved meeting.
class AttendanceArcs final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ms.arcs";

    enum Term : int { Required = 0, Preferred, RequiredAndPreferred, RoomChange, kTermCount };

    void reset_once(const MeetingSchedule& schedule) {
        if (!claim_reset()) return;
        after_.forget();
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        arcsOf_.assign(schedule.meetings.size(), {});
        for (const ConflictArc& arc : schedule.conflictArcs) {
            if (arc.meeting1 == arc.meeting2) continue;
            addArc(arc.meeting1, arc.meeting2, arc);
            addArc(arc.meeting2, arc.meeting1, arc);
        }
        placed_.assign(schedule.meetingAssignments.size(), Place{});
        totals_.fill(0);
        for (int index = 0; index < static_cast<int>(schedule.meetingAssignments.size()); ++index) {
            const int unit = schedule.meetingAssignments[index].grainRoom;
            if (unit >= 0) join(unit, index);
        }
    }

    bool hears_member_changes() const override { return true; }
    // As in GrainOccupancy, join and leave may arrive in either order.
    void on_member_changed(int unit, int assignmentIndex, bool joined) override {
        after_.forget();
        if (!joined) {
            if (placed_[assignmentIndex].unit == unit) leave(unit, assignmentIndex);
            return;
        }
        if (placed_[assignmentIndex].unit >= 0) {
            leave(placed_[assignmentIndex].unit, assignmentIndex);
        }
        join(unit, assignmentIndex);
    }

    const std::int64_t& total(Term term) const { return totals_[term]; }
    // The total with the assignment in cell `to` instead of `from` (-1 = in none).
    std::int64_t totalAfter(Term term, int assignmentIndex, int from, int to) const {
        if (!after_.answers(assignmentIndex, from, to)) {
            Terms after = totals_;
            if (from >= 0) add(after, marginal(from, assignmentIndex), -1);
            if (to >= 0) add(after, marginal(to, assignmentIndex), 1);
            after_.keep(assignmentIndex, from, to, after);
        }
        return after_.value()[term];
    }

private:
    using Terms = std::array<std::int64_t, kTermCount>;

    // Another meeting with an attendee in common.
    struct Arc {
        int partner;  // its assignment
        std::int64_t required;
        std::int64_t preferred;
        std::int64_t requiredAndPreferred;
        std::int64_t attendance;
    };
    // Where an assignment is counted.
    struct Place {
        int unit = -1;  // -1 = nowhere
        int start = 0;  // its grain indexes, [start, end)
        int end = 0;
        int room = 0;
        const TimeGrain* grain = nullptr;
    };

    void addArc(int meeting, int partnerMeeting, const ConflictArc& arc) {
        const int partner = schedule_->assignmentOfMeeting[partnerMeeting];
        if (partner < 0) return;
        arcsOf_[meeting].push_back({partner, arc.requiredWeight, arc.preferredWeight,
                                    arc.reqPrefForward + arc.reqPrefReverse, arc.attendanceWeight});
    }
    Place placeOf(int unit, int assignmentIndex) const {
        Place place;
        place.unit = unit;
        detail::spanOf(*schedule_, unit, assignmentIndex, place.start, place.end);
        place.room = schedule_->roomIndexOf(unit);
        place.grain = &schedule_->timeGrains[schedule_->timeGrainPosOf(unit)];
        return place;
    }

    static void add(Terms& totals, const Terms& terms, std::int64_t sign) {
        for (int t = 0; t < kTermCount; ++t) totals[t] += sign * terms[t];
    }

    void join(int unit, int assignmentIndex) {
        add(totals_, marginal(unit, assignmentIndex), 1);
        placed_[assignmentIndex] = placeOf(unit, assignmentIndex);
    }
    void leave(int unit, int assignmentIndex) {
        placed_[assignmentIndex].unit = -1;
        add(totals_, marginal(unit, assignmentIndex), -1);
    }

    // What the assignment in `unit` adds to each term against the other placed meetings.
    Terms marginal(int unit, int assignmentIndex) const {
        const MeetingSchedule& schedule = *schedule_;
        const int meeting = schedule.meetingAssignments[assignmentIndex].meeting;
        const Place own = placeOf(unit, assignmentIndex);
        const std::int64_t length = own.end - own.start;
        Terms terms{schedule.selfRequiredPairs[meeting] * length,
                    schedule.selfPreferredPairs[meeting] * length,
                    schedule.selfRequiredPreferred[meeting] * length, 0};
        for (const Arc& arc : arcsOf_[meeting]) {
            const Place& other = placed_[arc.partner];
            if (other.unit < 0) continue;
            const std::int64_t overlap =
                    ScoreCalculator::overlapGrains(own.start, own.end, other.start, other.end);
            terms[Required] += arc.required * overlap;
            terms[Preferred] += arc.preferred * overlap;
            terms[RequiredAndPreferred] += arc.requiredAndPreferred * overlap;
            if (arc.attendance == 0 || own.room == other.room) continue;
            const int order = ScoreCalculator::compareTimeGrains(*own.grain, *other.grain);
            if (order == 0) continue;
            const int firstEnd = order < 0 ? own.end : other.end;
            const int secondStart = order < 0 ? other.start : own.start;
            if (secondStart - firstEnd <= 2) terms[RoomChange] += arc.attendance;
        }
        return terms;
    }

    const MeetingSchedule* schedule_ = nullptr;
    std::vector<std::vector<Arc>> arcsOf_;  // by meeting
    std::vector<Place> placed_;             // by assignment
    Terms totals_{};
    mutable detail::LastPreview<Terms> after_;
};

// Base of the four attendance constraints, each one AttendanceArcs term.
struct AttendanceTermConstraint
    : optimaru::ContextGlobalConstraint<MeetingSchedule, AttendanceArcs> {
    AttendanceTermConstraint(std::string name, double weight, optimaru::Level level,
                             AttendanceArcs::Term term)
        : ContextGlobalConstraint(std::move(name), weight, level), term_(term) {}
    double cost() const override { return static_cast<double>(context().total(term_)); }
    RawSource raw_source() const override { return {&context().total(term_), 1}; }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const MeetingSchedule& /*schedule*/, int entity, int from_unit,
                               int to_unit) const override {
        return static_cast<double>(context().totalAfter(term_, entity, from_unit, to_unit));
    }

private:
    AttendanceArcs::Term term_;
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_COMMON_HPP
