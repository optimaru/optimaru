#ifndef ST_SCORE_CONSTRAINT_QUICKSTART_LESSON_PAIRS_HPP
#define ST_SCORE_CONSTRAINT_QUICKSTART_LESSON_PAIRS_HPP

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/constraint/global_constraint.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "st/model/domain.hpp"

namespace st {

// ---------------------------------------------------------------------------
// LessonPairs: how many lesson pairs clash, follow each other, change rooms
// ---------------------------------------------------------------------------
// The shared context of the quickstart model's constraints. Every one of them
// but the teachers' absences counts pairs of lessons, so what a lesson adds at
// a place follows from the counts of the others around it, in constant time.
// It hears each join and leave once and keeps the counts and the totals.
//
// A preview (preview_pass) works all the totals out once. Each moved lesson is
// priced against the timetable as it stands; since the costs are sums over
// pairs, two lessons that move together only need the pair they form put right
// afterwards.
class LessonPairs final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "st.quickstart.lesson_pairs";

    enum Term {
        kRoomConflict = 0,
        kTeacherConflict = 1,
        kClassConflict = 2,
        kTeacherUnavailability = 3,
        kTeacherRoomChange = 4,
        kTeacherTimeEfficiency = 5,  // a reward: the pairs count negative
        kClassSubjectRepeat = 6,
        kTermCount = 7
    };
    using Totals = std::array<std::int64_t, kTermCount>;

    // Rebuilt once per calculator reset, from the lessons' current places.
    void resetOnce(const Timetable& table) {
        if (!table.prepared) {
            throw std::logic_error(
                    "LessonPairs: the table is not prepared (ScoreCalculator::prepare)");
        }
        if (!claimReset()) return;
        table_ = &table;
        slots_ = static_cast<std::size_t>(table.timeslotCount());
        rooms_ = static_cast<std::size_t>(table.roomCount());
        placeLessons_.assign(slots_ * rooms_, 0);
        teacherSlot_.assign(static_cast<std::size_t>(table.teacherCount) * slots_, 0);
        groupSlot_.assign(static_cast<std::size_t>(table.groupCount) * slots_, 0);
        subjectSlot_.assign(static_cast<std::size_t>(table.groupSubjectCount) * slots_, 0);
        teacherLessons_.assign(static_cast<std::size_t>(table.teacherCount), 0);
        teacherRoom_.assign(static_cast<std::size_t>(table.teacherCount) * rooms_, 0);
        places_.resize(slots_ * rooms_);
        for (std::size_t p = 0; p < places_.size(); ++p) {
            const int slot = static_cast<int>(p / rooms_);
            places_[p] = {slot, static_cast<int>(p % rooms_), table.nextSlot[slot],
                          table.prevSlot[slot]};
        }
        rows_.clear();
        for (const Lesson& lesson : table.lessons) {
            const auto row = [](int id, std::size_t width) {
                return static_cast<std::uint32_t>(static_cast<std::size_t>(id) * width);
            };
            rows_.push_back({row(lesson.teacherId, slots_), row(lesson.groupId, slots_),
                             row(lesson.groupSubjectId, slots_), row(lesson.teacherId, rooms_),
                             row(lesson.teacherId, 1)});
        }
        totals_.fill(0);
        pass_ = 0;
        placeOf_.assign(table.lessons.size(), -1);
        for (int i = 0; i < static_cast<int>(table.lessons.size()); ++i) {
            if (table.lessons[i].slotRoom >= 0) join(table.lessons[i].slotRoom, i);
        }
    }

    bool hears_member_changes() const override { return true; }
    // A lesson is counted at one place at a time, whichever of a move's join
    // and leave arrives first.
    void on_member_changed(int place, int lesson, bool joined) override {
        const int counted = placeOf_[static_cast<std::size_t>(lesson)];
        if (joined) {
            if (counted >= 0) leave(counted, lesson);
            join(place, lesson);
        } else if (counted == place) {
            leave(place, lesson);
        }
    }

    // The current total of a term (its address stays the same).
    const std::int64_t& total(Term term) const { return totals_[term]; }
    // The total once the moves are made (its address stays the same).
    const std::int64_t& previewed(Term term) const { return previewed_[term]; }
    void preview_moves(const optimaru::EntityMove* moves, int count) override {
        if (preview_pass != 0 && pass_ == preview_pass) return;
        pass_ = preview_pass;
        preview(moves, count);
    }

private:
    struct Place {
        int slot;
        int room;
        int next;  // the slot one period later the same day, or -1
        int prev;
    };

