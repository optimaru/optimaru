#ifndef OP_SCORE_CONSTRAINT_TROLLEY_LOADS_HPP
#define OP_SCORE_CONSTRAINT_TROLLEY_LOADS_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "op/model/domain.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/preview_slots.hpp"

namespace op {

namespace detail {

// ---------------------------------------------------------------------------
// TrolleyLoads -- one view of the trolleys for every component
// ---------------------------------------------------------------------------
// The four components read two things off a trolley: the walk along its picks
// and what every order takes on it. They share this context:
//   - per trolley, the distances summed along the walk in both directions, so
//     a run of it has its length in one subtraction;
//   - per (order, trolley), the volume and the number of picks, and from them
//     the buckets a trolley needs and the orders it carries.
// A changed list is marked (on_list_changed) and taken up when a component
// next reads it. A move preview (the sequence shape's piecewise contract)
// joins the runs of the candidate list in one distance each, and looks only
// at the orders of the picks that leave the trolley or join it. The
// order-consolidation move (solver.cpp) reads the (order, trolley) tables
// too, after settle().
struct TrolleyLoads final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "op.trolley-loads.v1";

    // The raw figures of one trolley.
    struct Totals {
        std::int64_t outbound = 0;  // meters: start -> first pick -> ... -> last pick
        std::int64_t back = 0;      // meters: last pick -> start
        std::int64_t buckets = 0;   // needed; every order rounds up on its own
        std::int64_t orders = 0;    // distinct orders carried
    };

    void prepare(const OrderPickingSolution& solution) {
        if (!claimReset()) return;
        solution_ = &solution;
        const std::size_t trolleyCount = solution.trolleys.size();
        const std::size_t orderCount = solution.orders.size();
        picks_.clear();
        for (const PickTask& task : solution.pickTasks)
            picks_.push_back({task.location, task.orderIndex, task.volume});
        volume_.assign(orderCount * trolleyCount, 0);
        count_.assign(orderCount * trolleyCount, 0);
        trolleysOf_.assign(orderCount, 0);
        changedVolume_.assign(orderCount, 0);
        changedCount_.assign(orderCount, 0);
        changed_.clear();
        trolleys_.resize(trolleyCount);
        stale_.clear();
        for (std::size_t t = 0; t < trolleyCount; ++t) {
            trolleys_[t].picks.clear();
            trolleys_[t].along.assign(1, Sums{});
            trolleys_[t].totals = Totals{};
            trolleys_[t].stale = true;
            stale_.push_back(static_cast<int>(t));
        }
        slots_.clear();
    }

    void on_list_changed(int trolley) override {
        if (trolleys_[trolley].stale) return;
        trolleys_[trolley].stale = true;
        stale_.push_back(trolley);
    }

    // `trolley` holding `members`: the kept figures when that is what it
    // holds now, a walk otherwise.
    Totals holding(int trolley, const std::vector<int>& members) const {
        const TrolleyState& now = taken(trolley);
        if (now.picks == members) return now.totals;
        Totals totals;
        const Trolley& facts = solution_->trolleys[trolley];
        const Pick start = startOf(facts);
        const Pick* previous = &start;
        for (const int pick : members) {
            totals.outbound += meters(*previous, picks_[pick]);
            previous = &picks_[pick];
            change(pick, +1);
        }
        // An empty trolley never leaves its start, whatever the table says of it.
        totals.back = members.empty() ? 0 : meters(*previous, start);
        takeChanges([&](int /*order*/, std::int64_t volume, int /*count*/) {
            totals.buckets +=
                    ScoreCalculator::calculateOrderRequiredBuckets(volume, facts.bucketCapacity);
            ++totals.orders;
        });
        return totals;
    }

