#include "fab/model/decoder.hpp"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <map>
#include <numeric>
#include <stdexcept>
#include <tuple>

namespace fab {

namespace {

constexpr int kMaxPasses = 10000;
constexpr std::int64_t kNoRow = std::numeric_limits<std::int64_t>::max();

// One placed row; the hash of a set is the sum over its rows.
inline std::uint64_t placementHash(int row, int machine, Time start, Time end) {
    std::uint64_t x = (static_cast<std::uint64_t>(row) << 32) | static_cast<std::uint32_t>(machine);
    for (const Time part : {start, end}) {
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL + static_cast<std::uint64_t>(part);
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    }
    return x ^ (x >> 31);
}

inline Time overlap(Time startA, Time endA, Time startB, Time endB) {
    return std::max<Time>(0, checked::sub(std::min(endA, endB), std::max(startA, startB)));
}

}  // namespace

void Decoder::bind(const SemiconductorSchedule& schedule) {
    schedule_ = &schedule;
    machineItems_.assign(schedule.machines.size(), {});
    resourceItems_.assign(schedule.auxiliaryResources.size(), {});
    lastInTime_.assign(schedule.machines.size(), -1);
    apart_ = false;  // while the pins go in
    pinEntry_.assign(schedule.pinnedAssignments.size(), -1);
    for (std::size_t p = 0; p < schedule.pinnedAssignments.size(); ++p) {
        const Assignment& pin = schedule.pinnedAssignments[p];
        const int row = schedule.rowOf(pin.lot, pin.operation);
        const Operation& operation = schedule.operationOfRow(row);
        addMachineItem(pin.machine, pin.start, pin.end, operation.familyIndex, -1, row);
        pinEntry_[p] =
                static_cast<int>(machineItems_[static_cast<std::size_t>(pin.machine)].size()) - 1;
        addResourceItems(operation, pin.start, pin.end, -1);
    }
    const std::size_t n = schedule.rows.size();
    placement_.assign(n, Placement{});
    readyStep_.assign(n, kNever);
    for (const Lot& lot : schedule.lots) {
        if (!lot.operations.empty()) readyStep_[static_cast<std::size_t>(lot.firstRow)] = 0;
    }
    nextOperation_.assign(schedule.lots.size(), 0);
    steps_.clear();
    output_.clear();
    hash_ = 0;
    decidedSteps_ = 0;

    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const Lot& lotA = schedule.lotOfRow(a);
        const Lot& lotB = schedule.lotOfRow(b);
        return std::make_tuple(-lotA.priority, lotA.idOrder, a) <
               std::make_tuple(-lotB.priority, lotB.idOrder, b);
    });
    rowOfTie_ = order;
    tieOrder_.resize(n);
    for (std::size_t i = 0; i < n; ++i)
        tieOrder_[static_cast<std::size_t>(order[i])] = static_cast<std::int64_t>(i);

    apart_ = schedule.pinnedAssignments.empty();
    runOption_.clear();
    firstOption_.resize(n);
    for (std::size_t r = 0; r < n; ++r) {
        const Operation& operation = schedule.operationOfRow(static_cast<int>(r));
        firstOption_[r] = static_cast<int>(runOption_.size());
        for (const MachineOption& option : operation.eligibleMachines) {
            runOption_.push_back(operation.lastOptionOn(option.machine));
            if (option.duration <= 0) apart_ = false;
        }
    }
    lotKey_.assign(schedule.lots.size(), kNoRow);
    isChanged_.assign(n, 0);
    reusing_ = false;
}

