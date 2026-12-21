#include "cl/score/calculation/packing_cache.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace cl {

// ---------------------------------------------------------------------------
// PackingCache
// ---------------------------------------------------------------------------

namespace {

// A 64-bit hash taken a word at a time: each word is folded in and the state
// mixed with splitmix64's finalizer (a bijection), so one changed word always
// changes the state. A reset runs it over every item, so it is kept cheap.
struct Hash {
    std::uint64_t value = 0x9e3779b97f4a7c15ull;
    void add(std::uint64_t word) {
        std::uint64_t x = value ^ word;
        x ^= x >> 30;
        x *= 0xbf58476d1ce4e5b9ull;
        x ^= x >> 27;
        x *= 0x94d049bb133111ebull;
        x ^= x >> 31;
        value = x + 0x9e3779b97f4a7c15ull;
    }
    void add(double number) {
        std::uint64_t word = 0;
        std::memcpy(&word, &number, sizeof(word));
        add(word);
    }
    void add(std::int64_t number) { add(static_cast<std::uint64_t>(number)); }
    void add(int number) { add(static_cast<std::uint64_t>(static_cast<std::int64_t>(number))); }
};

// Everything a decode or one of the kept costs reads.
std::uint64_t factsOf(const ContainerLoadingProblem& problem) {
    Hash hash;
    hash.add(problem.minSupportRatio);
    for (int l = 0; l < 3; ++l) {
        hash.add(problem.breakWeights.unplaced[l]);
        hash.add(problem.breakWeights.blocking[l]);
        hash.add(problem.breakWeights.overload[l]);
        hash.add(problem.breakWeights.stacking[l]);
        hash.add(problem.breakWeights.optional[l]);
        hash.add(problem.breakWeights.segregation[l]);
        hash.add(problem.breakWeights.zone[l]);
    }
    hash.add(problem.reachLength);
    hash.add(static_cast<std::int64_t>(problem.stopZones.size()));
    for (const StopZone& zone : problem.stopZones) {
        hash.add(zone.unloadOrder);
        hash.add(zone.length);
    }
    hash.add(static_cast<std::int64_t>(problem.containers.size()));
    for (const Container& container : problem.containers) {
        hash.add(container.length);
        hash.add(container.width);
        hash.add(container.fillHeight);  // what the decoder fills up to
        // The axle loads are kept with a decode.
        if (!container.axleGroups.empty()) {
            hash.add(container.tareWeight ? *container.tareWeight : -1);
            for (const AxleGroup& axle : container.axleGroups) {
                hash.add(axle.position);
                hash.add(axle.maxLoad);
                hash.add(axle.emptyLoad ? *axle.emptyLoad : -1);
            }
        }
        // An optional item may not take the placed weight above the limit.
        if (problem.anyOptional) hash.add(container.maxWeight ? *container.maxWeight : -1);
        // The balance limit's cost is kept with a decode too.
        if (container.maxOffsetLength || container.maxOffsetWidth) {
            hash.add(container.maxOffsetLength ? *container.maxOffsetLength : -1.0);
            hash.add(container.maxOffsetWidth ? *container.maxOffsetWidth : -1.0);
        }
    }
    hash.add(static_cast<std::int64_t>(problem.items.size()));
    for (const Item& item : problem.items) {
        hash.add(item.length);
        hash.add(item.width);
        hash.add(item.height);
        hash.add(static_cast<int>(item.rotations));
        hash.add(item.weight);
        hash.add(item.maxLoadOnTop ? *item.maxLoadOnTop : std::int64_t{-1});
        // Whether it has an unloading order, whether it is bottomOnly and its
        // layer limit (0 = none) in one word: a reset hashes every item.
        hash.add(static_cast<std::int64_t>(item.unloadOrder ? 1 : 0) |
                 static_cast<std::int64_t>(item.bottomOnly ? 2 : 0) |
                 (static_cast<std::int64_t>(item.optional ? 4 : 0)) |
                 (static_cast<std::int64_t>(item.maxStackLayers ? *item.maxStackLayers : 0) << 3) |
                 (static_cast<std::int64_t>(item.priority) << 34));
        hash.add(item.unloadOrder ? *item.unloadOrder : 0);
        hash.add(item.manualUnload ? 1 : 0);
    }
    if (problem.anyStackRule) {
        for (int group : problem.stackGroupOf) hash.add(group);
        for (char rule : problem.forbidden) hash.add(static_cast<int>(rule));
    }
    for (char allowed : problem.allowedIn) hash.add(static_cast<int>(allowed));
    if (problem.anySegregation) {
        for (int segregation : problem.segregationOf) hash.add(segregation);
        for (int keep : problem.apart) hash.add(keep);
    }
    return hash.value;
}

int commonPrefix(const std::vector<int>& a, const std::vector<int>& b) {
    const std::size_t limit = std::min(a.size(), b.size());
    std::size_t same = 0;
    while (same < limit && a[same] == b[same]) ++same;
    return static_cast<int>(same);
}

}  // namespace

void PackingCache::reset(const ContainerLoadingProblem& problem) {
    const std::uint64_t facts = factsOf(problem);
    if (facts == fingerprint_ && containers_.size() == problem.containers.size()) return;
    fingerprint_ = facts;
    containers_.assign(problem.containers.size(), Slots());
    clock_ = 0;
    decodes_ = 0;
    hits_ = 0;
}

const Packing& PackingCache::packing(const ContainerLoadingProblem& problem, int container,
                                     const std::vector<int>& members) {
    Slots& slots = containers_[static_cast<std::size_t>(container)];
    ++clock_;
    for (int i = 0; i < kSlots; ++i) {
        if (!slots.valid[i] || slots.slot[i].members != members) continue;
        slots.used[i] = clock_;
        ++hits_;
        if (slots.pinNext && members == slots.pending) {
            slots.pinned = i;
            slots.pinNext = false;
        }
        return slots.slot[i];
    }

    int source = -1;
    int sourcePrefix = 0;
    for (int i = 0; i < kSlots; ++i) {
        if (!slots.valid[i]) continue;
        const int prefix = commonPrefix(slots.slot[i].members, members);
        if (prefix > sourcePrefix) {
            source = i;
            sourcePrefix = prefix;
        }
    }
    int target = -1;
    for (int i = 0; i < kSlots; ++i) {
        if (i == slots.pinned && !slots.pinNext) continue;
        if (target < 0 || !slots.valid[i] ||
            (slots.valid[target] && slots.used[i] < slots.used[target]))
            target = i;
        if (!slots.valid[target]) break;
    }
    if (source >= 0 && source != target) slots.slot[target] = slots.slot[source];
    decode(problem, container, members, slots.slot[target], source >= 0 ? sourcePrefix : 0);
    slots.valid[target] = true;
    slots.used[target] = clock_;
    ++decodes_;
    if (slots.pinNext && members == slots.pending) {
        slots.pinned = target;
        slots.pinNext = false;
    }
    return slots.slot[target];
}

void PackingCache::pin(int container, const std::vector<int>& members) {
    Slots& slots = containers_[static_cast<std::size_t>(container)];
    for (int i = 0; i < kSlots; ++i) {
        if (slots.valid[i] && slots.slot[i].members == members) {
            slots.pinned = i;
            slots.pinNext = false;
            return;
        }
    }
    slots.pending = members;
    slots.pinNext = true;
}

}  // namespace cl