    // `trolley` holding the pieces of a previewed move.
    const Totals& candidate(int trolley, const optimaru::ListPiece* pieces, int count) const {
        const auto claim = slots_.claim(preview_pass, trolley);
        if (!claim.fresh) return claim.value;
        const TrolleyState& now = taken(trolley);
        const Trolley& facts = solution_->trolleys[trolley];
        Totals& totals = claim.value;
        totals = now.totals;
        totals.outbound = 0;
        const Pick start = startOf(facts);
        const Pick* previous = &start;
        for (int p = 0; p < count; ++p) {
            const optimaru::ListPiece& piece = pieces[p];
            if (piece.detached()) {
                totals.outbound += meters(*previous, picks_[piece.begin]);
                previous = &picks_[piece.begin];
                continue;
            }
            const TrolleyState& from = taken(piece.list);
            const Pick& first = picks_[from.picks[piece.reversed ? piece.end - 1 : piece.begin]];
            const Pick& last = picks_[from.picks[piece.reversed ? piece.begin : piece.end - 1]];
            const Sums inside = from.along[piece.end] - from.along[piece.begin + 1];
            totals.outbound +=
                    meters(*previous, first) + (piece.reversed ? inside.backward : inside.forward);
            previous = &last;
        }
        totals.back = previous == &start ? 0 : meters(*previous, start);

        optimaru::for_each_piece_change(
                trolley, static_cast<int>(now.picks.size()), pieces, count,
                [&](int begin, int end) {
                    for (int i = begin; i < end; ++i) change(now.picks[i], -1);
                },
                [&](const optimaru::ListPiece& piece) {
                    if (piece.detached()) {
                        change(piece.begin, +1);
                        return;
                    }
                    const std::vector<int>& picks = trolleys_[piece.list].picks;
                    for (int i = piece.begin; i < piece.end; ++i) change(picks[i], +1);
                });
        takeChanges([&](int order, std::int64_t volume, int picks) {
            const std::size_t at = cell(order, trolley);
            totals.buckets += ScoreCalculator::calculateOrderRequiredBuckets(volume_[at] + volume,
                                                                             facts.bucketCapacity) -
                              ScoreCalculator::calculateOrderRequiredBuckets(volume_[at],
                                                                             facts.bucketCapacity);
            totals.orders += (count_[at] + picks > 0) - (count_[at] > 0);
        });
        return totals;
    }

    // Takes up every changed list. A move that reads the tables below calls
    // it first; while it edits lists the tables stay as they were.
    void settle() const {
        while (!stale_.empty()) taken(stale_.back());
    }
    int trolleysOf(int order) const { return trolleysOf_[order]; }
    int picksOn(int order, int trolley) const { return count_[cell(order, trolley)]; }
    std::int64_t volumeOn(int order, int trolley) const { return volume_[cell(order, trolley)]; }
    std::int64_t bucketsNeeded(int trolley) const { return trolleys_[trolley].totals.buckets; }

private:
    // What the walk reads of a pick task.
    struct Pick {
        WarehouseLocation location;
        int order;
        int volume;
    };
    // What adds up along the walk.
    struct Sums {
        std::int64_t forward = 0;   // meters from the start through the picks
        std::int64_t backward = 0;  // meters from the last pick back to the first

        Sums operator+(const Sums& more) const {
            return {forward + more.forward, backward + more.backward};
        }
        Sums operator-(const Sums& less) const {
            return {forward - less.forward, backward - less.backward};
        }
    };
    struct TrolleyState {
        bool stale = true;
        std::vector<int> picks;   // as taken up last
        std::vector<Sums> along;  // [k]: over the first k picks
        Totals totals;
    };

    std::size_t cell(int order, int trolley) const {
        return static_cast<std::size_t>(order) * trolleys_.size() + trolley;
    }
    // Where the walk starts and ends, as a pick of no order.
    static Pick startOf(const Trolley& trolley) { return {trolley.location, -1, 0}; }
    std::int64_t meters(const Pick& from, const Pick& to) const {
        return calculateDistance(solution_->warehouse, from.location, to.location);
    }

    // What the walk from one pick on to the next adds.
    Sums leg(const Pick& from, const Pick& to) const {
        return {meters(from, to), meters(to, from)};
    }
    Sums firstLeg(const Pick& start, const Pick& to) const { return {meters(start, to), 0}; }

    // The orders whose picks change, with the net change of each.
    void change(int pick, int sign) const {
        const Pick& task = picks_[pick];
        if (changedCount_[task.order] == 0 && changedVolume_[task.order] == 0)
            changed_.push_back(task.order);
        changedCount_[task.order] += sign;
        changedVolume_[task.order] += std::int64_t{sign} * task.volume;
    }
    // onChange(order, volume, picks) for every order with a net change, which
    // is forgotten. An order can be listed twice (its changes met at zero in
    // between); the second time nothing is left of it.
    template <typename OnChange>
    void takeChanges(OnChange&& onChange) const {
        for (const int order : changed_) {
            const std::int64_t volume = changedVolume_[order];
            const int picks = changedCount_[order];
            changedVolume_[order] = 0;
            changedCount_[order] = 0;
            if (volume != 0 || picks != 0) onChange(order, volume, picks);
        }
        changed_.clear();
    }

