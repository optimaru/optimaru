#include "vrp/score/fused_calculator.hpp"

#include "vrp/constraints.hpp"

namespace vrp {

namespace {

optimaru::TermInstance instanceOf(const optimaru::ConstraintMetadata& constraint) {
    return {constraint.name,     constraint.weight, constraint.level,
            constraint.exponent, constraint.offset, constraint.clip};
}

// Whether `constraint` is a `Component` (a unit or a global constraint).
template <typename Component, typename Base>
bool is(const Base& constraint) {
    return dynamic_cast<const Component*>(&constraint) != nullptr;
}

// Puts `constraint` in the slot of the term that computes it; false when no
// term does.
template <typename Base>
bool place(const Base& constraint, FusedCalculator& calculator) {
    auto& [load, drive, distance, dimensions, pool, times, latency, profiles] = calculator.terms();
    const optimaru::TermInstance instance = instanceOf(constraint);
    if (is<VehicleCapacityCost>(constraint)) {
        load.instances[LoadTerm::kCapacity].push_back(instance);
    } else if (is<MinCapacityUtilizationCost>(constraint)) {
        load.instances[LoadTerm::kMinUtilization].push_back(instance);
    } else if (is<MaxStopsCost>(constraint)) {
        load.instances[LoadTerm::kMaxStops].push_back(instance);
    } else if (is<VehicleFixedCost>(constraint)) {
        load.instances[LoadTerm::kFixed].push_back(instance);
    } else if (is<TravelTimeCost>(constraint)) {
        drive.instances[DriveTerm::kTravelTime].push_back(instance);
    } else if (is<MaxTravelTimeCost>(constraint)) {
        drive.instances[DriveTerm::kMaxTravelTime].push_back(instance);
    } else if (is<TravelDistanceCost>(constraint)) {
        distance.instances[0].push_back(instance);
    } else if (is<VehicleCapacitiesCost>(constraint)) {
        dimensions.instances[0].push_back(instance);
    } else if (is<UnassignedVisitsCost>(constraint)) {
        pool.instances[0].push_back(instance);
    } else if (is<MaxEndTimeCost>(constraint)) {
        times.instances[TimesTerm::kLate].push_back(instance);
    } else if (is<VehicleMaxEndTimeCost>(constraint)) {
        times.instances[TimesTerm::kVehicleLate].push_back(instance);
    } else if (is<MaxRouteDurationCost>(constraint)) {
        times.instances[TimesTerm::kMaxRouteDuration].push_back(instance);
    } else if (is<RouteDurationCost>(constraint)) {
        times.instances[TimesTerm::kRouteDuration].push_back(instance);
    } else if (is<LatencyCost>(constraint)) {
        latency.instances[0].push_back(instance);
    } else if (is<ProfileForbiddenVisitCost>(constraint)) {
        profiles.instances[ProfileTerm::kForbidden].push_back(instance);
    } else if (is<ProfilePreferredVisitCost>(constraint)) {
        profiles.instances[ProfileTerm::kPreferred].push_back(instance);
    } else {
        return false;
    }
    return true;
}

// The rows of ProfileVisitTable, both kinds, for ProfileTerm.
std::shared_ptr<const fused::ProfileFlags> profileFlags(const VehicleRoutePlan& plan) {
    auto flags = std::make_shared<fused::ProfileFlags>();
    const std::size_t entries = plan.profileVisits.size();
    flags->forbidden.assign(plan.visits.size(), {});
    flags->unmatched.assign(plan.visits.size(), {});
    flags->rowOf.resize(plan.vehicles.size());
    std::vector<char> referenced(entries, 0);
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const int entry = plan.vehicles[v].profileVisitsIndex;
        flags->rowOf[v] = entry < 0 ? entries : static_cast<std::size_t>(entry);
        if (entry >= 0) referenced[static_cast<std::size_t>(entry)] = 1;
    }
    for (std::size_t e = 0; e < entries; ++e) {
        for (int visit : plan.profileVisits[e].forbiddenVisitIndices)
            flags->forbidden[static_cast<std::size_t>(visit)][e] = 1;
    }
    // Unmatched: a visit some referenced entry prefers, in every row but the
    // rows of the entries that prefer it.
    for (std::size_t e = 0; e < entries; ++e) {
        if (!referenced[e]) continue;
        for (int visit : plan.profileVisits[e].preferredVisitIndices)
            for (std::size_t row = 0; row <= entries; ++row)
                flags->unmatched[static_cast<std::size_t>(visit)][row] = 1;
    }
    for (std::size_t e = 0; e < entries; ++e) {
        for (int visit : plan.profileVisits[e].preferredVisitIndices)
            flags->unmatched[static_cast<std::size_t>(visit)][e] = 0;
    }
    return flags;
}

}  // namespace