void Decoder::addMachineItem(int machine, Time start, Time end, int family, int step, int row) {
    auto& items = machineItems_[static_cast<std::size_t>(machine)];
    const int index = static_cast<int>(items.size());
    int latest = index;
    if (index > 0) {
        const int before = items.back().latest;
        if (items[static_cast<std::size_t>(before)].end >= end) latest = before;
    }
    items.push_back({start, end, family, step, row, latest});
    if (!inTimeOrder(machine)) return;
    // Most items go last or close to it.
    int following = -1;
    int before = lastInTime_[static_cast<std::size_t>(machine)];
    while (before >= 0 && items[static_cast<std::size_t>(before)].start >= end) {
        following = before;
        before = items[static_cast<std::size_t>(before)].previous;
    }
    items.back().previous = before;
    items.back().next = following;
    linkInTime(machine, before, following, index, index);
}

// Around a place in the time order, the item before points to `next` and the
// one after to `previous`.
void Decoder::linkInTime(int machine, int before, int following, int next, int previous) {
    auto& items = machineItems_[static_cast<std::size_t>(machine)];
    if (before >= 0) items[static_cast<std::size_t>(before)].next = next;
    if (following >= 0)
        items[static_cast<std::size_t>(following)].previous = previous;
    else
        lastInTime_[static_cast<std::size_t>(machine)] = previous;
}

void Decoder::addResourceItems(const Operation& operation, Time start, Time end, int step) {
    for (int resource : operation.requiredResources) {
        auto& items = resourceItems_[static_cast<std::size_t>(resource)];
        const Time latest = items.empty() ? end : std::max(items.back().latestEnd, end);
        items.push_back({start, end, step, latest});
    }
}

void Decoder::truncate(int step) {
    if (step >= stepCount()) return;
    const SemiconductorSchedule& schedule = *schedule_;
    const std::size_t first =
            static_cast<std::size_t>(steps_[static_cast<std::size_t>(step)].output);
    hash_ = steps_[static_cast<std::size_t>(step)].hash;
    for (std::size_t i = first; i < output_.size(); ++i) {
        const int row = output_[i];
        const OperationRow& r = schedule.rows[static_cast<std::size_t>(row)];
        placement_[static_cast<std::size_t>(row)] = Placement{};
        const Lot& lot = schedule.lots[static_cast<std::size_t>(r.lot)];
        if (r.operation + 1 < static_cast<int>(lot.operations.size()))
            readyStep_[static_cast<std::size_t>(row + 1)] = kNever;
        int& next = nextOperation_[static_cast<std::size_t>(r.lot)];
        next = std::min(next, r.operation);
    }
    output_.resize(first);
    steps_.resize(static_cast<std::size_t>(step));
    for (std::size_t m = 0; m < machineItems_.size(); ++m) {
        auto& items = machineItems_[m];
        const bool linked = inTimeOrder(static_cast<int>(m));
        while (!items.empty() && items.back().stamp >= step) {
            const int previous = items.back().previous;
            const int next = items.back().next;
            items.pop_back();
            if (linked) linkInTime(static_cast<int>(m), previous, next, next, previous);
        }
    }
    for (auto& items : resourceItems_) {
        while (!items.empty() && items.back().stamp >= step) items.pop_back();
    }
}

void Decoder::placeRow(int row, int machine, Time start, Time end, bool pinned, int entry,
                       int step) {
    const SemiconductorSchedule& schedule = *schedule_;
    const OperationRow& r = schedule.rows[static_cast<std::size_t>(row)];
    Placement& p = placement_[static_cast<std::size_t>(row)];
    p.step = step;
    p.machine = machine;
    p.start = start;
    p.end = end;
    p.seq = static_cast<std::int64_t>(output_.size());
    p.pinned = pinned;
    p.entry = entry;
    output_.push_back(row);
    hash_ += placementHash(row, machine, start, end);
    nextOperation_[static_cast<std::size_t>(r.lot)] = r.operation + 1;
    const Lot& lot = schedule.lots[static_cast<std::size_t>(r.lot)];
    if (r.operation + 1 < static_cast<int>(lot.operations.size()))
        readyStep_[static_cast<std::size_t>(row + 1)] = step + 1;
}

