#ifndef BS_MOVE_CUSTOM_OPEN_SET_HPP
#define BS_MOVE_CUSTOM_OPEN_SET_HPP

#include <algorithm>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "bs/model/domain.hpp"
#include "bs/model/pricing.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace bs {

// Base of the three moves on the set of sizes in use: CloseBoxMove takes one out, OpenBoxMove puts
// one in, SwapBoxMove does both. A size stops counting only when its last parcel leaves, and a new
// one pays off only once many parcels moved to it, so single-parcel moves hardly ever change the
// set.
//
// commit() puts every parcel in its cheapest box of the planned set (BoxRanking) in the same step,
// which also undoes what single-parcel moves left elsewhere. Cost per move: one pass over the
// parcels and one over their groups.
class OpenSetMove : public optimaru::MoveOperator<BoxSizingProblem> {
public:
    explicit OpenSetMove(std::shared_ptr<const BoxRanking> ranking)
        : ranking_(std::move(ranking)) {}

    void undo_last(optimaru::OperatorContext<BoxSizingProblem>& ctx) override {
        ctx.editor.begin_batch();
        for (auto move = moved_.rbegin(); move != moved_.rend(); ++move) {
            ctx.editor.assign(move->first, move->second);
        }
        ctx.editor.end_batch();
    }

protected:
    // For a move's from(context). Null with one candidate: nothing to decide.
    template <typename Move, typename Context>
    static std::unique_ptr<Move> makeFor(const Context& context) {
        if (context.problem.boxCount() < 2) return nullptr;
        return std::make_unique<Move>(context.ranking);
    }

    // Reads the current solution: the parcels per box, the sizes in use, and the plan, which starts
    // as the sizes in use.
    void census(const BoxSizingProblem& problem) {
        const int boxCount = problem.boxCount();
        count_.assign(static_cast<std::size_t>(boxCount), 0);
        // No range check: ScoreCalculator::prepare has refused boxes outside -1..boxCount - 1.
        for (const Parcel& parcel : problem.parcels) {
            if (parcel.box >= 0) ++count_[parcel.box];
        }
        planned_.assign(static_cast<std::size_t>(boxCount), 0);
        closable_.clear();
        closed_.clear();
        types_ = 0;
        for (int b = 0; b < boxCount; ++b) {
            const bool required = problem.boxes[b].required;
            if (count_[b] > 0 || required) {
                planned_[b] = 1;
                ++types_;
                // Emptying a required size takes nothing out of use.
                if (count_[b] > 0 && !required) closable_.push_back(b);
            } else {
                closed_.push_back(b);
            }
        }
    }

    bool atLimit(const BoxSizingProblem& problem) const {
        return problem.maxBoxTypes && types_ >= *problem.maxBoxTypes;
    }

    // Puts every parcel in its cheapest box of the planned set. `closing` is the size the plan
    // takes out (-1 = none). When no planned size takes a parcel of it, the cheapest other size
    // that does joins the plan.
    //
    // Returns false with nothing written when no other candidate takes such a parcel, or when the
    // joined sizes put the plan above both maxBoxTypes and the number in use. Also false when
    // nothing moves. A parcel elsewhere that no planned size takes stays where it is.
    bool commit(optimaru::OperatorContext<BoxSizingProblem>& ctx, std::vector<int>& entities,
                int closing) {
        const BoxSizingProblem& problem = ctx.editor.solution();
        if (closing >= 0) {
            bool broughtIn = false;
            for (const std::vector<int>& group : ranking_->groups) {
                bool inClosing = false;
                for (int p : group) inClosing = inClosing || problem.parcels[p].box == closing;
                if (!inClosing || cheapestPlanned(problem, group.front()) >= 0) continue;
                const int other = ranking_->cheapestFor(problem, group.front(), closing);
                if (other < 0) return false;
                planned_[other] = 1;
                broughtIn = true;
            }
            if (broughtIn && problem.maxBoxTypes) {
                int plannedTypes = 0;
                for (char planned : planned_) plannedTypes += planned;
                if (plannedTypes > std::max(*problem.maxBoxTypes, types_)) return false;
            }
        }
        plannedOrder_.clear();
        for (int box : ranking_->order) {
            if (planned_[box]) plannedOrder_.push_back(box);
        }

        moved_.clear();
        ctx.editor.begin_batch();
        for (std::size_t g = 0; g < ranking_->groups.size(); ++g) {
            const std::vector<int>& group = ranking_->groups[g];
            // What takes one parcel of a group takes them all.
            int to = -1;
            if (ranking_->perGroup) {
                // Holds only the boxes that take the group.
                for (int box : ranking_->groupOrder[g]) {
                    if (planned_[box]) {
                        to = box;
                        break;
                    }
                }
            } else {
                for (int box : plannedOrder_) {
                    if (problem.fits(group.front(), box)) {
                        to = box;
                        break;
                    }
                }
            }
            if (to < 0) continue;
            for (int p : group) {
                const int from = problem.parcels[p].box;
                if (from < 0 || from == to) continue;  // -1: inside a ruin, that parcel is nowhere
                moved_.emplace_back(p, from);
                ctx.editor.assign(p, to);
                entities.push_back(p);
            }
        }
        ctx.editor.end_batch();
        return !moved_.empty();
    }

    std::shared_ptr<const BoxRanking> ranking_;

    // Scratch, reused across moves.
    std::vector<int> count_;     // parcels per box
    std::vector<char> planned_;  // per box: in the planned set
    std::vector<int> closable_;  // sizes in use that are not required
    std::vector<int> closed_;    // sizes not in use
    int types_ = 0;              // sizes in use, the required ones included

private:
    int cheapestPlanned(const BoxSizingProblem& problem, int parcel) const {
        for (int box : ranking_->orderOf(ranking_->groupOf[parcel])) {
            if (planned_[box] && problem.fits(parcel, box)) return box;
        }
        return -1;
    }

    std::vector<int> plannedOrder_;           // the planned set, cheapest first
    std::vector<std::pair<int, int>> moved_;  // (parcel, box before the move)
};

}  // namespace bs

#endif  // BS_MOVE_CUSTOM_OPEN_SET_HPP
