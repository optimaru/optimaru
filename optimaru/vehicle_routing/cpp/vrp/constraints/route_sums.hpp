#ifndef VRP_CONSTRAINTS_ROUTE_SUMS_HPP
#define VRP_CONSTRAINTS_ROUTE_SUMS_HPP

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "vrp/constraints/common.hpp"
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
// Index k of every vector holds the total over the first k visits of the
// list, so a run [b, e) is entry e minus entry b. Driving is kept as the
// list's internal legs only (cumDist[k] = drive into visit k-1 from visit
// k-2, zero for k <= 1), so the internal distance of [b, e) is cumDist[e] -
// cumDist[b + 1]; cumRevDist is the same for the reversed traversal. The leg
// into a piece's first visit and out of its last are looked up per piece.
// The legs are in the profile of the list's vehicle (the first profile for
// the pool); a piece that lands in a vehicle of another profile has its
// internal legs added up again in that profile, O(piece).
struct RouteSumsContext final : optimaru::SharedConstraintContext {
    static constexpr const char* kKey = "vrp.route-sums.v1";

    struct ListSums {
        std::vector<std::int64_t> cumLoad;     // demand
        std::vector<std::int64_t> cumService;  // service seconds
        std::vector<std::int64_t> cumPenalty;  // unassigned penalty
        std::vector<std::int64_t> cumDist;     // internal legs, forward
        std::vector<std::int64_t> cumRevDist;  // internal legs, reversed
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
        std::int64_t drive = 0;  // start depot -> first visit ... -> last visit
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
        preparedGeneration_ = generation;
        needMinEnd_ = false;
        needLateness_ = false;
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

    // The schedule of the route `vehicleIndex` would drive holding `pieces`
    // in order, on a timed() plan: when it ends (RouteSchedule::end, what
    // Vehicle::maxEndTime reads) and, when `withLateness`, the late minutes
    // of its visits. O(1) per piece that is on time, from the time-window
    // segments of the lists (vrp::timeRoute in time_segments.hpp).
    // Kept for the preview like walk(): maxEndTimeCost and
    // vehicleMaxEndTimeCost time a candidate once between them.
    TimedRoute timedWalk(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                         bool withLateness) const {
        Slot* slot = slotOf(vehicleIndex);
        if (slot != nullptr && slot->timedValid && (slot->timedWithLateness || !withLateness)) {
            return slot->timed;
        }
        withLateness = withLateness || needLateness_;
        const TimedLists lists{this};
        const TimedRoute route =
                timeRoute(*plan_, vehicleIndex, pieces, count, withLateness, lists);
        if (slot != nullptr) {
            slot->timed = route;
            slot->timedValid = true;
            slot->timedWithLateness = withLateness;
        }
        return route;
    }

    // What the components of this context will ask of a candidate route, said
    // in their on_reset() after prepare(): the earliest deadline among its
    // visits (walk), the late minutes of its visits (timedWalk). The first
    // question about a candidate in a preview answers for all of them.
    void requireMinEnd() { needMinEnd_ = true; }
    void requireLateness() { needLateness_ = true; }

    // Demand / unassigned penalty of one piece.
    std::int64_t loadOf(const optimaru::ListPiece& piece) const {
        if (piece.size() == 1) return visitOf(piece).demand;
        const ListSums& s = sums(piece.list);
        return s.cumLoad[static_cast<std::size_t>(piece.end)] -
               s.cumLoad[static_cast<std::size_t>(piece.begin)];
    }
    std::int64_t penaltyOf(const optimaru::ListPiece& piece) const {
        if (piece.size() == 1) return visitOf(piece).unassignedPenalty();
        const ListSums& s = sums(piece.list);
        return s.cumPenalty[static_cast<std::size_t>(piece.end)] -
               s.cumPenalty[static_cast<std::size_t>(piece.begin)];
    }