// The key orders by (rank, -lot priority, lot id).
void Decoder::offerLot(int l, const int* option, const std::int64_t* rank) {
    const Lot& lot = schedule_->lots[static_cast<std::size_t>(l)];
    const int position = nextOperation_[static_cast<std::size_t>(l)];
    std::int64_t key = kNoRow;
    if (position < static_cast<int>(lot.operations.size())) {
        const std::size_t row = static_cast<std::size_t>(lot.firstRow + position);
        if (option[row] >= 0)
            key = rank[row] * static_cast<std::int64_t>(tieOrder_.size()) + tieOrder_[row];
    }
    lotKey_[static_cast<std::size_t>(l)] = key;
}

int Decoder::redecode(int step, const std::vector<int>& changed, const int* option,
                      const std::int64_t* rank) {
    previousFrom_ = std::min(step, stepCount());
    previousStart_ = outputStartOf(step);
    previousSteps_.assign(steps_.begin() + previousFrom_, steps_.end());
    previousOutput_.assign(output_.begin() + previousStart_, output_.end());
    previousPlacement_.clear();
    for (int row : previousOutput_)
        previousPlacement_.push_back(placement_[static_cast<std::size_t>(row)]);
    truncate(step);

    reusing_ = apart_;
    reusedFrom_ = -1;
    changedToPlace_ = 0;
    for (int row : changed) {
        char& mark = isChanged_[static_cast<std::size_t>(row)];
        if (!mark) ++changedToPlace_;
        mark = 1;
    }
    run(option, rank);
    for (int row : changed) isChanged_[static_cast<std::size_t>(row)] = 0;
    reusing_ = false;
    return reusedFrom_ < 0 ? static_cast<int>(output_.size()) : reusedFrom_;
}

void Decoder::restore() {
    truncate(previousFrom_);
    reuseFrom(0);
}

void Decoder::reuseFrom(std::size_t from) {
    for (std::size_t s = from; s < previousSteps_.size(); ++s) {
        const int step = stepCount();
        steps_.push_back({static_cast<int>(output_.size()), hash_});
        const std::size_t first =
                static_cast<std::size_t>(previousSteps_[s].output - previousStart_);
        const std::size_t last =
                s + 1 < previousSteps_.size()
                        ? static_cast<std::size_t>(previousSteps_[s + 1].output - previousStart_)
                        : previousOutput_.size();
        for (std::size_t i = first; i < last; ++i) {
            const int row = previousOutput_[i];
            const Placement& p = previousPlacement_[i];
            if (p.pinned) {
                placeRow(row, p.machine, p.start, p.end, true, p.entry, step);
                continue;
            }
            const Operation& operation = schedule_->operationOfRow(row);
            addMachineItem(p.machine, p.start, p.end, operation.familyIndex, step, row);
            addResourceItems(operation, p.start, p.end, step);
            const int entry =
                    static_cast<int>(machineItems_[static_cast<std::size_t>(p.machine)].size()) - 1;
            placeRow(row, p.machine, p.start, p.end, false, entry, step);
        }
    }
}

