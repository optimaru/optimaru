#ifndef CL_SCORE_CALCULATION_PACKING_CACHE_HPP
#define CL_SCORE_CALCULATION_PACKING_CACHE_HPP

#include <cstdint>
#include <vector>

#include "cl/model/domain.hpp"
#include "cl/score/calculation/packing.hpp"

namespace cl {

// ---------------------------------------------------------------------------
// PackingCache
// ---------------------------------------------------------------------------
// The decodes of each container the search last asked for. Several
// constraints cost the same list of the same container (a move's candidate
// first, then, if the move is taken, the list it becomes), so a decode is
// looked up by its list and made once.
//
// Each container has a few slots. A list that is in none of them is decoded
// into the least recently used one, starting from the slot that shares the
// longest prefix with it. pin() keeps one list's slot from being reused: the
// search pins the list a container holds now, which is what its next
// candidates differ from in one place.
//
// What it returns is decode()'s result exactly, so the cache changes how long
// a cost takes and never what it is. It keeps scratch of its own: one cache
// serves one calculator (or one move) on one thread.
class PackingCache {
public:
    static constexpr int kSlots = 3;

    // Before the first packing() of a problem, and again whenever its facts
    // may have changed: sizes the slots and drops every decode if the facts
    // (sizes, rotations, the support ratio, the break weights, the stack
    // heights, bottomOnly, the layer limits and stacking rules, the allowed
    // containers, the segregation classes and distances, and the weights, load
    // limits, unloading orders and balance limits the decode and the kept costs
    // read) are not the ones the kept decodes were made for. The facts are
    // compared through a 64-bit hash, which is trusted: a collision
    // (practically impossible) would keep decodes made for other facts.
    void reset(const ContainerLoadingProblem& problem);

    const Packing& packing(const ContainerLoadingProblem& problem, int container,
                           const std::vector<int>& members);

    // Keep the decode of `members` for this container until the next pin().
    // If no slot holds it yet, the next packing() of that list is the one
    // kept; until then the slot pinned before is free to be reused.
    void pin(int container, const std::vector<int>& members);

    // How many lists were decoded (in full or from a prefix) and how many
    // were found in a slot, since the last reset() that dropped the decodes.
    std::int64_t decodes() const { return decodes_; }
    std::int64_t hits() const { return hits_; }

private:
    struct Slots {
        Packing slot[kSlots];
        bool valid[kSlots] = {};
        std::uint64_t used[kSlots] = {};
        int pinned = -1;
        bool pinNext = false;      // pin `pending` once it is decoded
        std::vector<int> pending;  // the list pin() asked for that no slot held yet
    };

    std::vector<Slots> containers_;
    std::uint64_t fingerprint_ = 0;
    std::uint64_t clock_ = 0;
    std::int64_t decodes_ = 0;
    std::int64_t hits_ = 0;
};

}  // namespace cl

#endif  // CL_SCORE_CALCULATION_PACKING_CACHE_HPP
