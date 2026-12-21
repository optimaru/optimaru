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

// ---------------------------------------------------------------------------
// RouteSumsContext -- per-list prefix sums behind the piecewise previews
// ---------------------------------------------------------------------------
// The engine previews a move by describing each candidate route as pieces of
// the routes as they are now (optimaru::ListPiece) and asking every component
// what it would cost. A component whose cost sums per-visit quantities along
// the route (load, service, driving between neighbours) answers from these
// prefix sums in O(pieces) instead of writing the route out and walking it;
// see UnitConstraint::piecewise_cost. The sums are held once per
// assembly: the components share this context through the engine's
// shared-context mechanism, and the calculator tells it once per list change
// through on_list_changed(), however many components read it. A changed list is
// only marked then and rebuilt on the first preview that reads it, so phases
// that never preview (construction, a repair's own insertions) pay nothing.
//
// Entry k of a list's sums holds the totals over the first k visits of the
// list, so a run [b, e) is entry e minus entry b. Driving is kept as the
// list's internal legs only (dist of entry k = drive into visit k-1 from
// visit k-2, zero for k <= 1), so the internal distance of [b, e) is dist[e] -
// dist[b + 1]; revDist is the same for the reversed traversal. The leg
// into a piece's first visit and out of its last are looked up per piece.
// The legs are in the profile of the list's vehicle (the first profile for
// the pool); a piece that lands in a vehicle of another profile has its
// internal legs added up again in that profile, O(piece).
struct RouteSumsContext final : optimaru::SharedConstraintContext {
    static constexpr const char* kKey = "vrp.route-sums.v1";

    // The totals over the first k visits of a list: one entry per k, side by
    // side, since a candidate route reads all of them at both ends of a run.
    struct Cum {
        std::int64_t load = 0;     // demand
        std::int64_t service = 0;  // service seconds
        std::int64_t penalty = 0;  // unassigned penalty
        std::int64_t dist = 0;     // internal legs, forward
        std::int64_t revDist = 0;  // internal legs, reversed
    };
    struct ListSums {
        std::vector<Cum> cum;
        // Earliest deadline over any run [b, e) in O(1): minEnd[j][i] is the
        // minimum over the 2^j visits from i (a sparse table, O(n log n),
        // built on the first deadline query after a change: an assembly
        // without the lateness component, or a plan with waiting, never asks).
        std::vector<Seconds> maxEnd;               // per visit, for the table
        std::vector<std::vector<Seconds>> minEnd;  // levels; storage kept across rebuilds
        bool minEndValid = false;
        // The time-window data of the list (time_segments.hpp), built on
        // the first timed query that needs it after a change.
        ListTimes times;
    };

    // What a candidate route made of pieces adds up to, closing leg excluded.
    struct PieceWalk {
        std::int64_t load = 0;
        std::int64_t service = 0;
        std::int64_t penalty = 0;  // unassigned penalty of the visits it holds
        std::int64_t drive = 0;    // start depot -> first visit ... -> last visit
        Seconds minEnd = std::numeric_limits<Seconds>::max();
        int lastLocation = -1;
        bool any = false;
    };

    // The plan this solve scores. Called from every sharing component's
    // reset, unit and global alike, in whatever order the calculator resets
    // them; the first call after the calculator's begin_reset() marks every
    // list for rebuild (a reset follows every rejected compound move, so the
    // tables keep their storage), later ones are no-ops.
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
        // No visit's window opens after any vehicle leaves: arrival is always
        // the service start, so finish times follow from the sums alone.
        // Several windows on a visit or a break on a route move finish times
        // the sums cannot see, so such a plan counts as one with waiting.
        noWaiting_ = !plan.hasBreaks();
        // The time-window segments follow the schedule walk of a plan without
        // breaks whose visits have one window each (schedule.hpp).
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

    // Said by maxEndTimeCost in its on_reset(), after prepare(): the late
    // minutes of a candidate route's visits will be asked, so the pass that
    // adds up a candidate works them out too (or, on a plan without waiting,
    // the earliest deadline that mostly settles them).
    void requireLateness() { needLateness_ = true; }

    // A lateness curve (LateCurves: f of a late visit's minutes),
    // asked for by a component in its on_reset(), after prepare(). Returns
    // the term the curve's sum over a route is answered under (lateCurve(),
    // preview_unit()), or -1 when LateCurves::kMax curves are taken already:
    // the component then walks the route itself. The timing pass of a
    // candidate adds the curves up on the visits it times and reads the rest
    // from the lists' schedules, as it does the late minutes.
    int addLateCurve(LateCurves::Fn fn, const void* data) {
        if (curves_.count == LateCurves::kMax) return -1;
        curves_.fn[curves_.count] = fn;
        curves_.data[curves_.count] = data;
        needLateness_ = true;
        return kTermCount + curves_.count++;
    }