void Decoder::run(const int* option, const std::int64_t* rank) {
    const SemiconductorSchedule& schedule = *schedule_;
    const int lots = static_cast<int>(schedule.lots.size());
    for (int l = 0; l < lots; ++l) offerLot(l, option, rank);
    std::size_t previousStep = 0;
    for (;;) {
        if (reusing_ && changedToPlace_ == 0) {
            const int placed = static_cast<int>(output_.size());
            while (previousStep < previousSteps_.size() &&
                   previousSteps_[previousStep].output < placed)
                ++previousStep;
            if (previousStep < previousSteps_.size() &&
                previousSteps_[previousStep].output == placed &&
                previousSteps_[previousStep].hash == hash_) {
                reusedFrom_ = placed;
                reuseFrom(previousStep);
                return;
            }
        }
        std::int64_t least = kNoRow;
        for (const std::int64_t key : lotKey_) least = key < least ? key : least;
        if (least == kNoRow) return;
        ++decidedSteps_;
        const auto nextRow = [&](int l) {
            return schedule.lots[static_cast<std::size_t>(l)].firstRow +
                   nextOperation_[static_cast<std::size_t>(l)];
        };
        const auto chosenOption = [&](int row) -> const MachineOption& {
            return *runOption_[static_cast<std::size_t>(
                    firstOption_[static_cast<std::size_t>(row)] + option[row])];
        };
        const int selected = rowOfTie_[static_cast<std::size_t>(
                least % static_cast<std::int64_t>(rowOfTie_.size()))];
        const int lot = schedule.rows[static_cast<std::size_t>(selected)].lot;
        const int step = stepCount();
        steps_.push_back({static_cast<int>(output_.size()), hash_});

        const int pin = schedule.pinOfRow[static_cast<std::size_t>(selected)];
        if (pin >= 0) {
            const Assignment& a = schedule.pinnedAssignments[static_cast<std::size_t>(pin)];
            placeRow(selected, a.machine, a.start, a.end, true,
                     pinEntry_[static_cast<std::size_t>(pin)], step);
            offerLot(lot, option, rank);
            continue;
        }
        const Operation& operation = schedule.operationOfRow(selected);
        const MachineOption& chosen = chosenOption(selected);
        const int m = chosen.machine;
        const Machine& machine = schedule.machines[static_cast<std::size_t>(m)];

        batch_.clear();
        batch_.push_back(selected);
        if (machine.isBatch()) {
            candidates_.clear();
            for (int l = 0; l < lots; ++l) {
                const std::int64_t key = lotKey_[static_cast<std::size_t>(l)];
                if (key == kNoRow || l == lot) continue;
                const int row = nextRow(l);
                const MachineOption& other = chosenOption(row);
                if (other.machine == m && other.duration == chosen.duration &&
                    schedule.operationOfRow(row).familyIndex == operation.familyIndex)
                    candidates_.emplace_back(key, row);
            }
            std::sort(candidates_.begin(), candidates_.end());
            for (const auto& [key, row] : candidates_) {
                if (static_cast<int>(batch_.size()) >= machine.batchCapacity) break;
                batch_.push_back(row);
            }
        }

        Time ready = 0;
        bool first = true;
        for (int row : batch_) {
            const OperationRow& r = schedule.rows[static_cast<std::size_t>(row)];
            const Lot& lot = schedule.lots[static_cast<std::size_t>(r.lot)];
            Time time;
            if (r.operation == 0) {
                time = lot.releaseTime;
            } else {
                const Placement& previous = placement_[static_cast<std::size_t>(row - 1)];
                const Machine& previousMachine =
                        schedule.machines[static_cast<std::size_t>(previous.machine)];
                const Time wait = std::max(
                        schedule.transportTime(previousMachine.groupIndex, machine.groupIndex),
                        lot.operations[static_cast<std::size_t>(r.operation - 1)].minQueueTime);
                time = checked::add(previous.end, wait);
            }
            ready = first ? time : std::max(ready, time);
            first = false;
        }
        const Time start = earliestStart(m, operation, ready, chosen.duration);
        const Time end = checked::add(start, chosen.duration);
        for (int row : batch_) {
            addMachineItem(m, start, end, operation.familyIndex, step, row);
            addResourceItems(schedule.operationOfRow(row), start, end, step);
            const int entry =
                    static_cast<int>(machineItems_[static_cast<std::size_t>(m)].size()) - 1;
            placeRow(row, m, start, end, false, entry, step);
            if (reusing_ && isChanged_[static_cast<std::size_t>(row)]) --changedToPlace_;
            offerLot(schedule.rows[static_cast<std::size_t>(row)].lot, option, rank);
        }
    }
}

