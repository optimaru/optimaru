#ifndef CL_SCORE_CALCULATION_PACKING_CACHE_HPP
#define CL_SCORE_CALCULATION_PACKING_CACHE_HPP

#include <cstdint>
#include <vector>

#include "cl/model/domain.hpp"
#include "cl/score/calculation/packing.hpp"

namespace cl {

// The decodes of each container the search last asked for. Several constraints cost the same list,
// so it is decoded once and looked up after that.
//
// Each container has a few slots. A new list goes into the least recently used one, decoded from
// the slot that shares the longest prefix with it. pin() keeps a slot from being reused: the search
// pins the list a container holds now, since the next candidates differ from it in one place.
//
// The results are exactly decode()'s. Not thread-safe: one cache per calculator or move.
class PackingCache {
public:
    static constexpr int kSlots = 3;

    // Call it before the first packing() of a problem and whenever its facts may have changed. It
    // drops the decodes only if the facts they were made for have changed, compared by a 64-bit
    // hash (a collision is practically impossible).
    void reset(const ContainerLoadingProblem& problem);

    const Packing& packing(const ContainerLoadingProblem& problem, int container,
                           const std::vector<int>& members);

    // Keeps the decode of `members` until the next pin(). If no slot holds it yet, the next
    // packing() of that list is the one kept.
    void pin(int container, const std::vector<int>& members);

    // Lists decoded, and lists found in a slot, since the last reset() that dropped the decodes.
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
