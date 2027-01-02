#include "fab/score/calculation/evaluator.hpp"

#include <algorithm>
#include <utility>

#include "fab/constraints.hpp"

namespace fab {

namespace {

template <typename T>
void markOnce(std::vector<char>& flag, std::vector<T>& list, int index) {
    if (!flag[static_cast<std::size_t>(index)]) {
        flag[static_cast<std::size_t>(index)] = 1;
        list.push_back(index);
    }
}

// How many a constraint has to price.
std::size_t countOf(Per per, const SemiconductorSchedule& schedule) {
    switch (per) {
        case Per::Operation:
            return schedule.rows.size();
        case Per::Lot:
            return schedule.lots.size();
        case Per::Machine:
            return schedule.machines.size();
        case Per::Resource:
            return schedule.auxiliaryResources.size();
        case Per::Pin:
            return schedule.pinnedAssignments.size();
        case Per::MachineGroup:
            return schedule.groupNames.size();
        case Per::Schedule:
            return 1;
    }
    return 0;
}

}  // namespace

void ScheduleEvaluator::reset(const SemiconductorSchedule& schedule) {
    schedule_ = &schedule;
    dataMode_ = !schedule.searching;
    current_ = nullptr;
    if (dataMode_) {
        dataTotals_ = rawCostsOf(schedule, schedule.assignments);
        current_ = &dataTotals_;
        return;
    }
    const std::size_t n = schedule.rows.size();
    const std::size_t machines = schedule.machines.size();
    const std::size_t resources = schedule.auxiliaryResources.size();

    if (schedule.seedComplete) seedTotals_ = rawCostsOf(schedule, schedule.seedAssignments);

    decoder_.bind(schedule);
    valuesToState(schedule, option_, rank_);
    decodedValue_.resize(n);
    matchesSeed_.assign(n, 0);
    seedMismatches_ = 0;
    for (std::size_t r = 0; r < n; ++r) {
        decodedValue_[r] = schedule.rows[r].value;
        const bool matches = schedule.seedComplete && r < schedule.seedValues.size() &&
                             schedule.rows[r].value == schedule.seedValues[r];
        matchesSeed_[r] = matches ? 1 : 0;
        if (!matches) ++seedMismatches_;
    }
    pending_.clear();
    isPending_.assign(n, 0);
    decodeFrom_ = 0;  // decoded lazily: a complete seed never is
    changed_.clear();
    changedFrom_.clear();
    lastChanged_.clear();
    movedRows_.clear();

    // Nothing is placed yet: every unit is dirty and every cached cost 0.
    place_.assign(n, ScorePlacement{});
    placed_.assign(n, nullptr);
    machineRows_.assign(machines, {});
    positionOnMachine_.assign(n, -1);
    machinesOfGroup_.assign(schedule.groupNames.size(), {});
    for (std::size_t m = 0; m < machines; ++m)
        machinesOfGroup_[static_cast<std::size_t>(schedule.machines[m].groupIndex)].push_back(
                static_cast<int>(m));

    totals_.assign(CatalogConstraints::kSize, 0);
    cost_.resize(CatalogConstraints::kSize);
    CatalogConstraints::for_each([&](auto tag) {
        using Component = typename decltype(tag)::type;
        cost_[termOf<Component>()].assign(countOf(Component::kPer, schedule), 0);
    });
    machineLoad_.assign(machines, 0);

    dirtyRow_.assign(n, 0);
    dirtyLot_.assign(schedule.lots.size(), 0);
    dirtyMachine_.assign(machines, 0);
    dirtyResource_.assign(resources, 0);
    dirtyPin_.assign(schedule.pinnedAssignments.size(), 0);
    dirtyGroup_.assign(schedule.groupNames.size(), 0);
    dirtyRows_.clear();
    dirtyLots_.clear();
    dirtyMachines_.clear();
    dirtyResources_.clear();
    dirtyPins_.clear();
    dirtyGroups_.clear();
    for (std::size_t r = 0; r < n; ++r) markOnce(dirtyRow_, dirtyRows_, static_cast<int>(r));
    for (std::size_t l = 0; l < schedule.lots.size(); ++l)
        markOnce(dirtyLot_, dirtyLots_, static_cast<int>(l));
    for (std::size_t m = 0; m < machines; ++m)
        markOnce(dirtyMachine_, dirtyMachines_, static_cast<int>(m));
    for (std::size_t r = 0; r < resources; ++r)
        markOnce(dirtyResource_, dirtyResources_, static_cast<int>(r));
    for (std::size_t p = 0; p < schedule.pinnedAssignments.size(); ++p)
        markOnce(dirtyPin_, dirtyPins_, static_cast<int>(p));
    for (std::size_t g = 0; g < schedule.groupNames.size(); ++g)
        markOnce(dirtyGroup_, dirtyGroups_, static_cast<int>(g));
    dirtySchedule_ = true;
}

void ScheduleEvaluator::markChanged(int row) {
    if (dataMode_) return;
    current_ = nullptr;
    markOnce(isPending_, pending_, row);
}

void ScheduleEvaluator::applyPending() {
    const SemiconductorSchedule& schedule = *schedule_;
    for (int row : pending_) {
        isPending_[static_cast<std::size_t>(row)] = 0;
        const int value = schedule.rows[static_cast<std::size_t>(row)].value;
        const bool matches = schedule.seedComplete &&
                             value == schedule.seedValues[static_cast<std::size_t>(row)];
        if (matches != static_cast<bool>(matchesSeed_[static_cast<std::size_t>(row)])) {
            seedMismatches_ += matches ? -1 : 1;
            matchesSeed_[static_cast<std::size_t>(row)] = matches ? 1 : 0;
        }
        if (value != decodedValue_[static_cast<std::size_t>(row)]) {
            // The steps before this row's readyStep never read it, so they stand.
            decodeFrom_ = std::min(decodeFrom_, decoder_.readyStep(row));
            changed_.push_back(row);
            changedFrom_.push_back(decodedValue_[static_cast<std::size_t>(row)]);
            decodedValue_[static_cast<std::size_t>(row)] = value;
            option_[static_cast<std::size_t>(row)] = schedule.optionIndexOf(row, value);
            rank_[static_cast<std::size_t>(row)] = value < 0 ? 0 : schedule.rankOf(value);
        }
    }
    pending_.clear();
}

// A search takes most of its moves back. The next move is then one change away from the decode
// before the last, which the decoder can still restore.
void ScheduleEvaluator::restoreRejected() {
    // A row the last decode never reached may have changed without a new decode, but the decode
    // before may have read it.
    if (lastChanged_.empty() || !changed_.empty() || decodeFrom_ != Decoder::kNever) return;
    const SemiconductorSchedule& schedule = *schedule_;
    for (int row : lastChanged_) {
        const std::size_t r = static_cast<std::size_t>(row);
        if (schedule.rows[r].value == decodedValue_[r]) return;  // kept
    }
    noteMoved(lastFirst_, lastEnd_);
    decoder_.restore();
    noteMoved(lastFirst_, lastEnd_);
    for (std::size_t i = lastChanged_.size(); i-- > 0;) {
        const std::size_t r = static_cast<std::size_t>(lastChanged_[i]);
        const int value = lastChangedFrom_[i];
        decodedValue_[r] = value;
        option_[r] = schedule.optionIndexOf(lastChanged_[i], value);
        rank_[r] = value < 0 ? 0 : schedule.rankOf(value);
    }
    lastChanged_.clear();
}

const RawTotals& ScheduleEvaluator::refresh() {
    restoreRejected();
    applyPending();
    if (schedule_->seedComplete && seedMismatches_ == 0) {
        current_ = &seedTotals_;
    } else {
        if (decodeFrom_ != Decoder::kNever) {
            redecode(decodeFrom_);
            decodeFrom_ = Decoder::kNever;
        }
        for (int row : movedRows_) updatePlacement(row);
        movedRows_.clear();
        recost();
        current_ = &totals_;
    }
    return *current_;
}

void ScheduleEvaluator::redecode(int fromStep) {
    const bool first = decoder_.stepCount() == 0;
    const int step = std::min(fromStep, decoder_.stepCount());
    lastFirst_ = decoder_.outputStartOf(step);
    const std::size_t noted = movedRows_.size();
    noteMoved(lastFirst_, Decoder::kNever);
    lastEnd_ = decoder_.redecode(step, changed_, option_.data(), rank_.data());
    if (lastEnd_ < static_cast<int>(decoder_.output().size())) {
        // The same rows as before up to the reused rest, which did not move.
        movedRows_.resize(noted);
    } else {
        lastEnd_ = Decoder::kNever;
    }
    noteMoved(lastFirst_, lastEnd_);
    if (first) changed_.clear();  // there is no decode to go back to
    std::swap(changed_, lastChanged_);
    std::swap(changedFrom_, lastChangedFrom_);
    changed_.clear();
    changedFrom_.clear();
}

void ScheduleEvaluator::noteMoved(int first, int end) {
    const std::vector<int>& output = decoder_.output();
    const int last = std::min(end, static_cast<int>(output.size()));
    if (first < last)
        movedRows_.insert(movedRows_.end(), output.begin() + first, output.begin() + last);
}

void ScheduleEvaluator::updatePlacement(int row) {
    const std::size_t r = static_cast<std::size_t>(row);
    const Decoder::Placement& d = decoder_.placement(row);
    const bool nowPlaced = d.step >= 0;
    const bool wasPlaced = placed_[r] != nullptr;
    ScorePlacement& p = place_[r];
    if (nowPlaced == wasPlaced && (!nowPlaced || (p.machine == d.machine && p.start == d.start &&
                                                  p.end == d.end && p.seq == d.seq)))
        return;
    if (wasPlaced) {
        std::vector<int>& list = machineRows_[static_cast<std::size_t>(p.machine)];
        const int position = positionOnMachine_[r];
        const int last = list.back();
        list[static_cast<std::size_t>(position)] = last;
        positionOnMachine_[static_cast<std::size_t>(last)] = position;
        list.pop_back();
        positionOnMachine_[r] = -1;
        markMachineDirty(p.machine);
    }
    if (nowPlaced) {
        p.row = row;
        p.machine = d.machine;
        p.start = d.start;
        p.end = d.end;
        p.seq = d.seq;
        // A decoded batch: the items of one machine with equal (family, start, end), the partition
        // the batch ids give.
        p.batchKey = {true, d.start, d.end};
        std::vector<int>& list = machineRows_[static_cast<std::size_t>(p.machine)];
        positionOnMachine_[r] = static_cast<int>(list.size());
        list.push_back(row);
        markMachineDirty(p.machine);
    }
    placed_[r] = nowPlaced ? &p : nullptr;
    markRowDirty(row);
}

void ScheduleEvaluator::markMachineDirty(int machine) {
    markOnce(dirtyMachine_, dirtyMachines_, machine);
    markOnce(dirtyGroup_, dirtyGroups_,
             schedule_->machines[static_cast<std::size_t>(machine)].groupIndex);
}

void ScheduleEvaluator::markRowDirty(int row) {
    const SemiconductorSchedule& schedule = *schedule_;
    markOnce(dirtyRow_, dirtyRows_, row);
    markOnce(dirtyLot_, dirtyLots_, schedule.rows[static_cast<std::size_t>(row)].lot);
    for (int resource : schedule.operationOfRow(row).requiredResources)
        markOnce(dirtyResource_, dirtyResources_, resource);
    const int pin = schedule.pinOfRow[static_cast<std::size_t>(row)];
    if (pin >= 0) markOnce(dirtyPin_, dirtyPins_, pin);
    dirtySchedule_ = true;
}

void ScheduleEvaluator::recost() {
    const SemiconductorSchedule& schedule = *schedule_;
    // Replaces the raw cost of item `index` in the total of a constraint.
    auto reprice = [this](std::size_t term, int index, std::int64_t value) {
        std::int64_t& cost = cost_[term][static_cast<std::size_t>(index)];
        totals_[term] = checked::add(checked::sub(totals_[term], cost), value);
        cost = value;
    };

    for (int row : dirtyRows_) {
        dirtyRow_[static_cast<std::size_t>(row)] = 0;
        const ScorePlacement* p = placed_[static_cast<std::size_t>(row)];
        forEachPer<Per::Operation>([&](auto tag, std::size_t term) {
            reprice(term, row, decltype(tag)::type::rowCost(schedule, row, p));
        });
    }
    dirtyRows_.clear();

    for (int lot : dirtyLots_) {
        dirtyLot_[static_cast<std::size_t>(lot)] = 0;
        const ScorePlacement* const* route =
                placed_.data() + schedule.lots[static_cast<std::size_t>(lot)].firstRow;
        forEachPer<Per::Lot>([&](auto tag, std::size_t term) {
            reprice(term, lot, decltype(tag)::type::lotCost(schedule, lot, route, nullptr));
        });
    }
    dirtyLots_.clear();

    for (int resource : dirtyResources_) {
        dirtyResource_[static_cast<std::size_t>(resource)] = 0;
        scratch_.clear();
        for (int row : schedule.rowsUsingResource[static_cast<std::size_t>(resource)]) {
            if (const ScorePlacement* p = placed_[static_cast<std::size_t>(row)])
                scratch_.push_back(p);
        }
        forEachPer<Per::Resource>([&](auto tag, std::size_t term) {
            reprice(term, resource,
                    decltype(tag)::type::resourceCost(schedule, resource, scratch_, nullptr));
        });
    }
    dirtyResources_.clear();

    for (int pin : dirtyPins_) {
        dirtyPin_[static_cast<std::size_t>(pin)] = 0;
        const Assignment& expected = schedule.pinnedAssignments[static_cast<std::size_t>(pin)];
        const ScorePlacement* actual =
                placed_[static_cast<std::size_t>(schedule.rowOf(expected.lot, expected.operation))];
        forEachPer<Per::Pin>([&](auto tag, std::size_t term) {
            reprice(term, pin, decltype(tag)::type::pinCost(schedule, pin, actual));
        });
    }
    dirtyPins_.clear();

    for (int machine : dirtyMachines_) {
        dirtyMachine_[static_cast<std::size_t>(machine)] = 0;
        scratch_.clear();
        for (int row : machineRows_[static_cast<std::size_t>(machine)])
            scratch_.push_back(&place_[static_cast<std::size_t>(row)]);
        terms::sortMachineRows(schedule, scratch_);
        forEachPer<Per::Machine>([&](auto tag, std::size_t term) {
            reprice(term, machine,
                    decltype(tag)::type::machineCost(schedule, machine, scratch_, nullptr));
        });
        machineLoad_[static_cast<std::size_t>(machine)] = terms::loadOf(scratch_);
    }
    dirtyMachines_.clear();

    std::vector<std::int64_t> loads;
    for (int group : dirtyGroups_) {
        dirtyGroup_[static_cast<std::size_t>(group)] = 0;
        loads.clear();
        for (int machine : machinesOfGroup_[static_cast<std::size_t>(group)])
            loads.push_back(machineLoad_[static_cast<std::size_t>(machine)]);
        forEachPer<Per::MachineGroup>([&](auto tag, std::size_t term) {
            reprice(term, group, decltype(tag)::type::groupCost(loads, nullptr));
        });
    }
    dirtyGroups_.clear();

    if (dirtySchedule_) {
        dirtySchedule_ = false;
        forEachPer<Per::Schedule>([&](auto tag, std::size_t term) {
            reprice(term, 0, decltype(tag)::type::scheduleCost(schedule, placed_.data(), nullptr));
        });
    }
}

}  // namespace fab
