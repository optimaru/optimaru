#ifndef VRP_SCORE_CONSTRAINT_ROUTE_SUMS_HPP
#define VRP_SCORE_CONSTRAINT_ROUTE_SUMS_HPP

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include "vrp/score/constraint/common.hpp"
#include "vrp/model/time_segments.hpp"

namespace vrp {
namespace detail {

// Prefix sums per list, from which the components price a move preview. The engine describes a
// candidate route as pieces of the present routes (optimaru::ListPiece); a cost that sums
// quantities per visit (load, service, driving) then takes O(pieces) instead of a walk over the
// route (UnitConstraint::piecewise_cost). All components of an assembly share one context.
// on_list_changed() only marks a list; the first preview that reads it rebuilds its sums, so phases
// without previews cost nothing.
//
// Entry k holds the totals over the first k visits, so a run [b, e) is entry e minus entry b.
// Driving counts only the legs between visits of the list (`dist` of entry k ends at visit k-1, 0
// for k <= 1): a run's inner legs are dist[e] - dist[b + 1], and revDist is the same backwards. The
// legs between pieces are looked up. They are in the profile of the list's vehicle (the first one
// for the unassigned list); a piece that goes to a vehicle of another profile is summed again
// there, O(piece).
struct RouteSumsContext final : optimaru::SharedConstraintContext {
    static constexpr const char* kKey = "vrp.route-sums.v1";

    // The totals over the first k visits, side by side because a candidate route reads all of them.
    struct Cum {
        std::int64_t load = 0;     // demand
        std::int64_t service = 0;  // service seconds
        std::int64_t penalty = 0;  // unassigned penalty
        std::int64_t dist = 0;     // internal legs, forward
        std::int64_t revDist = 0;  // internal legs, reversed
    };
    struct ListSums {
        std::vector<Cum> cum;
        // The earliest deadline over any run in O(1): minEnd[j][i] is the minimum over the 2^j
        // visits from i. A sparse table, O(n log n), built by the first deadline query after a
        // change.
        std::vector<Seconds> maxEnd;               // per visit, for the table
        std::vector<std::vector<Seconds>> minEnd;  // levels; storage kept across rebuilds
        bool minEndValid = false;
        // The time-window data (time_segments.hpp), built by the first timed query after a change.
        ListTimes times;
    };

    // The sums of a candidate route, without the closing leg.
    struct PieceWalk {
        std::int64_t load = 0;
        std::int64_t service = 0;
        std::int64_t penalty = 0;  // unassigned penalty of the visits it holds
        std::int64_t drive = 0;    // start depot -> first visit ... -> last visit
        Seconds minEnd = std::numeric_limits<Seconds>::max();
        int lastLocation = -1;
        bool any = false;
    };

    // Called from the reset of every sharing component, in any order. The first call after the
    // calculator's begin_reset() marks every list for rebuild and keeps the storage; the others do
    // nothing.
    void prepare(const VehicleRoutePlan& plan) {
        if (plan_ == &plan && preparedGeneration_ == generation) return;
        plan_ = &plan;
        vehicleCount_ = plan.vehicles.size();
        preparedGeneration_ = generation;
        needLateness_ = false;
        curves_ = LateCurves{};
        measures_ = Measures{};
        for (Slot& slot : slots_) slot.pass = 0;
        oneProfile_ = plan.durationMatrices.size() == 1;
        lists_.resize(plan.vehicles.size() + 1);  // keeps the vectors' capacity across resets
        dirty_.assign(plan.vehicles.size() + 1, 1);
        Seconds earliestDeparture = std::numeric_limits<Seconds>::max();
        for (const Vehicle& vehicle : plan.vehicles) {
            earliestDeparture = std::min(earliestDeparture, vehicle.departureTime);
        }
        // No visit's window opens after any vehicle leaves, so service starts on arrival and finish
        // times follow from the sums. A plan with breaks or several windows on a visit counts as
        // one with waiting.
        noWaiting_ = !plan.hasBreaks();
        // Whether the time-window segments apply: no breaks, one window per visit.
        timed_ = !plan.hasBreaks() && plan.oneWindowEach;
        for (const Visit& visit : plan.visits) {
            noWaiting_ = noWaiting_ && visit.minStartTime <= earliestDeparture &&
                         visit.timeWindows.size() <= 1;
        }
    }

    void on_list_changed(int list) override {
        if (list >= 0 && static_cast<std::size_t>(list) < dirty_.size()) {
            dirty_[static_cast<std::size_t>(list)] = 1;
        }
    }

    bool noWaiting() const { return noWaiting_; }
    bool timed() const { return timed_; }

    // maxEndTimeCost calls this in its on_reset(), after prepare(): candidates then get their late
    // minutes too (or, without waiting, the earliest deadline, which mostly settles them).
    void requireLateness() { needLateness_ = true; }

