#include "cs/score/calculation/incremental_calculator.hpp"

#include "cs/score/calculation/score_calculator.hpp"

namespace cs {

void ConferenceSchedulingIncrementalScoreCalculator::rebuild(ConferenceSchedule& solution) {
    ScoreCalculator::prepare(solution);
    schedule_ = &solution;
    tallies_.reset(solution);
}

void ConferenceSchedulingIncrementalScoreCalculator::before_assign(int talkIndex) {
    tallies_.retract(talkIndex);
}

void ConferenceSchedulingIncrementalScoreCalculator::after_assign(int talkIndex) {
    const int now = schedule_->talks[talkIndex].slotRoom;
    if (now >= 0) tallies_.insert(talkIndex, now);
}

Score ConferenceSchedulingIncrementalScoreCalculator::score() {
    return tallies_.breakdown().toScore();
}

}  // namespace cs