    // Where the counts of a lesson's teacher, group and subject start.
    struct Rows {
        std::uint32_t teacher;  // in teacherSlot_
        std::uint32_t group;
        std::uint32_t subject;
        std::uint32_t teacherRooms;
        std::uint32_t teacherId;
    };
    // The counts a lesson's cost is read from.
    struct Counts {
        const int* teacher;      // per slot, the lessons of its teacher
        const int* group;        // per slot, the lessons of its group
        const int* subject;      // per slot, the group's lessons of its subject
        const char* absent;      // per slot, whether its teacher is unavailable
        const int* teacherRoom;  // per room, the lessons of its teacher
        int lessons;             // the lessons of its teacher
    };
    Counts countsOf(int lesson) const {
        const Rows& rows = rows_[static_cast<std::size_t>(lesson)];
        return {&teacherSlot_[rows.teacher],      &groupSlot_[rows.group],
                &subjectSlot_[rows.subject],      &table_->teacherUnavailableFlat[rows.teacher],
                &teacherRoom_[rows.teacherRooms], teacherLessons_[rows.teacherId]};
    }

    // Adds what `lesson`, which is not counted now, costs at `place`; `sign`
    // -1 takes it off.
    void price(int lesson, int place, int sign, Totals& totals) const {
        const Counts at = countsOf(lesson);
        const Place& there = places_[static_cast<std::size_t>(place)];
        totals[kRoomConflict] += sign * placeLessons_[static_cast<std::size_t>(place)];
        totals[kTeacherConflict] += sign * at.teacher[there.slot];
        totals[kClassConflict] += sign * at.group[there.slot];
        totals[kTeacherUnavailability] += sign * at.absent[there.slot];
        totals[kTeacherRoomChange] += sign * (at.lessons - at.teacherRoom[there.room]);
        for (const int beside : {there.next, there.prev}) {
            if (beside < 0) continue;
            totals[kTeacherTimeEfficiency] -= sign * at.teacher[beside];
            totals[kClassSubjectRepeat] += sign * at.subject[beside];
        }
    }
    // Adds the change when `lesson` leaves the place it is counted at.
    void priceLeave(int lesson, int place, Totals& totals) const {
        price(lesson, place, -1, totals);
        // It was counted beside itself.
        totals[kRoomConflict] += 1;
        totals[kTeacherConflict] += 1;
        totals[kClassConflict] += 1;
    }
    // Adds the change when `lesson` goes from the place it is counted at to
    // another: what it costs there beside the others, less what it costs now.
    void priceChange(int lesson, int from, int to, Totals& totals) const {
        assert(from != to);
        const Counts at = countsOf(lesson);
        const Place& old = places_[static_cast<std::size_t>(from)];
        const Place& now = places_[static_cast<std::size_t>(to)];
        // The lesson itself is one of those counted at its old place.
        totals[kRoomConflict] += placeLessons_[static_cast<std::size_t>(to)] -
                                 placeLessons_[static_cast<std::size_t>(from)] + 1;
        if (old.room != now.room) {
            totals[kTeacherRoomChange] += at.teacherRoom[old.room] - at.teacherRoom[now.room] - 1;
        }
        if (old.slot == now.slot) return;
        totals[kTeacherConflict] += at.teacher[now.slot] - at.teacher[old.slot] + 1;
        totals[kClassConflict] += at.group[now.slot] - at.group[old.slot] + 1;
        totals[kTeacherUnavailability] += at.absent[now.slot] - at.absent[old.slot];
        int pairs = 0;
        int repeats = 0;
        const auto beside = [&](int slot, int sign, int own) {
            if (slot < 0) return;
            pairs += sign * (at.teacher[slot] - own);
            repeats += sign * (at.subject[slot] - own);
        };
        beside(now.next, +1, now.next == old.slot ? 1 : 0);
        beside(now.prev, +1, now.prev == old.slot ? 1 : 0);
        beside(old.next, -1, 0);
        beside(old.prev, -1, 0);
        totals[kTeacherTimeEfficiency] -= pairs;
        totals[kClassSubjectRepeat] += repeats;
    }

    // Adds sign times what the pair costs with `a` at `placeA`, `b` at `placeB`.
    void pricePair(int a, int placeA, int b, int placeB, int sign, Totals& totals) const {
        if (placeA < 0 || placeB < 0) return;
        const Rows& of = rows_[static_cast<std::size_t>(a)];
        const Rows& with = rows_[static_cast<std::size_t>(b)];
        const Place& atA = places_[static_cast<std::size_t>(placeA)];
        const Place& atB = places_[static_cast<std::size_t>(placeB)];
        const bool together = atA.slot == atB.slot;
        const bool consecutive = atA.next == atB.slot || atA.prev == atB.slot;
        if (placeA == placeB) totals[kRoomConflict] += sign;
        if (of.group == with.group && together) totals[kClassConflict] += sign;
        if (of.subject == with.subject && consecutive) totals[kClassSubjectRepeat] += sign;
        if (of.teacherId != with.teacherId) return;
        if (together) totals[kTeacherConflict] += sign;
        if (consecutive) totals[kTeacherTimeEfficiency] -= sign;
        if (atA.room != atB.room) totals[kTeacherRoomChange] += sign;
    }