    // Registers a lateness curve; call it in on_reset(), after prepare(). Returns the term under
    // which the curve's sum over a route is answered (lateCurve(), preview_unit()), or -1 when
    // LateCurves::kMax curves are taken: the component then walks the route itself.
    int addLateCurve(LateCurves::Fn fn, const void* data) {
        if (curves_.count == LateCurves::kMax) return -1;
        curves_.fn[curves_.count] = fn;
        curves_.data[curves_.count] = data;
        needLateness_ = true;
        return kTermCount + curves_.count++;
    }

    std::int64_t loadOf(const optimaru::ListPiece& piece) const {
        if (piece.size() == 1) return visitOf(piece).demand;
        const ListSums& s = sums(piece.list);
        return s.cum[static_cast<std::size_t>(piece.end)].load -
               s.cum[static_cast<std::size_t>(piece.begin)].load;
    }
    std::int64_t penaltyOf(const optimaru::ListPiece& piece) const {
        if (piece.size() == 1) return visitOf(piece).unassignedPenalty();
        const ListSums& s = sums(piece.list);
        return s.cum[static_cast<std::size_t>(piece.end)].penalty -
               s.cum[static_cast<std::size_t>(piece.begin)].penalty;
    }

    // The costs of the route `vehicleIndex` (never the unassigned list) would drive with `pieces`
    // in order, one definition each for the component's piecewise_cost and for preview_unit()
    // below. The first one asked in a preview (SharedConstraintContext::preview_pass) adds the
    // candidate up in O(pieces); the others read the result. All whole numbers.
    enum Term : int {
        kCapacityTerm,
        kLatenessTerm,
        kTravelTerm,
        kVehicleEndTerm,
        kRoutedPenaltyTerm,  // unassignedVisitsCost's part of a vehicle; 0 for the unassigned list
        kTermCount           // then one term per lateness curve (addLateCurve)
    };
    // The route measures (addMeasure) come after the curves.
    static constexpr int kMaxMeasures = 5;
    static constexpr int kMeasureBase = kTermCount + LateCurves::kMax;
    static constexpr int kTermCapacity = kMeasureBase + kMaxMeasures;
    static constexpr std::uint16_t kMeasureBits =
            static_cast<std::uint16_t>(((1u << kMaxMeasures) - 1u) << kMeasureBase);

private:
    struct Slot;  // a candidate route added up (below)

public:
    // A candidate route as a measure reads it: its vehicle, its pieces and the totals. Valid only
    // during the call.
    class Route {
    public:
        const Vehicle& vehicle() const {
            return self_->plan_->vehicles[static_cast<std::size_t>(unit_)];
        }
        const VehicleRoutePlan& plan() const { return *self_->plan_; }
        const optimaru::ListPiece* pieces() const { return pieces_; }
        int pieceCount() const { return count_; }
        // The visits on the route, reload stops included.
        std::int64_t visits() const {
            std::int64_t n = 0;
            for (int i = 0; i < count_; ++i) n += pieces_[i].size();
            return n;
        }
        bool empty() const { return !slot_->walk.any; }
        std::int64_t load() const { return slot_->walk.load; }  // summed demand
        std::int64_t serviceSeconds() const { return slot_->walk.service; }
        // Driving seconds, closing leg included.
        std::int64_t travelSeconds() const { return self_->travelSeconds(unit_, *slot_); }
        // The arrival at the end depot, or the departure from the last visit. False when the plan
        // is not timed(): the measure then declines.
        bool end(Seconds& out) const {
            return self_->routeEnd(unit_, pieces_, count_, *slot_, out);
        }

    private:
        friend struct RouteSumsContext;
        Route(const RouteSumsContext* self, int unit, const optimaru::ListPiece* pieces, int count,
              Slot* slot)
            : self_(self), unit_(unit), pieces_(pieces), count_(count), slot_(slot) {}
        const RouteSumsContext* self_;
        int unit_;
        const optimaru::ListPiece* pieces_;
        int count_;
        Slot* slot_;
    };
    // The raw cost of a candidate route, a whole number. False declines, and the component writes
    // the route out.
    using MeasureFn = bool (*)(const void* data, const Route& route, std::int64_t& out);

    // Registers a measure; call it in on_reset(), after prepare(). Returns the term under which it
    // is answered (measure(), preview_unit()), or -1 when kMaxMeasures are taken: the component
    // then walks the route itself.
    int addMeasure(MeasureFn fn, const void* data) {
        if (measures_.count == kMaxMeasures) return -1;
        measures_.fn[measures_.count] = fn;
        measures_.data[measures_.count] = data;
        return kMeasureBase + measures_.count++;
    }
    // A measure's value on a candidate route, with or without a term; false when it declines.
    bool measure(int vehicleIndex, const optimaru::ListPiece* pieces, int count, MeasureFn fn,
                 const void* data, std::int64_t& out) const {
        Slot& slot = candidate(vehicleIndex, pieces, count);
        return fn(data, Route(this, vehicleIndex, pieces, count, &slot), out);
    }

