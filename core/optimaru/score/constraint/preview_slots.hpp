// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_SCORE_CONSTRAINT_PREVIEW_SLOTS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_PREVIEW_SLOTS_HPP

#include <cassert>
#include <cstdint>

#include "optimaru/score/constraint/preview_pieces.hpp"

namespace optimaru {

// What a shared context worked out for the candidate lists of one move
// preview, so that the components asking about the same list get one walk
// (SharedConstraintContext::preview_pass). A preview prices at most two
// lists; a third, or a call outside a preview (pass 0), gets the scratch
// place and is worked out every time. A returned value stands until the next
// claim of another list. The T of a place is reused, so its buffers keep
// their capacity: fill a fresh one from the start.
template <typename T>
class PreviewSlots {
public:
    struct Claim {
        T& value;
        bool fresh;  // to be worked out by the caller
    };
    Claim claim(std::uint64_t pass, int unit) {
        if (pass == 0) return {scratch_, true};
        for (Slot& slot : slots_) {
            if (slot.pass == pass && slot.unit == unit) return {slot.value, false};
        }
        for (Slot& slot : slots_) {
            if (slot.pass == pass) continue;
            slot.pass = pass;
            slot.unit = unit;
            return {slot.value, true};
        }
        return {scratch_, true};
    }
    T& scratch() { return scratch_; }
    // At a reset: what was kept no longer holds.
    void clear() {
        for (Slot& slot : slots_) slot.pass = 0;
    }

private:
    struct Slot {
        std::uint64_t pass = 0;
        int unit = -1;
        T value{};
    };
    Slot slots_[2];
    T scratch_{};
};

// The runs in which the candidate contents of `list` differ from what it
// holds now: on_left(begin, end) for every run of its `size` positions that
// no piece takes, on_joined(piece) for every piece from elsewhere. For a cost
// that does not read the order (a load, a set of kinds); a move that only
// rearranges the list makes no call.
template <typename OnLeft, typename OnJoined>
inline void for_each_piece_change(int list, int size, const ListPiece* pieces, int count,
                                  OnLeft&& on_left, OnJoined&& on_joined) {
    constexpr int kMaxKept = 8;  // a preview has at most six pieces
    const ListPiece* kept[kMaxKept];
    int kept_count = 0;
    for (int p = 0; p < count; ++p) {
        if (pieces[p].list != list || pieces[p].detached()) {
            on_joined(pieces[p]);
            continue;
        }
        assert(kept_count < kMaxKept);
        int at = kept_count++;
        for (; at > 0 && kept[at - 1]->begin > pieces[p].begin; --at) kept[at] = kept[at - 1];
        kept[at] = &pieces[p];
    }
    int next = 0;
    for (int k = 0; k < kept_count; ++k) {
        if (kept[k]->begin > next) on_left(next, kept[k]->begin);
        next = kept[k]->end;
    }
    if (next < size) on_left(next, size);
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_PREVIEW_SLOTS_HPP