    // The route `vehicleIndex` would drive holding `pieces` in order: load,
    // service, unassigned penalty, driving from the start depot through the
    // last visit and, when `withMinEnd` or a component required it, the
    // earliest deadline among its visits. O(pieces), except that the earliest
    // deadline is one sparse-table lookup per piece. Within one preview
    // (SharedConstraintContext::preview_pass) every component asking about the
    // same candidate gets the first answer, whatever the order they ask in.
    const PieceWalk& walk(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                          bool withMinEnd) const {
        Slot* slot = slotOf(vehicleIndex);
        if (slot == nullptr) {  // outside a preview: nothing is kept
            scratch_ = walkPieces(vehicleIndex, pieces, count, withMinEnd || needMinEnd_);
            return scratch_;
        }
        if (!slot->walkValid || (withMinEnd && !slot->walkWithMinEnd)) {
            withMinEnd = withMinEnd || needMinEnd_;
            slot->walk = walkPieces(vehicleIndex, pieces, count, withMinEnd);
            slot->walkValid = true;
            slot->walkWithMinEnd = withMinEnd;
        }
        return slot->walk;
    }

    // --- The costs read from a candidate route -------------------------------
    // One definition each, read by the component of that name (its
    // piecewise_cost) and by preview_terms() below, which answers all of a
    // vehicle's in one call from one walk. `vehicleIndex` is a vehicle, never
    // the pool.
    enum Term : int { kCapacityTerm, kLatenessTerm, kTravelTerm, kVehicleEndTerm };

    // vehicleCapacityCost on a plan without load profiles: the demand over the capacity.
    double capacityOver(int vehicleIndex, const PieceWalk& w) const {
        const std::int64_t over =
                w.load - plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].capacity;
        return over > 0 ? static_cast<double>(over) : 0.0;
    }

    // travelTimeCost: the driving seconds, closing leg included.
    double travelSeconds(int vehicleIndex, const PieceWalk& w) const {
        if (!w.any) return 0.0;
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        return static_cast<double>(w.drive +
                                   vehicle.endLeg(plan_->durationsOf(vehicle), w.lastLocation));
    }

    // maxEndTimeCost: the late minutes of the visits. `w` holds the earliest
    // deadline on a plan without waiting (requireMinEnd). False when the plan
    // is not timed() and that deadline does not settle it: the route has to be
    // written out and walked.
    bool lateMinutes(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                     const PieceWalk& w, double& out) const {
        if (noWaiting_) {
            const Seconds finish =
                    plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].departureTime +
                    w.drive + w.service;
            if (!w.any || finish <= w.minEnd) {
                out = 0.0;
                return true;
            }
        }
        if (!timed_) return false;
        out = static_cast<double>(
                timedWalk(vehicleIndex, pieces, count, /*withLateness=*/true).lateMinutes);
        return true;
    }

    // vehicleMaxEndTimeCost: the seconds the route ends past the vehicle's
    // deadline. False when the plan is not timed().
    bool vehicleEndOver(int vehicleIndex, const optimaru::ListPiece* pieces, int count,
                        double& out) const {
        const Seconds limit = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].maxEndTime;
        if (limit <= 0) {
            out = 0.0;
            return true;
        }
        if (!timed_) return false;
        const Seconds end = timedWalk(vehicleIndex, pieces, count, /*withLateness=*/false).end;
        out = static_cast<double>(std::max<Seconds>(0, end - limit));
        return true;
    }

    // Loads, seconds and minutes: whole numbers all.
    bool preview_terms_are_whole() const override { return true; }
    std::uint64_t preview_terms(int unit, const optimaru::ListPiece* pieces, int count,
                                const int* terms, int termCount, double* out) override {
        // Where the route has to be timed anyway, its sums come from the same
        // pass over its pieces (fuse); elsewhere the sums alone often settle it.
        Slot* const slot = slotOf(unit);
        if (slot != nullptr && !slot->walkValid && timed_ && !noWaiting_ &&
            (needLateness_ || plan_->vehicles[static_cast<std::size_t>(unit)].maxEndTime > 0)) {
            fuse(*slot, unit, pieces, count);
        }
        const PieceWalk& w = slot != nullptr && slot->walkValid
                                     ? slot->walk
                                     : walk(unit, pieces, count, /*withMinEnd=*/noWaiting_);
        std::uint64_t declined = 0;
        for (int i = 0; i < termCount; ++i) {
            bool answered = true;
            switch (terms[i]) {
                case kCapacityTerm:
                    out[i] = capacityOver(unit, w);
                    break;
                case kLatenessTerm:
                    answered = lateMinutes(unit, pieces, count, w, out[i]);
                    break;
                case kTravelTerm:
                    out[i] = travelSeconds(unit, w);
                    break;
                case kVehicleEndTerm:
                    answered = vehicleEndOver(unit, pieces, count, out[i]);
                    break;
                default:
                    answered = false;
            }
            if (!answered) declined |= std::uint64_t{1} << i;
        }
        return declined;
    }