    // vehicleCapacityCost on a plan without load profiles.
    std::int64_t capacityOver(int vehicleIndex, const optimaru::ListPiece* pieces,
                              int count) const {
        return capacityOver(vehicleIndex, candidate(vehicleIndex, pieces, count));
    }
    // travelTimeCost: driving seconds, closing leg included.
    std::int64_t travelSeconds(int vehicleIndex, const optimaru::ListPiece* pieces,
                               int count) const {
        return travelSeconds(vehicleIndex, candidate(vehicleIndex, pieces, count));
    }
    // The unassigned penalty of the visits on the route (unassignedVisitsCost).
    std::int64_t routedPenalty(int vehicleIndex, const optimaru::ListPiece* pieces,
                               int count) const {
        return candidate(vehicleIndex, pieces, count).walk.penalty;
    }
    // maxEndTimeCost. False when the plan is not timed(): the route then has to be walked.
    bool lateMinutes(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                     std::int64_t& out) const {
        return lateMinutes(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count),
                           out);
    }
    // A lateness curve's sum over the visits (`term` from addLateCurve). False when the plan is not
    // timed().
    bool lateCurve(int vehicleIndex, const optimaru::ListPiece* pieces, int count, int term,
                   std::int64_t& out) const {
        return lateCurve(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count), term,
                         out);
    }
    // vehicleMaxEndTimeCost. False when the plan is not timed().
    bool vehicleEndOver(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                        std::int64_t& out) const {
        return vehicleEndOver(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count),
                              out);
    }

    // Stores per term how it enters the score of `unit`
    // (SharedConstraintContext::bind_preview_terms), so that preview_unit() runs straight through
    // them.
    bool bind_preview_terms(int unit, const PreviewTerm* terms, int count) override {
        if (programs_.size() < dirty_.size()) programs_.resize(dirty_.size());
        UnitProgram& program = programs_[static_cast<std::size_t>(unit)];
        program = UnitProgram{};
        const bool pool = static_cast<std::size_t>(unit) >= vehicleCount_;
        std::uint8_t raws = 0;
        for (int i = 0; i < count; ++i) {
            const PreviewTerm& term = terms[i];
            const bool known =
                    ((term.term >= 0 && term.term < kTermCount + curves_.count) ||
                     (term.term >= kMeasureBase && term.term < kMeasureBase + measures_.count)) &&
                    (!pool || term.term == kRoutedPenaltyTerm);
            // A term of another context, one asked of the unassigned list, or one bound twice: the
            // components answer themselves.
            if (!known || program.uses(term.term)) {
                program = UnitProgram{};
                return false;
            }
            const auto t = static_cast<std::size_t>(term.term);
            program.used |= static_cast<std::uint16_t>(1u << term.term);
            switch (term.use) {
                case TermUse::Hard:
                    program.hardWeight[t] = term.hard_weight;
                    program.limit[t] = term.limit;
                    break;
                case TermUse::Soft:
                    program.softWeight[t] = term.soft_weight;
                    break;
                case TermUse::Raw:
                    program.rawIndex[t] = raws++;
                    break;
            }
        }
        return true;
    }

    bool preview_unit(int unit, const optimaru::ListPiece* pieces, int count,
                      UnitPreview& out) override {
        return curves_.count > 0 ? previewUnit<true>(unit, pieces, count, out)
                                 : previewUnit<false>(unit, pieces, count, out);
    }

