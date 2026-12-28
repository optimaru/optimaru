// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP
#define OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP

#include <cstdint>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// Scores a candidate move. `preview(objective, out)` asks for the score without making the move and
// returns false when it cannot say; the move is then made with `apply()`, scored and reverted with
// `undo()`. Under ScoreChecks::Full a preview is checked against the applied score
// (ScoreMismatchError).
//
// Optional outputs: `served`, whether the preview answered; `applied`, whether apply() and undo()
// ran (with a no-op undo the move is then in place).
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
    if (was_served && !editor.agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

// The score with `entity` holding `value` (assignment shape). Previewed when possible; otherwise
// the value is assigned and left in place (`applied`). To try several values, call it for each and
// assign the chosen one at the end. Under ScoreChecks::Full the change is always applied.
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
    if (served && !editor.agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

// Writes the changes in one batch.
template <typename Solution>
void assign_batch(Editor<Solution>& editor, const EntityChange* changes, int count) {
    editor.begin_batch();
    for (int i = 0; i < count; ++i) editor.assign(changes[i].entity, changes[i].value);
    editor.end_batch();
}

// The same for several entities changed together, each listed at most once. `before`, when given,
// gets the entities at their old values when the changes were written, so that the caller can undo
// them.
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
    if (served && !editor.agree(previewed, actual)) throw ScoreMismatchError(previewed, actual);
    return actual;
}

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_PREVIEW_EVALUATION_HPP