    // Demand / unassigned penalty of one piece.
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

    // --- The costs read from a candidate route -------------------------------
    // The route `vehicleIndex` (a vehicle, never the pool) would drive holding
    // `pieces` in order. One definition each, read by the component of that
    // name (its piecewise_cost) and by preview_unit() below, which adds up
    // all of a vehicle's in one call. Whichever asks first in a preview
    // (SharedConstraintContext::preview_pass) adds the candidate up, once, in
    // O(pieces); the others read the result, whatever the order they ask in.
    // Whole numbers all: loads, seconds, minutes.
    enum Term : int {
        kCapacityTerm,
        kLatenessTerm,
        kTravelTerm,
        kVehicleEndTerm,
        kRoutedPenaltyTerm,  // unassignedVisitsCost's part of a vehicle; 0 for the pool
        kTermCount           // then one term per lateness curve (addLateCurve)
    };
    // The route measures (addMeasure) come after the curves' places.
    static constexpr int kMaxMeasures = 5;
    static constexpr int kMeasureBase = kTermCount + LateCurves::kMax;
    static constexpr int kTermCapacity = kMeasureBase + kMaxMeasures;
    static constexpr std::uint16_t kMeasureBits =
            static_cast<std::uint16_t>(((1u << kMaxMeasures) - 1u) << kMeasureBase);

private:
    struct Slot;  // a candidate route added up (below)

public:
    // A candidate route as a measure reads it (addMeasure): its vehicle, its
    // pieces and the totals the context adds up for every candidate anyway.
    // Valid for the call it is handed to.
    class Route {
    public:
        const Vehicle& vehicle() const {
            return self_->plan_->vehicles[static_cast<std::size_t>(unit_)];
        }
        const VehicleRoutePlan& plan() const { return *self_->plan_; }
        const optimaru::ListPiece* pieces() const { return pieces_; }
        int pieceCount() const { return count_; }
        // The visits on the route, reload stops included: a measure that
        // counts stops leaves out the reload stops itself (maxStopsCost
        // takes no measure on a plan that has any).
        std::int64_t visits() const {
            std::int64_t n = 0;
            for (int i = 0; i < count_; ++i) n += pieces_[i].size();
            return n;
        }
        bool empty() const { return !slot_->walk.any; }
        std::int64_t load() const { return slot_->walk.load; }  // summed demand
        std::int64_t serviceSeconds() const { return slot_->walk.service; }
        // The driving seconds, closing leg included (travelTimeCost's).
        std::int64_t travelSeconds() const { return self_->travelSeconds(unit_, *slot_); }
        // When the route ends: the last visit's departure, or the arrival at
        // the end depot. False when the plan's schedules cannot be read from
        // the sums (RouteSumsContext::timed()): the measure declines then.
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
    // A measure: the raw cost of a vehicle's candidate route, a whole
    // number; false declines (the component then writes the route out).
    using MeasureFn = bool (*)(const void* data, const Route& route, std::int64_t& out);

    // A per-vehicle quantity of a candidate route, asked for by a component
    // in its on_reset(), after prepare(). Returns the term it is answered
    // under (measure(), preview_unit()), or -1 when kMaxMeasures are taken
    // already: the component then walks the route itself. A preview prices
    // it with the other terms of the unit, in the same call.
    int addMeasure(MeasureFn fn, const void* data) {
        if (measures_.count == kMaxMeasures) return -1;
        measures_.fn[measures_.count] = fn;
        measures_.data[measures_.count] = data;
        return kMeasureBase + measures_.count++;
    }
    // A measure's value on a vehicle's candidate route, whether or not it
    // has a term; false when it declines.
    bool measure(int vehicleIndex, const optimaru::ListPiece* pieces, int count, MeasureFn fn,
                 const void* data, std::int64_t& out) const {
        Slot& slot = candidate(vehicleIndex, pieces, count);
        return fn(data, Route(this, vehicleIndex, pieces, count, &slot), out);
    }