Time Decoder::earliestStart(int m, const Operation& operation, Time ready, Time duration) const {
    const SemiconductorSchedule& schedule = *schedule_;
    const Machine& machine = schedule.machines[static_cast<std::size_t>(m)];
    const auto& items = machineItems_[static_cast<std::size_t>(m)];
    const int family = operation.familyIndex;
    Time start = std::max<Time>(0, ready);
    // In time order, the last item that ends by `start`: `start` only grows,
    // so it only moves on.
    const bool ordered = inTimeOrder(m);
    int before = ordered ? lastInTime_[static_cast<std::size_t>(m)] : -1;
    int following = -1;
    while (before >= 0 && items[static_cast<std::size_t>(before)].end > start) {
        following = before;
        before = items[static_cast<std::size_t>(before)].previous;
    }
    for (int pass = 0; pass < kMaxPasses; ++pass) {
        // Machine downtime: jump past the first window (by start) in the way,
        // until none is.
        for (bool moved = true; moved;) {
            moved = false;
            for (const TimeWindow& window : machine.unavailableByStart) {
                if (overlap(start, checked::add(start, duration), window.start, window.end) > 0) {
                    start = window.end;
                    moved = true;
                    break;
                }
            }
        }
        const Time end = checked::add(start, duration);

        // The selected operation's resources: downtime, then capacity.
        bool conflict = false;
        Time conflictEnd = 0;
        for (int r : operation.requiredResources) {
            const AuxiliaryResource& resource =
                    schedule.auxiliaryResources[static_cast<std::size_t>(r)];
            bool down = false;
            Time downEnd = 0;
            for (const TimeWindow& window : resource.unavailable) {
                if (overlap(start, end, window.start, window.end) > 0) {
                    downEnd = down ? std::max(downEnd, window.end) : window.end;
                    down = true;
                }
            }
            int users = 0;
            Time firstFree = 0;
            const auto& used = resourceItems_[static_cast<std::size_t>(r)];
            const bool idle = used.empty() || used.back().latestEnd <= start;
            for (std::size_t i = 0; !idle && i < used.size(); ++i) {
                const ResourceItem& item = used[i];
                if (overlap(start, end, item.start, item.end) > 0) {
                    firstFree = users == 0 ? item.end : std::min(firstFree, item.end);
                    ++users;
                }
            }
            if (down) {
                conflictEnd = std::max(conflict ? conflictEnd : 0, downEnd);
                conflict = true;
            }
            if (users >= resource.capacity) {
                conflictEnd = std::max(conflict ? conflictEnd : 0, firstFree);
                conflict = true;
            }
        }
        if (conflict) {
            start = conflictEnd;
            continue;
        }

        if (ordered) {
            while (following >= 0 && items[static_cast<std::size_t>(following)].end <= start) {
                before = following;
                following = items[static_cast<std::size_t>(following)].next;
            }
            // Past every item it would overlap, then past the setup.
            Time free = start;
            for (int i = following; i >= 0 && items[static_cast<std::size_t>(i)].start < end;
                 i = items[static_cast<std::size_t>(i)].next)
                free = items[static_cast<std::size_t>(i)].end;
            if (free == start && before >= 0) {
                const MachineItem& last = items[static_cast<std::size_t>(before)];
                free = std::max(start,
                                checked::add(last.end, schedule.setupTime(machine.groupIndex,
                                                                          last.family, family)));
            }
            if (free == start) return start;
            start = free;
            continue;
        }

        // The machine's own items. From the latest end on none is in the way,
        // and the latest-ending one is the setup's.
        const MachineItem* previous = nullptr;
        if (!items.empty()) {
            const MachineItem& latest = items[static_cast<std::size_t>(items.back().latest)];
            if (latest.end <= start) previous = &latest;
        }
        const bool atTheEnd = items.empty() || previous != nullptr;
        bool overlapping = false;
        Time overlapEnd = 0;
        const MachineItem* incompatible = nullptr;
        for (std::size_t i = 0; !atTheEnd && i < items.size(); ++i) {
            const MachineItem& item = items[i];
            if (overlap(start, end, item.start, item.end) <= 0) continue;
            overlapEnd = overlapping ? std::max(overlapEnd, item.end) : item.end;
            overlapping = true;
            if (item.family != family && (incompatible == nullptr || item.end > incompatible->end))
                incompatible = &item;
        }
        if (!machine.isBatch() && overlapping) {
            start = overlapEnd;
            continue;
        }
        if (machine.isBatch()) {
            if (incompatible != nullptr) {
                start = checked::add(
                        incompatible->end,
                        schedule.setupTime(machine.groupIndex, incompatible->family, family));
                continue;
            }
            if (overlapping) {
                start = overlapEnd;
                continue;
            }
        }
        // The setup from the latest-ending earlier item (the first such).
        for (std::size_t i = 0; !atTheEnd && i < items.size(); ++i) {
            const MachineItem& item = items[i];
            if (item.end <= start && (previous == nullptr || item.end > previous->end))
                previous = &item;
        }
        if (previous != nullptr &&
            !(machine.isBatch() && previous->family == family && previous->end == start)) {
            const Time required =
                    checked::add(previous->end,
                                 schedule.setupTime(machine.groupIndex, previous->family, family));
            if (start < required) {
                start = required;
                continue;
            }
        }
        return start;
    }
    throw std::runtime_error("failed to place operation inside the scheduling horizon");
}