    const TrolleyState& taken(int trolley) const {
        TrolleyState& state = trolleys_[trolley];
        if (state.stale) takeUp(trolley, state);
        return state;
    }
    // Takes up a changed list: the picks between the unchanged head and the
    // unchanged tail are walked again, the sums of the tail shift.
    void takeUp(int trolley, TrolleyState& state) const {
        const Trolley& facts = solution_->trolleys[trolley];
        std::vector<int>& kept = state.picks;
        const std::vector<int>& picks = facts.pickTaskIndices;
        const std::size_t shorter = std::min(kept.size(), picks.size());
        std::size_t head = 0;
        while (head < shorter && kept[head] == picks[head]) ++head;
        std::size_t tail = 0;
        while (tail < shorter - head &&
               kept[kept.size() - 1 - tail] == picks[picks.size() - 1 - tail])
            ++tail;

        for (std::size_t i = head; i < kept.size() - tail; ++i) change(kept[i], -1);
        for (std::size_t i = head; i < picks.size() - tail; ++i) change(picks[i], +1);
        takeChanges([&](int order, std::int64_t volume, int count) {
            const std::size_t at = cell(order, trolley);
            state.totals.buckets += ScoreCalculator::calculateOrderRequiredBuckets(
                                            volume_[at] + volume, facts.bucketCapacity) -
                                    ScoreCalculator::calculateOrderRequiredBuckets(
                                            volume_[at], facts.bucketCapacity);
            const int carried = (count_[at] + count > 0) - (count_[at] > 0);
            state.totals.orders += carried;
            trolleysOf_[order] += carried;
            volume_[at] += volume;
            count_[at] += count;
        });

        // along[k + 1] is the walk through pick k.
        std::vector<Sums>& along = state.along;
        const auto changedAt = along.begin() + static_cast<std::ptrdiff_t>(head) + 1;
        if (picks.size() >= kept.size())
            along.insert(changedAt, picks.size() - kept.size(), Sums{});
        else
            along.erase(changedAt,
                        changedAt + static_cast<std::ptrdiff_t>(kept.size() - picks.size()));
        kept = picks;
        const Pick start = startOf(facts);
        const auto through = [&](std::size_t k) {
            const Pick& pick = picks_[kept[k]];
            return along[k] + (k == 0 ? firstLeg(start, pick) : leg(picks_[kept[k - 1]], pick));
        };
        const std::size_t tailAt = kept.size() - tail;
        for (std::size_t k = head; k < tailAt; ++k) along[k + 1] = through(k);
        if (tail > 0) {
            const Sums shift = through(tailAt) - along[tailAt + 1];
            for (std::size_t k = tailAt; k < kept.size(); ++k) along[k + 1] = along[k + 1] + shift;
        }
        state.totals.outbound = along.back().forward;
        state.totals.back = kept.empty() ? 0 : meters(picks_[kept.back()], start);
        state.stale = false;
        // Usually the last one marked.
        for (std::size_t i = stale_.size(); i-- > 0;) {
            if (stale_[i] != trolley) continue;
            stale_[i] = stale_.back();
            stale_.pop_back();
            break;
        }
    }

    const OrderPickingSolution* solution_ = nullptr;
    std::vector<Pick> picks_;
    mutable std::vector<TrolleyState> trolleys_;
    mutable std::vector<int> stale_;
    // Per (order, trolley), over the picks taken up.
    mutable std::vector<std::int64_t> volume_;
    mutable std::vector<int> count_;
    mutable std::vector<int> trolleysOf_;  // per order
    // Scratch, per order, zero between calls.
    mutable std::vector<std::int64_t> changedVolume_;
    mutable std::vector<int> changedCount_;
    mutable std::vector<int> changed_;
    mutable optimaru::PreviewSlots<Totals> slots_;
};

}  // namespace detail

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_TROLLEY_LOADS_HPP
