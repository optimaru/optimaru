// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP
#define OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP

#include <cstdint>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// evaluate_with_preview — the one way a strategy scores a candidate move
// ---------------------------------------------------------------------------
// `preview(objective, out)` asks the objective for the score of the moved
// solution without touching it and returns false when it cannot say;
// `apply()` and `undo()` perform and revert the move through the editor.
//
// Preview served: its score is returned. Declined: the move is applied,
// scored and undone. Under ScoreChecks::Full a served preview is additionally
// checked against the applied score, and a mismatch throws
// ScoreMismatchError, so every consumer's previews are verified in the mode
// built to catch exactly that.
// `served`, when given, reports whether the preview answered (so a caller can
// bound how much slow-path work it tolerates); `applied`, when given, whether
// apply() and undo() ran (a caller passing a no-op undo then knows the move is
// in place).
template <typename Solution, typename Preview, typename Apply, typename Undo>
Score evaluate_with_preview(Editor<Solution>& editor, Preview&& preview, Apply&& apply, Undo&& undo,
                            bool* served = nullptr, bool* applied = nullptr) {
    Score previewed;
    editor.count_work();
    const bool was_served = preview(editor.objective(), previewed);
    if (served != nullptr) *served = was_served;
    if (applied != nullptr) *applied = false;
    if (was_served && editor.score_checks() != ScoreChecks::Full) return previewed;
    if (applied != nullptr) *applied = true;
    apply();
    const Score actual = editor.score();
    undo();
    if (was_served && !scores_agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

// The score with `entity` holding `value` (assignment shape). Previewed when the
// objective can say, and the solution is then untouched; otherwise the value is
// assigned and left in place. `applied` reports which. Whoever tries several
// values may simply go on to the next one and assign the value it wants at the
// end. Under ScoreChecks::Full the change is always applied and a preview
// checked against it.
template <typename Solution>
Score score_change(Editor<Solution>& editor, int entity, int value, bool* applied = nullptr) {
    Score previewed;
    const bool served = editor.objective().previews_changes() &&
                        editor.objective().preview_change(entity, value, previewed);
    if (served) editor.count_work();
    if (applied != nullptr) *applied = !served || editor.score_checks() == ScoreChecks::Full;
    if (served && editor.score_checks() != ScoreChecks::Full) return previewed;
    editor.assign(entity, value);
    const Score actual = editor.score();
    if (served && !scores_agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

// Writes the changes in one batch.
template <typename Solution>
void assign_batch(Editor<Solution>& editor, const EntityChange* changes, int count) {
    editor.begin_batch();
    for (int i = 0; i < count; ++i) editor.assign(changes[i].entity, changes[i].value);
    editor.end_batch();
}

// score_change for several entities changed together: the score once every
// change is made. Previewed when the objective can say; otherwise the changes
// are written in one batch and left in place (`applied`). Under
// ScoreChecks::Full they always are, and a preview is checked against them.
// Each entity is listed at most once. `before`, when given, gets the entities
// at the values they held, only when the changes are written: that is when a
// caller may have to undo them.
template <typename Solution>
Score score_batch(Editor<Solution>& editor, const EntityChange* changes, int count,
                  bool* applied = nullptr, std::vector<EntityChange>* before = nullptr) {
    Score previewed;
    const bool served = editor.objective().previews_batches() &&
                        editor.objective().preview_batch(changes, count, previewed);
    if (served) editor.count_work(static_cast<std::uint64_t>(count) + 1);
    if (applied != nullptr) *applied = !served || editor.score_checks() == ScoreChecks::Full;
    if (served && editor.score_checks() != ScoreChecks::Full) return previewed;
    if (before != nullptr) {
        before->clear();
        for (int i = 0; i < count; ++i) {
            const int entity = changes[i].entity;
            before->push_back(
                    {entity, SolutionTraits<Solution>::value_of(editor.solution(), entity)});
        }
    }
    assign_batch(editor, changes, count);
    const Score actual = editor.score();
    if (served && !scores_agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP
