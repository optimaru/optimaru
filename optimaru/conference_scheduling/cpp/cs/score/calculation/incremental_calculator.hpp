#ifndef CS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP
#define CS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP

#include "cs/model/domain.hpp"
#include "cs/score/calculation/tallies.hpp"
#include "optimaru/score/calculation/objective.hpp"

namespace cs {

// The conference-scheduling implementation of the engine's
// optimaru::Objective at the default weights: the raw units of every
// constraint come from ConferenceTallies (kept up from the joins and leaves),
// and score() folds them with each component's kDefaultWeight
// (Breakdown::toScore). The constraint assembly reads the same tallies
// (cs/score/constraint/common.hpp), so the two paths share one definition of the
// incremental terms. The full-recompute reference is ScoreCalculator::score
// (checked in the tests and under ScoreChecks::Full).
class ConferenceSchedulingIncrementalScoreCalculator final
    : public optimaru::Objective<ConferenceSchedule> {
public:
    void rebuild(ConferenceSchedule& solution) override;
    void before_assign(int talkIndex) override;
    void after_assign(int talkIndex) override;
    Score score() override;

    // ConferenceTallies::isHotTalk: a selection bias for the search.
    bool isHotTalk(int talkIndex) const { return tallies_.isHotTalk(talkIndex); }

private:
    ConferenceSchedule* schedule_ = nullptr;
    ConferenceTallies tallies_;
};

}  // namespace cs

#endif  // CS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP
