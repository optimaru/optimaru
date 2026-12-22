#ifndef ST_SCORE_CONSTRAINT_OCCUPANCY_HPP
#define ST_SCORE_CONSTRAINT_OCCUPANCY_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "st/model/bit_ops.hpp"
#include "st/score/constraint/common.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/violation_source.hpp"

namespace st::canon {

// How much each lesson takes of its owners (its class, its teachers, the
// special rooms it needs) and how much of each owner every slot takes.
class SlotLoads {
public:
    struct Share {
        std::int32_t owner;
        std::int32_t amount;
    };
    struct Shares {
        const Share* first;
        const Share* last;
        const Share* begin() const { return first; }
        const Share* end() const { return last; }
    };

    void reset(int owners, int slots, std::size_t lessons) {
        slots_ = slots;
        offset_.assign(1, 0);
        offset_.reserve(lessons + 1);
        shares_.clear();
        loads_.assign(static_cast<std::size_t>(owners) * static_cast<std::size_t>(slots), 0);
        lessonsOf_.assign(static_cast<std::size_t>(owners), {});
    }
    // Lesson by lesson: its shares, then end_lesson(). An owner named twice
    // is one share of twice the amount.
    void share(int owner, int amount) {
        const auto lesson = offset_.size() - 1;
        for (std::size_t k = offset_.back(); k < shares_.size(); ++k) {
            if (shares_[k].owner != owner) continue;
            shares_[k].amount += amount;
            return;
        }
        shares_.push_back({owner, amount});
        lessonsOf_[static_cast<std::size_t>(owner)].push_back(static_cast<int>(lesson));
    }
    void end_lesson() { offset_.push_back(shares_.size()); }

    Shares of(int lesson) const {
        const auto i = static_cast<std::size_t>(lesson);
        return {shares_.data() + offset_[i], shares_.data() + offset_[i + 1]};
    }
    std::size_t cell(int owner, int slot) const {
        return static_cast<std::size_t>(owner) * static_cast<std::size_t>(slots_) +
               static_cast<std::size_t>(slot);
    }
    int& at(int owner, int slot) { return loads_[cell(owner, slot)]; }
    int at(int owner, int slot) const { return loads_[cell(owner, slot)]; }
    std::size_t cells() const { return loads_.size(); }
    const std::vector<std::vector<int>>& lessonsOf() const { return lessonsOf_; }

private:
    int slots_ = 0;
    std::vector<std::size_t> offset_;
    std::vector<Share> shares_;
    std::vector<int> loads_;  // (owner, slot)
    std::vector<std::vector<int>> lessonsOf_;
};

// Violated places keyed owner * width + place, where a place is a slot, a day
// or (width 1) the whole week. The lesson to move is one of the owner's there.
class OwnerViolations final : public optimaru::ViolationSource {
public:
    enum class Place { Slot, Day, Week };

    // `slotOf` (per lesson, -1 = unassigned) and `lessonsOf` (per owner) are the
    // caller's, kept current by it, and must outlive the source.
    void reset(const Timetable& table, Place place, const std::vector<int>& slotOf,
               const std::vector<std::vector<int>>& lessonsOf) {
        table_ = &table;
        slotOf_ = &slotOf;
        place_ = place;
        lessonsOf_ = &lessonsOf;
        width_ = place == Place::Slot  ? static_cast<std::size_t>(table.slotCount())
                 : place == Place::Day ? static_cast<std::size_t>(table.dayCount)
                                       : 1;
        keys_.reset(lessonsOf.size() * width_);
    }
    void set(int owner, int place, bool violated) {
        keys_.set(static_cast<std::size_t>(owner) * width_ + static_cast<std::size_t>(place),
                  violated);
    }
    bool contains(int owner, int place) const {
        return keys_.contains(static_cast<std::size_t>(owner) * width_ +
                              static_cast<std::size_t>(place));
    }

    std::size_t violation_count() const override { return keys_.size(); }
    int violating_entity(std::size_t index, std::mt19937_64& rng) const override {
        const auto key = static_cast<std::size_t>(keys_[index]);
        const std::vector<int>& lessons = (*lessonsOf_)[key / width_];
        const int place = static_cast<int>(key % width_);
        if (place_ == Place::Slot)
            return pick(lessons, rng, [&](int slot) { return slot == place; });
        if (place_ == Place::Week) return pick(lessons, rng, [](int slot) { return slot >= 0; });
        return pick(lessons, rng,
                    [&](int slot) { return slot >= 0 && table_->dayOfSlot[slot] == place; });
    }

private:
    // One of the lessons whose slot is `there`, at random; counted first, so
    // that one draw decides.
    template <typename There>
    int pick(const std::vector<int>& lessons, std::mt19937_64& rng, There there) const {
        const int* slotOf = slotOf_->data();
        int count = 0;
        for (const int lesson : lessons) count += there(slotOf[lesson]) ? 1 : 0;
        if (count == 0) return -1;
        int left = count == 1 ? 0 : static_cast<int>(rng() % static_cast<std::uint64_t>(count));
        for (const int lesson : lessons) {
            if (there(slotOf[lesson]) && left-- == 0) return lesson;
        }
        return -1;
    }

    const Timetable* table_ = nullptr;
    const std::vector<int>* slotOf_ = nullptr;
    const std::vector<std::vector<int>>* lessonsOf_ = nullptr;
    Place place_ = Place::Slot;
    std::size_t width_ = 1;
    optimaru::ViolatedKeys keys_;
};

// The lessons on a slot they may not use: each names itself.
class LessonViolations final : public optimaru::ViolationSource {
public:
    void reset(std::size_t lessons) { keys_.reset(lessons); }
    void set(int lesson, bool violated) { keys_.set(static_cast<std::size_t>(lesson), violated); }
    bool contains(int lesson) const { return keys_.contains(static_cast<std::size_t>(lesson)); }
    std::size_t violation_count() const override { return keys_.size(); }
    int violating_entity(std::size_t index, std::mt19937_64& /*rng*/) const override {
        return keys_[index];
    }

private:
    optimaru::ViolatedKeys keys_;
};

// Two sources as one.
class BothViolations final : public optimaru::ViolationSource {
public:
    BothViolations(const optimaru::ViolationSource& a, const optimaru::ViolationSource& b)
        : a_(a), b_(b) {}
    std::size_t violation_count() const override {
        return a_.violation_count() + b_.violation_count();
    }
    int violating_entity(std::size_t index, std::mt19937_64& rng) const override {
        const std::size_t first = a_.violation_count();
        return index < first ? a_.violating_entity(index, rng)
                             : b_.violating_entity(index - first, rng);
    }

private:
    const optimaru::ViolationSource& a_;
    const optimaru::ViolationSource& b_;
};

// ---------------------------------------------------------------------------
// Occupancy: who is busy when
// ---------------------------------------------------------------------------
// The shared context of every constraint about classes, teachers and rooms.
// It hears each join and leave once and keeps
//   - what each slot takes of every class, teacher and room type (SlotLoads):
//     the conflict and capacity constraints price a change from these counts,
//     without a walk over the slot's lessons;
//   - the periods each class and teacher is busy in, one bit mask per day, and
//     over them the totals of the constraints on a day's or a week's shape
//     (Metric). A bit flips only when the first lesson arrives or the last one
//     leaves, so team teaching and merged lessons count a period once;
//   - which of these places are violated, for the guided moves.
// A preview (preview_pass) works all the totals out once, for every
// constraint that asks.
class Occupancy final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "st.occupancy";

    enum Metric {
        kMaxPeriods = 0,             // teacherMaxPeriodsCost: daily + weekly
        kMaxConsecutivePeriods = 1,  // teacherMaxConsecutivePeriodsCost
        kGap = 2,                    // teacherGapCost
        kWorkday = 3,                // teacherWorkdayCost
        kFreeDay = 4,                // teacherFreeDayCost
        kClassGap = 5,               // classGapCost
        kMetricCount = 6
    };
    using Totals = std::array<std::int64_t, kMetricCount>;

    // Rebuilt once per calculator reset, from the lessons' current slots.
    void resetOnce(const Timetable& table) {
        detail::requirePrepared(table);
        if (!claimReset()) return;
        table_ = &table;
        const int slots = table.slotCount();
        const std::size_t lessons = table.lessons.size();
        classes_.reset(table.classCount, slots, lessons);
        teachers_.reset(table.teacherCount, slots, lessons);
        rooms_.reset(table.roomTypeCount, slots, lessons);
        for (const Lesson& lesson : table.lessons) {
            classes_.share(lesson.classGroupId, 1);
            for (const int teacher : lesson.teachers) teachers_.share(teacher, 1);
            for (int type = 0; type < table.roomTypeCount; ++type) {
                if (lesson.roomTypeDemand[type] > 0)
                    rooms_.share(type, lesson.roomTypeDemand[type]);
            }
            classes_.end_lesson();
            teachers_.end_lesson();
            rooms_.end_lesson();
        }
        slotDay_.resize(static_cast<std::size_t>(slots));
        slotBit_.resize(static_cast<std::size_t>(slots));
        for (int slot = 0; slot < slots; ++slot) {
            slotDay_[slot] = table.dayOfSlot[slot];
            slotBit_[slot] = detail::periodBit(table, slot);
        }
        limits_.resize(static_cast<std::size_t>(table.teacherCount));
        for (int t = 0; t < table.teacherCount; ++t) {
            limits_[t] = {table.teacherMaxPerDay[t], table.teacherMaxPerWeek[t],
                          table.teacherMaxConsecutive[t], table.teacherPreferredFreeDays[t]};
        }
        const auto days = static_cast<std::size_t>(table.dayCount);
        classDays_.assign(static_cast<std::size_t>(table.classCount) * days, 0);
        teacherDays_.assign(static_cast<std::size_t>(table.teacherCount) * days, 0);
        week_.assign(static_cast<std::size_t>(table.teacherCount), 0);
        totals_.fill(0);
        using Place = OwnerViolations::Place;
        classClashes_.reset(table, Place::Slot, slotOf_, classes_.lessonsOf());
        teacherClashes_.reset(table, Place::Slot, slotOf_, teachers_.lessonsOf());
        fullRooms_.reset(table, Place::Slot, slotOf_, rooms_.lessonsOf());
        longDays_.reset(table, Place::Day, slotOf_, teachers_.lessonsOf());
        longRuns_.reset(table, Place::Day, slotOf_, teachers_.lessonsOf());
        longWeeks_.reset(table, Place::Week, slotOf_, teachers_.lessonsOf());
        misplaced_.reset(lessons);
        slotOf_.assign(lessons, -1);
        pass_ = 0;
        for (int i = 0; i < static_cast<int>(lessons); ++i) {
            if (table.lessons[i].slot >= 0) count(table.lessons[i].slot, i, +1);
        }
    }

    bool hears_member_changes() const override { return true; }
    // A lesson is counted in one slot at a time, whichever of a move's join
    // and leave arrives first.
    void on_member_changed(int slot, int lesson, bool joined) override {
        const int counted = slotOf_[static_cast<std::size_t>(lesson)];
        if (!joined) {
            if (counted == slot) count(slot, lesson, -1);
            return;
        }
        if (counted >= 0) count(counted, lesson, -1);
        count(slot, lesson, +1);
    }

    // The current total of a metric (its address stays the same).
    const std::int64_t& total(Metric metric) const { return totals_[metric]; }
    // The total once the moves of preview_moves() are made (its address stays
    // the same).
    const std::int64_t& previewed(Metric metric) const { return previewed_[metric]; }
    void preview_moves(const optimaru::EntityMove* moves, int count) override {
        if (preview_pass != 0 && pass_ == preview_pass) return;
        pass_ = preview_pass;
        preview(moves, count);
    }

    // What `lesson` adds to a slot next to the others there, for a cost that
    // is cellCost(owner, load) summed over the slot's owners.
    template <typename CellCost>
    std::int64_t marginal(const SlotLoads& loads, int slot, int lesson, CellCost cellCost) const {
        const bool counted = slotOf_[static_cast<std::size_t>(lesson)] == slot;
        std::int64_t delta = 0;
        for (const SlotLoads::Share& share : loads.of(lesson)) {
            const int others = loads.at(share.owner, slot) - (counted ? share.amount : 0);
            delta += cellCost(share.owner, others + share.amount) - cellCost(share.owner, others);
        }
        return delta;
    }
    // The same for lessons that leave and join it together.
    template <typename CellCost>
    std::int64_t batched(const SlotLoads& loads, int slot, const optimaru::UnitBatch& batch,
                         CellCost cellCost) const {
        net_.clear();
        for (int i = 0; i < batch.left_count; ++i) {
            for (const SlotLoads::Share& share : loads.of(batch.left[i]))
                addNet(share.owner, slot, -share.amount);
        }
        for (int i = 0; i < batch.joined_count; ++i) {
            for (const SlotLoads::Share& share : loads.of(batch.joined[i]))
                addNet(share.owner, slot, share.amount);
        }
        std::int64_t delta = 0;
        for (const Net& net : net_) {
            if (net.amount == 0) continue;
            const int now = loads.at(net.owner, slot);
            delta += cellCost(net.owner, now + net.amount) - cellCost(net.owner, now);
        }
        return delta;
    }

    const SlotLoads& classes() const { return classes_; }
    const SlotLoads& teachers() const { return teachers_; }
    const SlotLoads& rooms() const { return rooms_; }
    const Timetable& table() const { return *table_; }

    const optimaru::ViolationSource& classClashes() const { return classClashes_; }
    const optimaru::ViolationSource& teacherClashes() const { return teacherClashes_; }
    const optimaru::ViolationSource& fullRooms() const { return fullRooms_; }
    const optimaru::ViolationSource& misplacedLessons() const { return misplaced_; }
    const optimaru::ViolationSource& longRuns() const { return longRuns_; }
    const optimaru::ViolationSource& overloadedTeachers() const { return overloaded_; }

private:
    struct TeacherLimits {
        int maxPerDay;
        int maxPerWeek;
        int maxConsecutive;
        unsigned preferredFreeDays;
    };
    // The change of one owner's load on one slot.
    struct Net {
        int owner;
        int slot;
        int amount;
    };
    // One owner's busy periods of one day, before and after a change.
    struct DayChange {
        int owner;
        int day;
        std::uint16_t before;
        std::uint16_t after;
    };

    std::size_t dayCell(int owner, int day) const {
        return static_cast<std::size_t>(owner) * static_cast<std::size_t>(table_->dayCount) +
               static_cast<std::size_t>(day);
    }

    // Counts a lesson into (sign 1) or out of (sign -1) a slot.
    void count(int slot, int lesson, int sign) {
        slotOf_[static_cast<std::size_t>(lesson)] = sign > 0 ? slot : -1;
        const int day = slotDay_[slot];
        const std::uint16_t bit = slotBit_[slot];
        for (const SlotLoads::Share& share : classes_.of(lesson)) {
            int& load = classes_.at(share.owner, slot);
            const bool was = load > 0;
            load += sign * share.amount;
            classClashes_.set(share.owner, slot, load > 1);
            if (was == (load > 0)) continue;
            std::uint16_t& mask = classDays_[dayCell(share.owner, day)];
            const DayChange change{share.owner, day, mask, static_cast<std::uint16_t>(mask ^ bit)};
            mask = change.after;
            foldClassDay(change, totals_);
        }
        for (const SlotLoads::Share& share : teachers_.of(lesson)) {
            int& load = teachers_.at(share.owner, slot);
            const bool was = load > 0;
            load += sign * share.amount;
            teacherClashes_.set(share.owner, slot, load > 1);
            if (was == (load > 0)) continue;
            std::uint16_t& mask = teacherDays_[dayCell(share.owner, day)];
            const DayChange change{share.owner, day, mask, static_cast<std::uint16_t>(mask ^ bit)};
            mask = change.after;
            const int week = week_[share.owner];
            week_[share.owner] += foldTeacherDay(change, totals_);
            foldTeacherWeek(share.owner, week, week_[share.owner], totals_);
            const TeacherLimits& limits = limits_[share.owner];
            longDays_.set(share.owner, day, bits::popcount(mask) > limits.maxPerDay);
            longRuns_.set(share.owner, day,
                          ScoreCalculator::runExcessOf(mask, limits.maxConsecutive) > 0);
            longWeeks_.set(share.owner, 0,
                           limits.maxPerWeek >= 0 && week_[share.owner] > limits.maxPerWeek);
        }
        for (const SlotLoads::Share& share : rooms_.of(lesson)) {
            int& load = rooms_.at(share.owner, slot);
            load += sign * share.amount;
            fullRooms_.set(share.owner, slot, load > table_->roomCapacityByType[share.owner]);
        }
        misplaced_.set(lesson, sign > 0 && table_->lessons[lesson].allowedSlot[slot] == 0);
    }