    void preview(const optimaru::EntityMove* moves, int count) {
        previewed_ = totals_;
        for (int i = 0; i < count; ++i) {
            const optimaru::EntityMove& move = moves[i];
            if (move.from_unit < 0) {
                if (move.to_unit >= 0) price(move.entity, move.to_unit, +1, previewed_);
            } else if (move.to_unit >= 0) {
                priceChange(move.entity, move.from_unit, move.to_unit, previewed_);
            } else {
                priceLeave(move.entity, move.from_unit, previewed_);
            }
            for (int j = 0; j < i; ++j) {
                const optimaru::EntityMove& other = moves[j];
                pricePair(move.entity, move.to_unit, other.entity, other.to_unit, +1, previewed_);
                pricePair(move.entity, move.from_unit, other.entity, other.from_unit, +1,
                          previewed_);
                pricePair(move.entity, move.to_unit, other.entity, other.from_unit, -1, previewed_);
                pricePair(move.entity, move.from_unit, other.entity, other.to_unit, -1, previewed_);
            }
        }
    }

    void join(int place, int lesson) {
        price(lesson, place, +1, totals_);
        count(place, lesson, +1);
        placeOf_[static_cast<std::size_t>(lesson)] = place;
    }
    void leave(int place, int lesson) {
        count(place, lesson, -1);
        price(lesson, place, -1, totals_);
        placeOf_[static_cast<std::size_t>(lesson)] = -1;
    }
    void count(int place, int lesson, int sign) {
        const Rows& rows = rows_[static_cast<std::size_t>(lesson)];
        const Place& at = places_[static_cast<std::size_t>(place)];
        const auto slot = static_cast<std::size_t>(at.slot);
        placeLessons_[static_cast<std::size_t>(place)] += sign;
        teacherSlot_[rows.teacher + slot] += sign;
        groupSlot_[rows.group + slot] += sign;
        subjectSlot_[rows.subject + slot] += sign;
        teacherLessons_[rows.teacherId] += sign;
        teacherRoom_[rows.teacherRooms + static_cast<std::size_t>(at.room)] += sign;
    }

    const Timetable* table_ = nullptr;
    std::size_t slots_ = 0;
    std::size_t rooms_ = 0;
    std::vector<Rows> rows_;     // per lesson
    std::vector<Place> places_;  // per (timeslot, room) value
    std::vector<int> placeOf_;   // per lesson, the place it is counted at, or -1
    std::vector<int> placeLessons_;
    std::vector<int> teacherSlot_;  // (teacher, slot) -> lessons
    std::vector<int> groupSlot_;    // (group, slot) -> lessons
    std::vector<int> subjectSlot_;  // (group and subject, slot) -> lessons
    std::vector<int> teacherLessons_;
    std::vector<int> teacherRoom_;  // (teacher, room) -> lessons
    Totals totals_{};

    // One preview's answer.
    std::uint64_t pass_ = 0;
    Totals previewed_{};
};

// A constraint whose cost is one of the context's totals.
struct LessonPairsConstraint : optimaru::ContextGlobalConstraint<Timetable, LessonPairs> {
    LessonPairsConstraint(std::string constraint_name, optimaru::Level constraintLevel,
                          LessonPairs::Term term)
        : ContextGlobalConstraint(std::move(constraint_name), /*weight=*/1.0, constraintLevel),
          term_(term) {}

    double cost() const override { return static_cast<double>(context().total(term_)); }
    RawSource raw_source() const override {
        return {&context().total(term_), 1, &context().previewed(term_)};
    }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const Timetable& /*table*/, int lesson, int from,
                               int to) const override {
        const optimaru::EntityMove move{lesson, from, to};
        return previewed(&move, 1);
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const Timetable& /*table*/, const optimaru::EntityMove* moves,
                              int count) const override {
        return previewed(moves, count);
    }

private:
    double previewed(const optimaru::EntityMove* moves, int count) const {
        context().preview_moves(moves, count);
        return static_cast<double>(context().previewed(term_));
    }

    LessonPairs::Term term_;
};

}  // namespace st

#endif  // ST_SCORE_CONSTRAINT_QUICKSTART_LESSON_PAIRS_HPP
