// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_PREVIEW_PIECES_HPP
#define OPTIMARU_SCORE_CONSTRAINT_PREVIEW_PIECES_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/levels.hpp"

namespace optimaru {

// sequence shape: one run of a list as it is now, from which a previewed list is
// pieced together. The move kinds the engine previews rearrange runs of the
// existing lists, so a candidate list is at most five such pieces (an
// intra-list swap), plus one detached element for preview_insert.
struct ListPiece {
    int list;       // the list the run is taken from; -1 = one detached element
    int begin;      // [begin, end) positions of that list; for a detached
    int end;        // element, begin is the element and end == begin + 1
    bool reversed;  // traversed from end - 1 down to begin

    int size() const { return end - begin; }
    bool detached() const { return list < 0; }
};

// The most pieces the engine gives one previewed list.
constexpr int kMaxPreviewPieces = 6;

// One list of a previewed move: the unit, its candidate contents as pieces of
// the current lists, and (for constraints without the piecewise contract) the
// same contents materialized. `members` is null while nothing needs it: the
// objective materializes only when a constraint in the assembly lacks the
// piecewise contract or declines a piecewise answer.
struct PreviewedUnit {
    int unit;
    const std::vector<int>* members;
    const ListPiece* pieces;
    int piece_count;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_PREVIEW_PIECES_HPP