    // vehicleCapacityCost on a plan without load profiles: the demand over the capacity.
    std::int64_t capacityOver(int vehicleIndex, const optimaru::ListPiece* pieces,
                              int count) const {
        return capacityOver(vehicleIndex, candidate(vehicleIndex, pieces, count));
    }
    // travelTimeCost: the driving seconds, closing leg included.
    std::int64_t travelSeconds(int vehicleIndex, const optimaru::ListPiece* pieces,
                               int count) const {
        return travelSeconds(vehicleIndex, candidate(vehicleIndex, pieces, count));
    }
    // unassignedVisitsCost: the unassigned penalty of the visits the route holds.
    std::int64_t routedPenalty(int vehicleIndex, const optimaru::ListPiece* pieces,
                               int count) const {
        return candidate(vehicleIndex, pieces, count).walk.penalty;
    }
    // maxEndTimeCost: the late minutes of the visits. False when the plan is
    // not timed(): the route has to be written out and walked.
    bool lateMinutes(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                     std::int64_t& out) const {
        return lateMinutes(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count),
                           out);
    }
    // A lateness curve's sum over the visits (`term` as addLateCurve gave
    // it). False when the plan is not timed().
    bool lateCurve(int vehicleIndex, const optimaru::ListPiece* pieces, int count, int term,
                   std::int64_t& out) const {
        return lateCurve(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count), term,
                         out);
    }
    // vehicleMaxEndTimeCost: the seconds the route ends past the vehicle's
    // deadline. False when the plan is not timed().
    bool vehicleEndOver(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                        std::int64_t& out) const {
        return vehicleEndOver(vehicleIndex, pieces, count, candidate(vehicleIndex, pieces, count),
                              out);
    }

    // The terms a preview will ask of `unit` and how each enters the score
    // (SharedConstraintContext::bind_preview_terms): kept per term, so that
    // preview_unit() runs straight through the five of them.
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
            // An id of another context's, a term of a vehicle asked of the
            // pool, or one term bound twice: the components answer themselves.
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
        // The pool routes nothing: every term of it is 0.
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
        // Every term goes through every use: an unbound use has weight 0
        // (and no limit), and writes its answer to a slot no term is given.
        bool exact = true;
        std::int64_t hard = 0;
        double total = 0.0;
        for (int t = 0; t < kTermCount; ++t) {
            const std::int64_t value = raw[t];
            // Beyond the limit the product leaves the exact range: decline.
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
        // Measures, priced out of line: only a unit whose program uses one
        // has any (a limit no vehicle sets takes no place).
        if ((program.used & kMeasureBits) != 0 &&
            !priceMeasures(program, unit, pieces, count, routeSlot, exact, hard, total, out)) {
            return false;
        }
        out.hard = hard;
        out.soft_total = total;
        return exact;
    }

    // The terms bound to a unit (PreviewTerm), by term: a Hard term's weight
    // and limit, a Soft term's weight, a Raw
    // term's place among the Raw answers. A use a term does not have keeps
    // weight 0, no limit and the spare place.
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

    // The lateness curves of a candidate, added up as timeRoute() tells the
    // late minutes (see there); null `lc`: no curve, nothing added. Also a
    // timeRoute() sums of its own, for a timing that adds up the curves alone.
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
            // Every schedule of the context's lists is built with the curves
            // (candidate() and retime() pass them whenever there are any, and
            // prepare() marks every list), so the rows are there.
            const std::size_t row = times.cumLate.size();
            assert(times.cumCurve.size() == row * static_cast<std::size_t>(lc->count));
            const std::int64_t* cum = times.cumCurve.data();
            for (int c = 0; c < lc->count; ++c, cum += row) curve[c] += cum[to] - cum[from];
        }
        void visit(const Visit&, Seconds) const {}
        template <typename Piece>
        void run(const Piece&, std::size_t, std::size_t, Seconds, const Visit&, bool) const {}
    };
    // The tally of a model without curves: nothing to add up.
    struct NoCurveTally {
        const LateCurves* curves() const { return nullptr; }
        void late(std::int64_t) const {}
        void lateSpan(const ListTimes&, std::size_t, std::size_t) const {}
    };

    // walkPieces() as timeRoute() passes the pieces: the same sums, without
    // the service seconds and the earliest deadline (they settle a route's
    // times only on a plan without waiting, which is not timed this way),
    // and the lateness curves.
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

    // A candidate route added up: its sums and, where it was timed, its
    // schedule. One per candidate unit of a preview (two at most), current
    // while its pass is the context's preview_pass.
    struct Slot {
        std::uint64_t pass = 0;
        int unit = -1;
        bool timedValid = false;
        bool timedWithLateness = false;
        PieceWalk walk;
        TimedRoute timed;
        std::int64_t curve[LateCurves::kMax] = {};  // the curves' sums, with a timing with lateness
    };

    // preview_unit() for the lateness curves' terms, after the fixed ones
    // (`slot` the vehicle's candidate, null for the pool). Out of line, so
    // that a plan without curves keeps the fixed terms' code as it is.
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

    // preview_unit() for the route measures' terms, as priceCurves() for
    // the curves'.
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
    // Out of line: a model without curves keeps the hot path as it was.
    [[gnu::noinline]] void timeWithCurves(Slot& slot, int vehicleIndex,
                                          const optimaru::ListPiece* pieces, int count) const {
        timeFused(slot, vehicleIndex, pieces, count, CurveTally{&curves_, {}});
    }
    // The candidate route of `vehicleIndex`, added up on the first call of a
    // preview. Outside a preview (and for a third unit of one) nothing is
    // kept: the answer lives until the next call.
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
            // The route has to be timed anyway: its sums come from that pass.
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

    // On a plan without waiting every service of a route finishes before the
    // earliest deadline among its visits when the route's own finish does.
    bool minEndSettles() const { return noWaiting_ && needLateness_; }

    // The schedule of the candidate in `slot`, timed on the first call.
    const TimedRoute& timed(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                            Slot& slot, bool withLateness) const {
        if (!slot.timedValid || (withLateness && !slot.timedWithLateness)) {
            retime(vehicleIndex, pieces, count, slot, withLateness || needLateness_);
        }
        return slot.timed;
    }
    // Out of line: most candidates are timed by candidate() already, and the
    // timing pass inlined here would weigh on every caller of timed(). With
    // curves, every schedule is built with their prefix sums.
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
            // As lateMinutes(): no visit late, so no curve adds anything.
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
    // When the candidate route ends (TimedRoute::end); false when the plan
    // is not timed() and has waiting.
    bool routeEnd(int vehicleIndex, const optimaru::ListPiece* pieces, int count, Slot& slot,
                  Seconds& end) const {
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        if (noWaiting_) {
            // No visit waits: the route ends at its finish plus the closing leg.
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
                // One visit, detached or not: read it, and leave its list's
                // sums alone (a relocation out of a large pool would otherwise
                // rebuild the pool's sums for nothing).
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

    // The one visit of a single-element piece, detached or in a list.
    const Visit& visitOf(const optimaru::ListPiece& piece) const {
        const int visit = piece.detached()
                                  ? piece.begin
                                  : elementsOf(piece.list)[static_cast<std::size_t>(piece.begin)];
        return plan_->visits[static_cast<std::size_t>(visit)];
    }
    // The profile the sums of `list` are in: its vehicle's, the first for the pool.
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

    // The sums of `list`, rebuilt first if the list changed since last read.
    ListSums& sums(int list) const {
        if (dirty_[static_cast<std::size_t>(list)]) rebuild(list);
        return lists_[static_cast<std::size_t>(list)];
    }

    [[gnu::noinline]] void rebuild(int list) const {
        dirty_[static_cast<std::size_t>(list)] = 0;
        const std::vector<int>& elements = elementsOf(list);
        ListSums& s = lists_[static_cast<std::size_t>(list)];
        const std::size_t n = elements.size();
        // The pool gets every sum too: a run of pool visits moved into a route
        // (a tail swap or CROSS against the pool, an Or-opt out of it) is a
        // pool piece inside a vehicle run, read for service, legs and deadlines.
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

    // Earliest deadline over [begin, end) of a list, end > begin: the two
    // largest power-of-two windows that cover the run.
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
    // Written by const previews, like lists_: a context serves one search
    // thread, so previews never run on it concurrently.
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

// A component that reads the shared sums: the shared-context plumbing once,
// over either constraint base, so each component is its cost() and its
// piecewise answer. Both bases prepare the context themselves at reset: a
// unit component in on_reset(), a global one in reset() before handing over
// to resetWithSums().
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
// A per-vehicle component whose raw cost is a measure of the route
// (RouteSumsContext::addMeasure): `Derived` gives
//     bool measure(const RouteSumsContext::Route& route, std::int64_t& out) const;
// for a vehicle (never the pool, which costs 0), and its cost() on a
// written-out route, which a preview falls back to when the measure declines.
// `Derived` may hide measurable(plan) to take no measure on a plan where its
// measure would decline.
// Past RouteSumsContext::kMaxMeasures the component is asked on its own
// (piecewise_cost) instead of with the unit's other terms.
template <typename Derived>
struct MeasuredUnitConstraint : SummedUnitConstraint {
    using SummedUnitConstraint::SummedUnitConstraint;

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        // At weight 0, or with no vehicle in scope (a limit no vehicle sets),
        // the component is never asked: it takes no place.
        // A measure that would decline on every route of the plan takes no
        // place either (Derived::measurable): a declined measure sends the
        // unit's whole preview to the general path.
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

    // Whether measure() can answer on this plan at all; a component whose
    // measure declines on some plans says so here (on_reset, after the scope).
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