private:
    struct Slot;

    // The lists as timeRoute() reads them.
    struct TimedLists {
        const RouteSumsContext* self;
        const std::vector<int>& elements(int list) const { return self->elementsOf(list); }
        ListTimes& times(int list) const { return self->sums(list).times; }
        const Matrix& legs(int list) const {
            return self->plan_->durationMatrices[static_cast<std::size_t>(self->profileOf(list))];
        }
    };

    // walkPieces() as timeRoute() passes the pieces: the same sums, the
    // earliest deadline aside (a timed route does not need it).
    struct FusedSums {
        const RouteSumsContext* self;
        PieceWalk* w;
        const Matrix* drive;
        void visit(const Visit& visit, Seconds leg) const {
            w->load += visit.demand;
            w->service += visit.serviceDuration;
            w->penalty += visit.unassignedPenalty();
            w->drive += leg;
            w->lastLocation = visit.locationIndex;
            w->any = true;
        }
        void run(const optimaru::ListPiece& piece, std::size_t b, std::size_t e, Seconds leg,
                 const Visit& last, bool ownLegs) const {
            const ListSums& s = self->sums(piece.list);
            w->load += s.cumLoad[e] - s.cumLoad[b];
            w->service += s.cumService[e] - s.cumService[b];
            w->penalty += s.cumPenalty[e] - s.cumPenalty[b];
            w->drive += leg;
            if (ownLegs) {
                w->drive += piece.reversed ? s.cumRevDist[e] - s.cumRevDist[b + 1]
                                           : s.cumDist[e] - s.cumDist[b + 1];
            } else {
                w->drive += self->plan_->runLegs(*drive, self->elementsOf(piece.list), b, e,
                                                 piece.reversed);
            }
            w->lastLocation = last.locationIndex;
            w->any = true;
        }
    };

    // The sums and the schedule of a candidate route in one pass, into its slot.
    void fuse(Slot& slot, int vehicleIndex, const optimaru::ListPiece* pieces, int count) const {
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
        slot.walk = PieceWalk{};
        slot.walk.lastLocation = vehicle.startLocationIndex;
        const FusedSums sums{this, &slot.walk, &plan_->durationsOf(vehicle)};
        const TimedLists lists{this};
        slot.timed = timeRoute(*plan_, vehicleIndex, pieces, count, needLateness_, lists, sums);
        slot.walkValid = true;
        slot.walkWithMinEnd = false;
        slot.timedValid = true;
        slot.timedWithLateness = needLateness_;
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
            w.load += s.cumLoad[e] - s.cumLoad[b];
            w.service += s.cumService[e] - s.cumService[b];
            w.penalty += s.cumPenalty[e] - s.cumPenalty[b];
            if (withMinEnd) w.minEnd = std::min(w.minEnd, minEndOf(s, b, e));
            const int first = elements[piece.reversed ? e - 1 : b];
            const int last = elements[piece.reversed ? b : e - 1];
            w.drive += drive[static_cast<std::size_t>(previousLocation)][static_cast<std::size_t>(
                    plan_->visits[static_cast<std::size_t>(first)].locationIndex)];
            if (oneProfile_ || profileOf(piece.list) == vehicle.profileIndex) {
                w.drive += piece.reversed ? s.cumRevDist[e] - s.cumRevDist[b + 1]
                                          : s.cumDist[e] - s.cumDist[b + 1];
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
        return static_cast<std::size_t>(list) >= plan_->vehicles.size()
                       ? 0
                       : plan_->vehicles[static_cast<std::size_t>(list)].profileIndex;
    }
    const std::vector<int>& elementsOf(int list) const {
        return static_cast<std::size_t>(list) >= plan_->vehicles.size()
                       ? plan_->unassignedVisitIndices
                       : plan_->vehicles[static_cast<std::size_t>(list)].visitIndices;
    }

    // The sums of `list`, rebuilt first if the list changed since last read.
    ListSums& sums(int list) const {
        if (dirty_[static_cast<std::size_t>(list)]) rebuild(list);
        return lists_[static_cast<std::size_t>(list)];
    }

    void rebuild(int list) const {
        dirty_[static_cast<std::size_t>(list)] = 0;
        const std::vector<int>& elements = elementsOf(list);
        ListSums& s = lists_[static_cast<std::size_t>(list)];
        const std::size_t n = elements.size();
        s.cumLoad.assign(n + 1, 0);
        s.cumPenalty.assign(n + 1, 0);
        // The pool gets every sum too: a run of pool visits moved into a route
        // (a tail swap or CROSS against the pool, an Or-opt out of it) is a
        // pool piece inside a vehicle run, read for service, legs and deadlines.
        s.cumService.assign(n + 1, 0);
        s.cumDist.assign(n + 1, 0);
        s.cumRevDist.assign(n + 1, 0);
        s.maxEnd.resize(n);
        s.minEndValid = false;
        s.times.invalidate();
        const Matrix& drive = plan_->durationMatrices[static_cast<std::size_t>(profileOf(list))];
        int previousLocation = -1;
        for (std::size_t k = 0; k < n; ++k) {
            const Visit& visit = plan_->visits[static_cast<std::size_t>(elements[k])];
            s.cumLoad[k + 1] = s.cumLoad[k] + visit.demand;
            s.cumService[k + 1] = s.cumService[k] + visit.serviceDuration;
            s.cumPenalty[k + 1] = s.cumPenalty[k] + visit.unassignedPenalty();
            const auto here = static_cast<std::size_t>(visit.locationIndex);
            const auto before = static_cast<std::size_t>(previousLocation);
            s.cumDist[k + 1] = s.cumDist[k] + (k == 0 ? 0 : drive[before][here]);
            s.cumRevDist[k + 1] = s.cumRevDist[k] + (k == 0 ? 0 : drive[here][before]);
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

    // What one preview worked out for one candidate route (walk, timedWalk).
    // A preview changes at most two units, so two slots; a slot is current
    // while its pass is the context's preview_pass.
    struct Slot {
        std::uint64_t pass = 0;
        int unit = -1;
        bool walkValid = false;
        bool walkWithMinEnd = false;
        bool timedValid = false;
        bool timedWithLateness = false;
        PieceWalk walk;
        TimedRoute timed;
    };

    // The slot of `unit` in the current preview, claimed when new; nullptr
    // outside a preview.
    Slot* slotOf(int unit) const {
        if (preview_pass == 0) return nullptr;
        Slot* free = nullptr;
        for (Slot& slot : slots_) {
            if (slot.pass == preview_pass) {
                if (slot.unit == unit) return &slot;
            } else if (free == nullptr) {
                free = &slot;
            }
        }
        if (free == nullptr) return nullptr;  // a third unit: not kept
        *free = Slot{};
        free->pass = preview_pass;
        free->unit = unit;
        return free;
    }

    const VehicleRoutePlan* plan_ = nullptr;
    std::uint64_t preparedGeneration_ = 0;
    // Written by const previews, like lists_: a context serves one search
    // thread, so previews never run on it concurrently.
    mutable Slot slots_[2];
    mutable PieceWalk scratch_;  // walk() outside a preview
    bool needMinEnd_ = false;
    bool needLateness_ = false;
    mutable std::vector<ListSums> lists_;
    mutable std::vector<char> dirty_;  // per list: changed since its sums were built
    bool noWaiting_ = false;
    bool timed_ = false;      // no breaks, one window per visit: timedWalk() applies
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

#endif  // VRP_CONSTRAINTS_ROUTE_SUMS_HPP