    static void foldClassDay(const DayChange& change, Totals& totals) {
        totals[kClassGap] +=
                ScoreCalculator::gapOf(change.after) - ScoreCalculator::gapOf(change.before);
    }
    // Returns by how much the teacher's busy periods grew.
    int foldTeacherDay(const DayChange& change, Totals& totals) const {
        const TeacherLimits& limits = limits_[change.owner];
        const int before = bits::popcount(change.before);
        const int after = bits::popcount(change.after);
        totals[kMaxPeriods] += ScoreCalculator::max0(after - limits.maxPerDay) -
                               ScoreCalculator::max0(before - limits.maxPerDay);
        // No run is longer than the day's busy periods.
        if (after > limits.maxConsecutive || before > limits.maxConsecutive) {
            totals[kMaxConsecutivePeriods] +=
                    ScoreCalculator::runExcessOf(change.after, limits.maxConsecutive) -
                    ScoreCalculator::runExcessOf(change.before, limits.maxConsecutive);
        }
        totals[kGap] +=
                ScoreCalculator::gapOf(change.after) - ScoreCalculator::gapOf(change.before);
        const int workday = (change.after != 0 ? 1 : 0) - (change.before != 0 ? 1 : 0);
        totals[kWorkday] += workday;
        if ((limits.preferredFreeDays & (1U << change.day)) != 0) totals[kFreeDay] += workday;
        return after - before;
    }
    void foldTeacherWeek(int teacher, int before, int after, Totals& totals) const {
        const int maxPerWeek = limits_[teacher].maxPerWeek;
        if (maxPerWeek < 0) return;
        totals[kMaxPeriods] += ScoreCalculator::max0(after - maxPerWeek) -
                               ScoreCalculator::max0(before - maxPerWeek);
    }

    void addNet(int owner, int slot, int amount) const {
        for (Net& net : net_) {
            if (net.owner != owner || net.slot != slot) continue;
            net.amount += amount;
            return;
        }
        net_.push_back({owner, slot, amount});
    }
    // The days whose busy periods the moves change for the owners of `loads`.
    void collectDays(const SlotLoads& loads, const std::vector<std::uint16_t>& masks,
                     const optimaru::EntityMove* moves, int count) const {
        days_.clear();
        if (count == 1) {
            // A lesson's owners are distinct, so each change stands alone.
            const optimaru::EntityMove& move = moves[0];
            for (const SlotLoads::Share& share : loads.of(move.entity)) {
                const std::size_t first = days_.size();
                if (move.from_unit >= 0 && loads.at(share.owner, move.from_unit) == share.amount)
                    flip(masks, share.owner, move.from_unit, first);
                if (move.to_unit >= 0 && loads.at(share.owner, move.to_unit) == 0)
                    flip(masks, share.owner, move.to_unit, first);
            }
            return;
        }
        net_.clear();
        for (int i = 0; i < count; ++i) {
            for (const SlotLoads::Share& share : loads.of(moves[i].entity)) {
                if (moves[i].from_unit >= 0) addNet(share.owner, moves[i].from_unit, -share.amount);
                if (moves[i].to_unit >= 0) addNet(share.owner, moves[i].to_unit, share.amount);
            }
        }
        for (const Net& net : net_) {
            if (net.amount == 0) continue;
            const int now = loads.at(net.owner, net.slot);
            if ((now > 0) != (now + net.amount > 0)) flip(masks, net.owner, net.slot, 0);
        }
    }
    // A period of the owner turns busy or free: its day is one entry of days_,
    // looked for from `first` on.
    void flip(const std::vector<std::uint16_t>& masks, int owner, int slot,
              std::size_t first) const {
        const int day = slotDay_[slot];
        for (std::size_t i = first; i < days_.size(); ++i) {
            if (days_[i].owner != owner || days_[i].day != day) continue;
            days_[i].after = static_cast<std::uint16_t>(days_[i].after ^ slotBit_[slot]);
            return;
        }
        const std::uint16_t mask = masks[dayCell(owner, day)];
        days_.push_back({owner, day, mask, static_cast<std::uint16_t>(mask ^ slotBit_[slot])});
    }
    void preview(const optimaru::EntityMove* moves, int count) {
        previewed_ = totals_;
        collectDays(classes_, classDays_, moves, count);
        for (const DayChange& change : days_) foldClassDay(change, previewed_);
        collectDays(teachers_, teacherDays_, moves, count);
        for (std::size_t i = 0; i < days_.size(); ++i) {
            const int teacher = days_[i].owner;
            int grown = foldTeacherDay(days_[i], previewed_);
            // The week is folded once per teacher, at its first day.
            bool first = true;
            for (std::size_t j = 0; j < i && first; ++j) first = days_[j].owner != teacher;
            if (!first || limits_[teacher].maxPerWeek < 0) continue;
            for (std::size_t j = i + 1; j < days_.size(); ++j) {
                if (days_[j].owner == teacher)
                    grown += bits::popcount(days_[j].after) - bits::popcount(days_[j].before);
            }
            foldTeacherWeek(teacher, week_[teacher], week_[teacher] + grown, previewed_);
        }
    }