std::vector<Assignment> Decoder::assignments() const {
    const SemiconductorSchedule& schedule = *schedule_;
    std::vector<Assignment> out;
    out.reserve(output_.size());
    for (int row : output_) {
        const OperationRow& r = schedule.rows[static_cast<std::size_t>(row)];
        const Placement& p = placement_[static_cast<std::size_t>(row)];
        Assignment a;
        a.lot = r.lot;
        a.operation = r.operation;
        a.machine = p.machine;
        a.start = p.start;
        a.end = p.end;
        if (p.pinned) {
            const int pin = schedule.pinOfRow[static_cast<std::size_t>(row)];
            a.batchId = schedule.pinnedAssignments[static_cast<std::size_t>(pin)].batchId;
        }
        out.push_back(std::move(a));
    }

    // Batch ids: per batch machine (machine order), its items stably sorted
    // by (start, end), grouped by (family, start, end) in first-appearance
    // order, numbered by one counter over all machines. Pin items count.
    std::vector<std::vector<int>> groupOfItem(schedule.machines.size());
    std::vector<std::vector<int>> idOfGroup(schedule.machines.size());
    int counter = 0;
    for (std::size_t m = 0; m < schedule.machines.size(); ++m) {
        if (!schedule.machines[m].isBatch()) continue;
        const auto& items = machineItems_[m];
        std::vector<int> order(items.size());
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            const MachineItem& x = items[static_cast<std::size_t>(a)];
            const MachineItem& y = items[static_cast<std::size_t>(b)];
            return std::tie(x.start, x.end) < std::tie(y.start, y.end);
        });
        std::map<std::tuple<int, Time, Time>, int> groups;
        groupOfItem[m].assign(items.size(), -1);
        for (int index : order) {
            const MachineItem& item = items[static_cast<std::size_t>(index)];
            auto [it, inserted] = groups.try_emplace({item.family, item.start, item.end},
                                                     static_cast<int>(groups.size()));
            if (inserted) idOfGroup[m].push_back(++counter);
            groupOfItem[m][static_cast<std::size_t>(index)] = it->second;
        }
    }
    for (std::size_t i = 0; i < output_.size(); ++i) {
        const Placement& p = placement_[static_cast<std::size_t>(output_[i])];
        const std::size_t m = static_cast<std::size_t>(p.machine);
        if (!schedule.machines[m].isBatch()) continue;
        const int group = groupOfItem[m][static_cast<std::size_t>(p.entry)];
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "B%03d",
                      idOfGroup[m][static_cast<std::size_t>(group)]);
        out[i].batchId = std::string(buffer);
    }
    return out;
}

