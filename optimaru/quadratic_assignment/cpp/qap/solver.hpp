#ifndef QAP_SOLVER_HPP
#define QAP_SOLVER_HPP

#include <utility>

#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver_config.hpp"
#include "qap/catalog/moves.hpp"
#include "qap/model/domain.hpp"

namespace qap {

// Solves a quadratic assignment problem with optimaru::Solver: the default constraints and swap
// moves, which exchange the locations of two facilities. So every state of the search is a
// permutation.
//
// Change moves, ruin and recreate, descent, value recommenders, ejection chains and iterated local
// search assign one facility at a time and would break the permutation, so Config does not offer
// them. Throws std::logic_error if the result is not a bijection.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * facility count,
    // 400, 3200); a stalled search restarts with twice the history, unless it starts from a seed.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::AcceptanceConfig {
        // The moves of move/custom/, each with its own switch. There are none yet.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: starts from the identity (facility i at location i) or, with
    // problem.warmStart, from the current assignment; writes the best one and problem.score, and
    // resets problem.warmStart. Throws std::invalid_argument on an invalid problem or a warm start
    // that is not a full bijection.
    void solve(QuadraticAssignmentProblem& problem);

    // The same solve, scored by the caller's assembly (qap/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(QuadraticAssignmentProblem& problem,
               optimaru::DecomposedObjective<QuadraticAssignmentProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const QuadraticAssignmentProblem& problem;  // a full bijection, which a move keeps
};

}  // namespace qap

#endif  // QAP_SOLVER_HPP