    const Timetable* table_ = nullptr;
    SlotLoads classes_;
    SlotLoads teachers_;
    SlotLoads rooms_;
    std::vector<std::int32_t> slotDay_;
    std::vector<std::uint16_t> slotBit_;
    std::vector<int> slotOf_;  // per lesson, the slot it is counted in, or -1
    std::vector<TeacherLimits> limits_;
    std::vector<std::uint16_t> classDays_;    // (class, day) -> busy periods
    std::vector<std::uint16_t> teacherDays_;  // (teacher, day) -> busy periods
    std::vector<int> week_;                   // per teacher, the busy periods of the week
    Totals totals_{};

    OwnerViolations classClashes_;
    OwnerViolations teacherClashes_;
    OwnerViolations fullRooms_;
    OwnerViolations longDays_;
    OwnerViolations longRuns_;
    OwnerViolations longWeeks_;
    LessonViolations misplaced_;
    BothViolations overloaded_{longDays_, longWeeks_};

    // One preview's answer and the scratch of the small sums.
    std::uint64_t pass_ = 0;
    Totals previewed_{};
    mutable std::vector<Net> net_;
    mutable std::vector<DayChange> days_;
};

// A constraint on a slot that reads the occupancy.
struct SlotLoadConstraint : CanonUnitConstraint {
    using CanonUnitConstraint::CanonUnitConstraint;

    const char* shared_context_key() const override { return Occupancy::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<Occupancy>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        occupancy_ = &optimaru::shared_context_as<Occupancy>(context);
    }
    void on_reset(const Timetable& table) override { occupancy_->resetOnce(table); }
    // The occupancy knows whether it counts the lesson in the slot already.
    bool supports_delta() const override { return true; }
    bool supports_change_preview() const override { return true; }
    bool supports_batch_preview() const override { return true; }

protected:
    const Occupancy& occupancy() const { return *occupancy_; }

private:
    Occupancy* occupancy_ = nullptr;
};

// A constraint whose cost is one of the occupancy's totals.
struct OccupancyMetricConstraint : optimaru::ContextGlobalConstraint<Timetable, Occupancy> {
    OccupancyMetricConstraint(std::string constraint_name, double constraintWeight,
                              optimaru::Level constraintLevel, Occupancy::Metric metric)
        : ContextGlobalConstraint(std::move(constraint_name), constraintWeight, constraintLevel),
          metric_(metric) {}

    double cost() const override { return static_cast<double>(context().total(metric_)); }
    RawSource raw_source() const override {
        return {&context().total(metric_), 1, &context().previewed(metric_)};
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
        return static_cast<double>(context().previewed(metric_));
    }

    Occupancy::Metric metric_;
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_OCCUPANCY_HPP