private:
    template <bool kCurves>
    [[gnu::always_inline]] bool previewUnit(int unit, const optimaru::ListPiece* pieces, int count,
                                            UnitPreview& out) const {
        const UnitProgram& program = programs_[static_cast<std::size_t>(unit)];
        std::int64_t raw[kTermCount] = {};
        Slot* routeSlot = nullptr;  // the route's, for curves and measures
        // Every term of the unassigned list is 0.
        if (static_cast<std::size_t>(unit) < vehicleCount_) {
            Slot& slot = candidateOf<kCurves>(unit, pieces, count);
            routeSlot = &slot;
            raw[kCapacityTerm] = capacityOver(unit, slot);
            raw[kRoutedPenaltyTerm] = slot.walk.penalty;
            if (program.uses(kTravelTerm)) raw[kTravelTerm] = travelSeconds(unit, slot);
            if (program.uses(kLatenessTerm) &&
                !lateMinutes(unit, pieces, count, slot, raw[kLatenessTerm])) {
                return false;
            }
            if (program.uses(kVehicleEndTerm) &&
                !vehicleEndOver(unit, pieces, count, slot, raw[kVehicleEndTerm])) {
                return false;
            }
        }
        // Every term goes through every use: an unbound use has weight 0, no limit and writes to a
        // spare slot.
        bool exact = true;
        std::int64_t hard = 0;
        double total = 0.0;
        for (int t = 0; t < kTermCount; ++t) {
            const std::int64_t value = raw[t];
            // Beyond the limit the product is no longer exact: decline.
            if (value > program.limit[t] || value < -program.limit[t]) {
                exact = false;
            } else {
                hard += program.hardWeight[t] * value;
            }
            const double soft = program.softWeight[t] * static_cast<double>(value);
            total += soft;
            out.raw[program.rawIndex[t]] = value;
        }
        if constexpr (kCurves) {
            if (!priceCurves(program, unit, pieces, count, routeSlot, exact, hard, total, out)) {
                return false;
            }
        }
        // Out of line, and only for a unit that has measures.
        if ((program.used & kMeasureBits) != 0 &&
            !priceMeasures(program, unit, pieces, count, routeSlot, exact, hard, total, out)) {
            return false;
        }
        out.hard = hard;
        out.soft_total = total;
        return exact;
    }

    // The terms bound to a unit: the weight and limit of a Hard term, the weight of a Soft term,
    // the place of a Raw term's answer. An unused one keeps weight 0, no limit and the spare place.
    static constexpr std::uint8_t kSpare = SharedConstraintContext::kMaxPreviewTerms - 1;
    static constexpr std::int64_t kNoLimit = std::numeric_limits<std::int64_t>::max();
    struct UnitProgram {
        std::uint16_t used = 0;  // one bit per term
        std::int64_t hardWeight[kTermCapacity];
        std::int64_t limit[kTermCapacity];
        double softWeight[kTermCapacity];
        std::uint8_t rawIndex[kTermCapacity];
        UnitProgram() {
            for (int t = 0; t < kTermCapacity; ++t) {
                hardWeight[t] = 0;
                limit[t] = kNoLimit;
                softWeight[t] = 0.0;
                rawIndex[t] = kSpare;
            }
        }
        bool uses(int term) const { return (used & (1u << term)) != 0; }
    };
    static_assert(kTermCapacity <= 16 && kTermCapacity < kSpare, "a term's bit and its slot");

    // The lists as timeRoute() reads them.
    struct TimedLists {
        const RouteSumsContext* self;
        const std::vector<int>& elements(int list) const { return self->elementsOf(list); }
        ListTimes& times(int list) const { return self->sums(list).times; }
        const Matrix& legs(int list) const {
            return self->plan_->durationMatrices[static_cast<std::size_t>(self->profileOf(list))];
        }
    };

    // Adds up the lateness curves of a candidate as timeRoute() reports the late minutes; a null
    // `lc` adds nothing. Also usable as the sums of a timing that needs only the curves.
    struct CurveTally {
        const LateCurves* lc = nullptr;
        mutable std::int64_t curve[LateCurves::kMax] = {};
        const LateCurves* curves() const { return lc; }
        void late(std::int64_t minutes) const {
            if (lc == nullptr || minutes <= 0) return;
            for (int c = 0; c < lc->count; ++c) curve[c] += lc->of(c, minutes);
        }
        void lateSpan(const ListTimes& times, std::size_t from, std::size_t to) const {
            if (lc == nullptr) return;
            // The rows exist: every schedule of these lists is built with the curves when there are
            // any.
            const std::size_t row = times.cumLate.size();
            assert(times.cumCurve.size() == row * static_cast<std::size_t>(lc->count));
            const std::int64_t* cum = times.cumCurve.data();
            for (int c = 0; c < lc->count; ++c, cum += row) curve[c] += cum[to] - cum[from];
        }
        void visit(const Visit&, Seconds) const {}
        template <typename Piece>
        void run(const Piece&, std::size_t, std::size_t, Seconds, const Visit&, bool) const {}
    };
    // The tally of a model without curves.
    struct NoCurveTally {
        const LateCurves* curves() const { return nullptr; }
        void late(std::int64_t) const {}
        void lateSpan(const ListTimes&, std::size_t, std::size_t) const {}
    };

    // walkPieces() during timeRoute(): the same sums without service seconds and earliest deadline
    // (only plans without waiting use them), plus the lateness curves.
    template <typename Tally>
    struct FusedSums {
        const RouteSumsContext* self;
        mutable PieceWalk w;  // kept by value: the walk adds up in registers
        const Matrix* drive;
        Tally tally;
        const LateCurves* curves() const { return tally.curves(); }
        void late(std::int64_t minutes) const { tally.late(minutes); }
        void lateSpan(const ListTimes& times, std::size_t from, std::size_t to) const {
            tally.lateSpan(times, from, to);
        }
        void visit(const Visit& visit, Seconds leg) const {
            w.load += visit.demand;
            w.penalty += visit.unassignedPenalty();
            w.drive += leg;
            w.lastLocation = visit.locationIndex;
            w.any = true;
        }
        [[gnu::always_inline]] void run(const optimaru::ListPiece& piece, std::size_t b,
                                        std::size_t e, Seconds leg, const Visit& last,
                                        bool ownLegs) const {
            const Cum* const cum = self->sums(piece.list).cum.data();
            const Cum& from = cum[b];
            const Cum& to = cum[e];
            w.load += to.load - from.load;
            w.penalty += to.penalty - from.penalty;
            w.drive += leg;
            if (ownLegs) {
                w.drive += piece.reversed ? to.revDist - cum[b + 1].revDist
                                          : to.dist - cum[b + 1].dist;
            } else {
                w.drive += self->plan_->runLegs(*drive, self->elementsOf(piece.list), b, e,
                                                piece.reversed);
            }
            w.lastLocation = last.locationIndex;
            w.any = true;
        }
    };

    // A candidate route added up and, where needed, timed. One per candidate unit of a preview (at
    // most two), valid while its pass is the context's preview_pass.
    struct Slot {
        std::uint64_t pass = 0;
        int unit = -1;
        bool timedValid = false;
        bool timedWithLateness = false;
        PieceWalk walk;
        TimedRoute timed;
        std::int64_t curve[LateCurves::kMax] = {};  // the curves' sums, with a timing with lateness
    };

    // The lateness curves' terms of preview_unit() (`slot` null for the unassigned list). Out of
    // line, to keep the code without curves small.
    [[gnu::noinline]] bool priceCurves(const UnitProgram& program, int unit,
                                       const optimaru::ListPiece* pieces, int count, Slot* slot,
                                       bool& exact, std::int64_t& hard, double& total,
                                       UnitPreview& out) const {
        for (int t = kTermCount; t < kTermCount + curves_.count; ++t) {
            std::int64_t value = 0;
            if (slot != nullptr && program.uses(t) &&
                !lateCurve(unit, pieces, count, *slot, t, value)) {
                return false;
            }
            if (value > program.limit[t] || value < -program.limit[t]) {
                exact = false;
            } else {
                hard += program.hardWeight[t] * value;
            }
            const double soft = program.softWeight[t] * static_cast<double>(value);
            total += soft;
            out.raw[program.rawIndex[t]] = value;
        }
        return true;
    }

    // The measures' terms of preview_unit(), out of line like priceCurves().
    [[gnu::noinline]] bool priceMeasures(const UnitProgram& program, int unit,
                                         const optimaru::ListPiece* pieces, int count, Slot* slot,
                                         bool& exact, std::int64_t& hard, double& total,
                                         UnitPreview& out) const {
        for (int m = 0; m < measures_.count; ++m) {
            const int t = kMeasureBase + m;
            std::int64_t value = 0;
            if (slot != nullptr && program.uses(t) &&
                !measures_.fn[m](measures_.data[m], Route(this, unit, pieces, count, slot),
                                 value)) {
                return false;
            }
            if (value > program.limit[t] || value < -program.limit[t]) {
                exact = false;
            } else {
                hard += program.hardWeight[t] * value;
            }
            total += program.softWeight[t] * static_cast<double>(value);
            out.raw[program.rawIndex[t]] = value;
        }
        return true;
    }

    template <typename Tally>
    [[gnu::always_inline]] void timeFused(Slot& slot, int vehicleIndex,
                                          const optimaru::ListPiece* pieces, int count,
                                          Tally tally) const {
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        const FusedSums<Tally> sums{this, PieceWalk{}, &plan_->durationsOf(vehicle), tally};
        sums.w.lastLocation = vehicle.startLocationIndex;
        const TimedLists lists{this};
        slot.timed = timeRoute(*plan_, vehicleIndex, pieces, count, needLateness_, lists, sums);
        slot.walk = sums.w;
        if constexpr (!std::is_same_v<Tally, NoCurveTally>) {
            std::copy(sums.tally.curve, sums.tally.curve + curves_.count, slot.curve);
        }
    }
    // Out of line, to keep the hot path without curves small.
    [[gnu::noinline]] void timeWithCurves(Slot& slot, int vehicleIndex,
                                          const optimaru::ListPiece* pieces, int count) const {
        timeFused(slot, vehicleIndex, pieces, count, CurveTally{&curves_, {}});
    }
    // The candidate route of `vehicleIndex`, added up by the first call of a preview. Outside a
    // preview (and for a third unit of one) the result is valid only until the next call.
    Slot& candidate(int vehicleIndex, const optimaru::ListPiece* pieces, int count) const {
        return curves_.count > 0 ? candidateOf<true>(vehicleIndex, pieces, count)
                                 : candidateOf<false>(vehicleIndex, pieces, count);
    }
    template <bool kCurves>
    [[gnu::always_inline]] Slot& candidateOf(int vehicleIndex, const optimaru::ListPiece* pieces,
                                             int count) const {
        Slot* slot = &scratch_;
        if (preview_pass != 0) {
            if (slots_[0].pass == preview_pass && slots_[0].unit == vehicleIndex) return slots_[0];
            if (slots_[1].pass == preview_pass && slots_[1].unit == vehicleIndex) return slots_[1];
            if (slots_[0].pass != preview_pass) {
                slot = &slots_[0];
            } else if (slots_[1].pass != preview_pass) {
                slot = &slots_[1];
            }
            if (slot != &scratch_) {
                slot->pass = preview_pass;
                slot->unit = vehicleIndex;
            }
        }
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        if (timed_ && !noWaiting_ && (needLateness_ || vehicle.maxEndTime > 0)) {
            // The route must be timed anyway, and that pass gives the sums.
            if constexpr (kCurves) {
                timeWithCurves(*slot, vehicleIndex, pieces, count);
            } else {
                timeFused(*slot, vehicleIndex, pieces, count, NoCurveTally{});
            }
            slot->timedValid = true;
            slot->timedWithLateness = needLateness_;
        } else {
            // The sums alone mostly settle it (minEndSettles); timed on demand.
            slot->walk = walkPieces(vehicleIndex, pieces, count, minEndSettles());
            slot->timedValid = false;
        }
        return *slot;
    }

    // Without waiting, a route that finishes before the earliest deadline of its visits has no late
    // visit.
    bool minEndSettles() const { return noWaiting_ && needLateness_; }

    // The schedule of the candidate in `slot`, timed by the first call.
    const TimedRoute& timed(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                            Slot& slot, bool withLateness) const {
        if (!slot.timedValid || (withLateness && !slot.timedWithLateness)) {
            retime(vehicleIndex, pieces, count, slot, withLateness || needLateness_);
        }
        return slot.timed;
    }
    // Out of line: candidate() has timed most candidates already, and inlining this would slow
    // every caller of timed().
    [[gnu::noinline]] void retime(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                                  Slot& slot, bool withLateness) const {
        const TimedLists lists{this};
        if (curves_.count > 0) {
            const CurveTally tally{&curves_, {}};
            slot.timed = timeRoute(*plan_, vehicleIndex, pieces, count, withLateness, lists, tally);
            std::copy(tally.curve, tally.curve + curves_.count, slot.curve);
        } else {
            slot.timed = timeRoute(*plan_, vehicleIndex, pieces, count, withLateness, lists);
        }
        slot.timedValid = true;
        slot.timedWithLateness = withLateness;
    }

    std::int64_t capacityOver(int vehicleIndex, const Slot& slot) const {
        return std::max<std::int64_t>(
                0,
                slot.walk.load - plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].capacity);
    }
    std::int64_t travelSeconds(int vehicleIndex, const Slot& slot) const {
        if (!slot.walk.any) return 0;
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        return slot.walk.drive +
               vehicle.endLeg(plan_->durationsOf(vehicle), slot.walk.lastLocation);
    }
    bool lateMinutes(int vehicleIndex, const optimaru::ListPiece* pieces, int count, Slot& slot,
                     std::int64_t& out) const {
        if (minEndSettles()) {
            const PieceWalk& w = slot.walk;
            const Seconds finish =
                    plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].departureTime +
                    w.drive + w.service;
            if (!w.any || finish <= w.minEnd) {
                out = 0;
                return true;
            }
        }
        if (!timed_) return false;
        out = timed(vehicleIndex, pieces, count, slot, /*withLateness=*/true).lateMinutes;
        return true;
    }
    bool lateCurve(int vehicleIndex, const optimaru::ListPiece* pieces, int count, Slot& slot,
                   int term, std::int64_t& out) const {
        const int c = term - kTermCount;
        if (c < 0 || c >= curves_.count) return false;
        if (minEndSettles()) {
            // As in lateMinutes(): no visit is late, so no curve adds anything.
            const PieceWalk& w = slot.walk;
            const Seconds finish =
                    plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].departureTime +
                    w.drive + w.service;
            if (!w.any || finish <= w.minEnd) {
                out = 0;
                return true;
            }
        }
        if (!timed_) return false;
        timed(vehicleIndex, pieces, count, slot, /*withLateness=*/true);
        out = slot.curve[c];
        return true;
    }
    const LateCurves* curvesOrNull() const { return curves_.count > 0 ? &curves_ : nullptr; }
    bool vehicleEndOver(int vehicleIndex, const optimaru::ListPiece* pieces, int count, Slot& slot,
                        std::int64_t& out) const {
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        if (vehicle.maxEndTime <= 0) {
            out = 0;
            return true;
        }
        Seconds end;
        if (!routeEnd(vehicleIndex, pieces, count, slot, end)) return false;
        out = std::max<Seconds>(0, end - vehicle.maxEndTime);
        return true;
    }
    // When the candidate route ends (TimedRoute::end). False when the plan is not timed() and has
    // waiting.
    bool routeEnd(int vehicleIndex, const optimaru::ListPiece* pieces, int count, Slot& slot,
                  Seconds& end) const {
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        if (noWaiting_) {
            // Nothing waits: the route ends at its finish plus the closing leg.
            const PieceWalk& w = slot.walk;
            end = vehicle.departureTime;
            if (w.any) {
                end += w.drive + w.service +
                       vehicle.endLeg(plan_->durationsOf(vehicle), w.lastLocation);
            }
        } else if (timed_) {
            end = timed(vehicleIndex, pieces, count, slot, /*withLateness=*/false).end;
        } else {
            return false;
        }
        return true;
    }

    PieceWalk walkPieces(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                         bool withMinEnd) const {
        PieceWalk w;
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        const Matrix& drive = plan_->durationsOf(vehicle);
        int previousLocation = vehicle.startLocationIndex;
        for (int i = 0; i < count; ++i) {
            const optimaru::ListPiece& piece = pieces[i];
            if (piece.size() <= 0) continue;
            if (piece.size() == 1) {
                // Read a single visit directly. Asking its list would rebuild that list's sums,
                // which is costly for a large unassigned list.
                const Visit& visit = visitOf(piece);
                w.load += visit.demand;
                w.service += visit.serviceDuration;
                w.penalty += visit.unassignedPenalty();
                if (withMinEnd) w.minEnd = std::min(w.minEnd, visit.maxEndTime);
                w.drive += drive[static_cast<std::size_t>(previousLocation)]
                                [static_cast<std::size_t>(visit.locationIndex)];
                previousLocation = visit.locationIndex;
                w.any = true;
                continue;
            }
            ListSums& s = sums(piece.list);
            const std::vector<int>& elements = elementsOf(piece.list);
            const std::size_t b = static_cast<std::size_t>(piece.begin);
            const std::size_t e = static_cast<std::size_t>(piece.end);
            const Cum& from = s.cum[b];
            const Cum& to = s.cum[e];
            w.load += to.load - from.load;
            w.service += to.service - from.service;
            w.penalty += to.penalty - from.penalty;
            if (withMinEnd) w.minEnd = std::min(w.minEnd, minEndOf(s, b, e));
            const int first = elements[piece.reversed ? e - 1 : b];
            const int last = elements[piece.reversed ? b : e - 1];
            w.drive += drive[static_cast<std::size_t>(previousLocation)][static_cast<std::size_t>(
                    plan_->visits[static_cast<std::size_t>(first)].locationIndex)];
            if (oneProfile_ || profileOf(piece.list) == vehicle.profileIndex) {
                w.drive += piece.reversed ? to.revDist - s.cum[b + 1].revDist
                                          : to.dist - s.cum[b + 1].dist;
            } else {
                w.drive += plan_->runLegs(drive, elements, b, e, piece.reversed);
            }
            previousLocation = plan_->visits[static_cast<std::size_t>(last)].locationIndex;
            w.any = true;
        }
        w.lastLocation = previousLocation;
        return w;
    }

    // The visit of a single-element piece, detached or in a list.
    const Visit& visitOf(const optimaru::ListPiece& piece) const {
        const int visit = piece.detached()
                                  ? piece.begin
                                  : elementsOf(piece.list)[static_cast<std::size_t>(piece.begin)];
        return plan_->visits[static_cast<std::size_t>(visit)];
    }
    // The profile the sums of `list` use: its vehicle's, or the first for the unassigned list.
    int profileOf(int list) const {
        return static_cast<std::size_t>(list) >= vehicleCount_
                       ? 0
                       : plan_->vehicles[static_cast<std::size_t>(list)].profileIndex;
    }
    const std::vector<int>& elementsOf(int list) const {
        return static_cast<std::size_t>(list) >= vehicleCount_
                       ? plan_->unassignedVisitIndices
                       : plan_->vehicles[static_cast<std::size_t>(list)].visitIndices;
    }

    // The sums of `list`, rebuilt first if it changed.
    ListSums& sums(int list) const {
        if (dirty_[static_cast<std::size_t>(list)]) rebuild(list);
        return lists_[static_cast<std::size_t>(list)];
    }

    [[gnu::noinline]] void rebuild(int list) const {
        dirty_[static_cast<std::size_t>(list)] = 0;
        const std::vector<int>& elements = elementsOf(list);
        ListSums& s = lists_[static_cast<std::size_t>(list)];
        const std::size_t n = elements.size();
        // The unassigned list gets every sum too: a run of it moved into a route is read for
        // service, legs and deadlines.
        s.cum.resize(n + 1);
        s.cum[0] = Cum{};
        s.maxEnd.resize(n);
        s.minEndValid = false;
        s.times.invalidate();
        const Matrix& drive = plan_->durationMatrices[static_cast<std::size_t>(profileOf(list))];
        int previousLocation = -1;
        for (std::size_t k = 0; k < n; ++k) {
            const Visit& visit = plan_->visits[static_cast<std::size_t>(elements[k])];
            const auto here = static_cast<std::size_t>(visit.locationIndex);
            const auto before = static_cast<std::size_t>(previousLocation);
            const Cum& upTo = s.cum[k];
            s.cum[k + 1] = Cum{upTo.load + visit.demand, upTo.service + visit.serviceDuration,
                               upTo.penalty + visit.unassignedPenalty(),
                               upTo.dist + (k == 0 ? 0 : drive[before][here]),
                               upTo.revDist + (k == 0 ? 0 : drive[here][before])};
            s.maxEnd[k] = visit.maxEndTime;
            previousLocation = visit.locationIndex;
        }
    }

    static void buildMinEnd(ListSums& s) {
        const std::size_t n = s.maxEnd.size();
        std::size_t levels = 1;
        for (std::size_t span = 2; span <= n; span *= 2) ++levels;
        s.minEnd.resize(levels);
        s.minEnd[0].assign(s.maxEnd.begin(), s.maxEnd.end());
        std::size_t span = 2;
        for (std::size_t j = 1; j < levels; ++j, span *= 2) {
            const std::vector<Seconds>& previous = s.minEnd[j - 1];
            std::vector<Seconds>& level = s.minEnd[j];
            level.resize(n - span + 1);
            for (std::size_t i = 0; i + span <= n; ++i) {
                level[i] = std::min(previous[i], previous[i + span / 2]);
            }
        }
        s.minEndValid = true;
    }

    // Earliest deadline over [begin, end), end > begin: the two largest power-of-two windows that
    // cover the run.
    static Seconds minEndOf(ListSums& s, std::size_t begin, std::size_t end) {
        if (!s.minEndValid) buildMinEnd(s);
        const std::size_t length = end - begin;
        std::size_t level = 0;
        while ((std::size_t{2} << level) <= length) ++level;
        const std::vector<Seconds>& table = s.minEnd[level];
        return std::min(table[begin], table[end - (std::size_t{1} << level)]);
    }

    const VehicleRoutePlan* plan_ = nullptr;
    std::size_t vehicleCount_ = 0;  // plan_->vehicles.size(), read on every candidate
    std::uint64_t preparedGeneration_ = 0;
    // Written by const previews, like lists_: one context serves one search thread.
    mutable Slot slots_[2];
    mutable Slot scratch_;               // a candidate outside a preview
    std::vector<UnitProgram> programs_;  // per unit: the terms bound at the last reset
    bool needLateness_ = false;
    LateCurves curves_;  // asked for at the last reset (addLateCurve)
    struct Measures {
        int count = 0;
        MeasureFn fn[kMaxMeasures] = {};
        const void* data[kMaxMeasures] = {};
    };
    Measures measures_;  // asked for at the last reset (addMeasure)
    mutable std::vector<ListSums> lists_;
    mutable std::vector<char> dirty_;  // per list: changed since its sums were built
    bool noWaiting_ = false;
    bool timed_ = false;      // no breaks, one window per visit: timeRoute() applies
    bool oneProfile_ = true;  // every vehicle drives on one matrix
};