Fused::Fused(std::unique_ptr<FusedCalculator> full, bool deadlines) : full_(std::move(full)) {
    auto& [load, drive, distance, dimensions, pool, times, latency, profiles] = full_->terms();
    // Whether the slots of `term` from `first` on hold no instance: a slot added
    // to a term later counts here without a line of its own.
    const auto emptyFrom = [](const auto& term, int first) {
        for (int slot = first; slot < std::decay_t<decltype(term)>::kSlots; ++slot)
            if (!term.instances[slot].empty()) return false;
        return true;
    };
    // LeanCalculator holds LoadTerm's demand alone (DemandTerm), and DriveTerm,
    // PoolTerm and TimesTerm whole.
    static_assert(LoadTerm::kCapacity == 0, "DemandTerm is LoadTerm's first slot");
    if (!emptyFrom(load, 1) || !emptyFrom(distance, 0) || !emptyFrom(dimensions, 0) ||
        !emptyFrom(latency, 0) || !emptyFrom(profiles, 0))
        return;
    // CoreCalculator holds the five at their defaults: the first slot of each of
    // DriveTerm and PoolTerm, the first two of TimesTerm. It charges a vehicle's
    // deadline whenever one is set, so with deadlines vehicleMaxEndTimeCost must
    // be among the instances; without, its scope is empty and fuse() left it out.
    const auto atDefault = [](const std::vector<optimaru::TermInstance>& slot, double weight,
                              optimaru::Level level, bool mustBePresent) {
        if (slot.empty()) return !mustBePresent;
        const optimaru::TermInstance& k = slot.front();
        return slot.size() == 1 && k.weight == weight && k.level == level && k.exponent == 1.0 &&
               k.offset == 0.0;
    };
    static_assert(
            DriveTerm::kTravelTime == 0 && TimesTerm::kLate == 0 && TimesTerm::kVehicleLate == 1,
            "the slots CoreCalculator holds come first");
    if (atDefault(load.instances[LoadTerm::kCapacity], VehicleCapacityCost::kDefaultWeight,
                  VehicleCapacityCost::kDefaultLevel, true) &&
        atDefault(drive.instances[DriveTerm::kTravelTime], TravelTimeCost::kDefaultWeight,
                  TravelTimeCost::kDefaultLevel, true) &&
        emptyFrom(drive, 1) &&
        atDefault(pool.instances[0], UnassignedVisitsCost::kDefaultWeight,
                  UnassignedVisitsCost::kDefaultLevel, true) &&
        atDefault(times.instances[TimesTerm::kLate], MaxEndTimeCost::kDefaultWeight,
                  MaxEndTimeCost::kDefaultLevel, true) &&
        atDefault(times.instances[TimesTerm::kVehicleLate], VehicleMaxEndTimeCost::kDefaultWeight,
                  VehicleMaxEndTimeCost::kDefaultLevel, deadlines) &&
        emptyFrom(times, 2)) {
        core_ = std::make_unique<CoreCalculator>();
        full_.reset();
        return;
    }
    lean_ = std::make_unique<LeanCalculator>();
    auto& [demand, leanDrive, leanPool, leanTimes] = lean_->terms();
    demand.instances[0] = load.instances[LoadTerm::kCapacity];
    leanDrive = drive;
    leanPool = pool;
    leanTimes = times;
    full_.reset();
}

Score Fused::current() const {
    if (core_) return currentScore(*core_);
    return lean_ ? currentScore(*lean_) : currentScore(*full_);
}

std::unique_ptr<Fused> fuse(const DecomposedCalculator& assembly, const VehicleRoutePlan& plan) {
    if (plan.hasBreaks() || plan.hasTimeWindows() || plan.hasLoadProfiles()) return nullptr;
    for (const Vehicle& vehicle : plan.vehicles)
        if (vehicle.capacities.size() > fused::kMaxDimensions) return nullptr;
    if (plan.profileVisits.size() + 1 > fused::kMaxRows) return nullptr;
    auto calculator = std::make_unique<FusedCalculator>();
    for (const auto& constraint : assembly.unit_constraint_list()) {
        if (constraint->weight == 0.0) continue;
        // No unit evaluated: nothing charged, whatever the routes (a limit no
        // vehicle sets). Left out, so that its term stays off.
        const std::vector<int>* scope = constraint->scoped_units();
        if (scope != nullptr && scope->empty()) continue;
        if (!place(*constraint, *calculator)) return nullptr;
    }
    for (const auto& constraint : assembly.global_constraint_list()) {
        if (constraint->weight == 0.0) continue;
        if (place(*constraint, *calculator)) continue;
        // Its cost is 0 whatever the routes: a constant the search can leave out.
        if (dynamic_cast<const VisitGroupCost*>(constraint.get()) != nullptr &&
            !plan.hasVisitGroups())
            continue;
        return nullptr;
    }
    ProfileTerm& profiles = std::get<ProfileTerm>(calculator->terms());
    if (!profiles.instances[ProfileTerm::kForbidden].empty() ||
        !profiles.instances[ProfileTerm::kPreferred].empty())
        profiles.flags = profileFlags(plan);
    bool deadlines = false;
    for (const Vehicle& vehicle : plan.vehicles) deadlines = deadlines || vehicle.maxEndTime > 0;
    return std::make_unique<Fused>(std::move(calculator), deadlines);
}

}  // namespace vrp