std::vector<int> defaultChoices(const SemiconductorSchedule& schedule) {
    std::vector<int> choices(schedule.rows.size(), 0);
    for (int row = 0; row < schedule.rowCount(); ++row) {
        const auto& options = schedule.operationOfRow(row).eligibleMachines;
        int best = 0;
        for (int i = 1; i < static_cast<int>(options.size()); ++i) {
            const MachineOption& a = options[static_cast<std::size_t>(i)];
            const MachineOption& b = options[static_cast<std::size_t>(best)];
            if (std::tie(a.preferenceCost, a.duration) < std::tie(b.preferenceCost, b.duration))
                best = i;
        }
        choices[static_cast<std::size_t>(row)] = best;
    }
    return choices;
}

void seedState(const SemiconductorSchedule& schedule, const std::vector<int>& choices,
               std::vector<int>& selected, std::vector<int>& ranks) {
    const int n = schedule.rowCount();
    std::vector<int> seeded(static_cast<std::size_t>(n), -1);
    for (std::size_t i = 0; i < schedule.assignments.size(); ++i) {
        const Assignment& a = schedule.assignments[i];
        seeded[static_cast<std::size_t>(schedule.rowOf(a.lot, a.operation))] = static_cast<int>(i);
    }
    selected = choices;
    for (int row = 0; row < n; ++row) {
        const int index = seeded[static_cast<std::size_t>(row)];
        if (index < 0) continue;
        const Assignment& a = schedule.assignments[static_cast<std::size_t>(index)];
        const auto& options = schedule.operationOfRow(row).eligibleMachines;
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            const MachineOption& option = options[static_cast<std::size_t>(i)];
            if (option.machine == a.machine && option.duration == a.end - a.start)
                selected[static_cast<std::size_t>(row)] = i;  // the last match wins
        }
    }
    std::vector<int> order(static_cast<std::size_t>(n));
    std::iota(order.begin(), order.end(), 0);
    auto key = [&](int row) {
        const int index = seeded[static_cast<std::size_t>(row)];
        const bool unseeded = index < 0;
        const Time start =
                unseeded ? 0 : schedule.assignments[static_cast<std::size_t>(index)].start;
        return std::make_tuple(unseeded, start, row);
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return key(a) < key(b); });
    ranks.assign(static_cast<std::size_t>(n), 0);
    for (int rank = 0; rank < n; ++rank)
        ranks[static_cast<std::size_t>(order[static_cast<std::size_t>(rank)])] = rank;
}

std::vector<Assignment> decode(const SemiconductorSchedule& schedule,
                               const std::vector<int>& option,
                               const std::vector<std::int64_t>& rank) {
    if (option.size() != schedule.rows.size() || rank.size() != schedule.rows.size())
        throw std::invalid_argument("decode needs one option and one rank per operation row");
    Decoder decoder;
    decoder.bind(schedule);
    // Any rank is allowed here; the decoder takes their order.
    std::vector<std::int64_t> ordered(rank);
    std::sort(ordered.begin(), ordered.end());
    ordered.erase(std::unique(ordered.begin(), ordered.end()), ordered.end());
    std::vector<std::int64_t> position(rank.size());
    for (std::size_t r = 0; r < rank.size(); ++r)
        position[r] = std::lower_bound(ordered.begin(), ordered.end(), rank[r]) - ordered.begin();
    decoder.run(option.data(), position.data());
    return decoder.assignments();
}

void valuesToState(const SemiconductorSchedule& schedule, std::vector<int>& option,
                   std::vector<std::int64_t>& rank) {
    const std::size_t n = schedule.rows.size();
    option.resize(n);
    rank.resize(n);
    for (std::size_t r = 0; r < n; ++r) {
        const int value = schedule.rows[r].value;
        option[r] = schedule.optionIndexOf(static_cast<int>(r), value);
        rank[r] = value < 0 ? 0 : schedule.rankOf(value);
    }
}

std::vector<Assignment> decodeValues(const SemiconductorSchedule& schedule) {
    std::vector<int> option;
    std::vector<std::int64_t> rank;
    valuesToState(schedule, option, rank);
    return decode(schedule, option, rank);
}

}  // namespace fab