// The base of a component that reads the shared sums, over a unit or a global constraint. It
// prepares the context at reset: in on_reset() for a unit constraint, in reset() before
// resetWithSums() for a global one.
template <typename Base>
struct WithRouteSums : Base {
    using Base::Base;

    const char* shared_context_key() const override { return RouteSumsContext::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<RouteSumsContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        sums_ = static_cast<RouteSumsContext*>(&context);
    }
    bool supports_piecewise_preview() const override { return true; }

protected:
    RouteSumsContext* sums_ = nullptr;
};

struct SummedUnitConstraint : WithRouteSums<PerVehicleConstraint> {
    using WithRouteSums<PerVehicleConstraint>::WithRouteSums;
    void on_reset(const VehicleRoutePlan& plan) override {
        PerVehicleConstraint::on_reset(plan);  // the vehicles scope
        this->sums_->prepare(plan);
    }
};
// Base of a per-vehicle component whose raw cost is a measure of the route
// (RouteSumsContext::addMeasure). `Derived` gives
//
//     bool measure(const RouteSumsContext::Route& route, std::int64_t& out) const;
//
// and a cost() on the written-out route, used when the measure declines. It may hide
// measurable(plan) to take no measure on a plan where it would always decline. Past
// RouteSumsContext::kMaxMeasures the component is asked on its own (piecewise_cost).
template <typename Derived>
struct MeasuredUnitConstraint : SummedUnitConstraint {
    using SummedUnitConstraint::SummedUnitConstraint;

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        // Take no place when the component is never asked (weight 0, or no vehicle in scope) or
        // would always decline: one declined measure sends the whole preview of the unit to the
        // general path.
        const std::vector<int>* scope = this->scoped_units();
        term_ = this->weight != 0.0 && scope != nullptr && !scope->empty() &&
                                static_cast<const Derived*>(this)->measurable(plan)
                        ? this->sums_->addMeasure(&measureOf, this)
                        : -1;
    }
    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        std::int64_t raw = 0;
        if (!this->sums_->measure(unit, pieces, count, &measureOf, this, raw)) return false;
        out = static_cast<double>(raw);
        return true;
    }
    int preview_term() const override { return term_; }

    // Whether measure() can answer on this plan at all. Asked in on_reset(), after the scope is
    // set.
    bool measurable(const VehicleRoutePlan& /*plan*/) const { return true; }

private:
    static bool measureOf(const void* self, const RouteSumsContext::Route& route,
                          std::int64_t& out) {
        return static_cast<const Derived*>(self)->measure(route, out);
    }
    int term_ = -1;  // the context's term for the measure, -1 before a reset or past kMaxMeasures
};

struct SummedGlobalConstraint : WithRouteSums<VrpGlobalConstraint> {
    using WithRouteSums<VrpGlobalConstraint>::WithRouteSums;
    void reset(const VehicleRoutePlan& plan,
               const std::vector<std::vector<int>>& members_per_unit) final {
        this->sums_->prepare(plan);
        resetWithSums(plan, members_per_unit);
    }
    // reset() with the shared sums already prepared.
    virtual void resetWithSums(const VehicleRoutePlan& plan,
                               const std::vector<std::vector<int>>& members_per_unit) = 0;
};

}  // namespace detail
}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_ROUTE_SUMS_HPP
