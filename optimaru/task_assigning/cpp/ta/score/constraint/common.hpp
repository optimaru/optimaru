#ifndef TA_SCORE_CONSTRAINT_COMMON_HPP
#define TA_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ta/model/domain.hpp"
#include "ta/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ta {

// ---------------------------------------------------------------------------
// Constraint components
// ---------------------------------------------------------------------------
// The six constraints of this use case, one small component each on the
// engine's DecomposedObjective. Every solve scores on an assembly of them:
// the default one (addDefaultConstraints) or the caller's picks.
//
// Unit choice: with the sequence shape the calculator's unit is one list,
// i.e. one employee; members are that employee's task indices IN EXECUTION
// ORDER. Five of the six rules are per-employee sums over that ordered chain
// and therefore plain UnitConstraints. unassignedTasksCost counts the tasks
// in NO list at all, which belongs to no unit, so it runs as a
// GlobalConstraint (the school-timetabling UnassignedLessonsCost pattern).
//
// A component never reads the derived Task fields (employee, startTime):
// detail::TaskChains below re-derives the start/end chain from the unit's own
// member order, which is what makes each cost a function of (solution, unit,
// members) as the engine's contract requires; the data TaskChains builds at
// reset comes from the problem, not from the lists. The sequence path re-costs
// a touched list whole, so no delta contract is needed.
//
// Score levels: this use case scores four score levels (1 hard, 3 soft).
// The components score on the engine's three levels and the domain folds
// them into Score (domain.hpp, kMediumFold and toEngineScore):
//   hard[0] requiredSkillCost         Level::Hard,   weight 1
//   soft[0] unassignedTasksCost       Level::Medium, weight 1
//   soft[1] squaredMakespanCost       Level::Soft,   weight kMakespanUnit (10^7)
//   soft[2] {critical|major|minor}PriorityTaskEndTimeCost
//                                     Level::Soft,   weight 4 / 2 / 1
//   engine.hard = hard * kMissingSkillUnit + medium   (MediumFold::below_hard)
//   engine.soft = soft                                (= soft1 * 10^7 + soft2)
// Every weight is in units of its level; the 10^9 hard unit lives in the
// fold, not in requiredSkillCost's weight. soft[1] and soft[2] share the one
// soft level, so squaredMakespanCost's default weight 10^7 is what keeps
// soft[1] lexicographically above soft[2] (the Score adapter decodes that
// packing).
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/extending.md. The full recompute, ScoreCalculator, reads
// the same kDefaultWeight constants, so the default assembly scores bit-for-bit
// like ScoreCalculator::score.

using DecomposedCalculator = optimaru::DecomposedObjective<TaskAssigningSolution>;
using ConstraintAssembly = optimaru::ConstraintAssembly<TaskAssigningSolution>;
using TaUnitConstraint = optimaru::UnitConstraint<TaskAssigningSolution>;
using TaGlobalConstraint = optimaru::GlobalConstraint<TaskAssigningSolution>;

namespace detail {

// Walks one employee's task chain in execution order, calling
// `onTaskEnd(taskIndex, endTime)` for each task, and returns the employee's
// end time (0 for an empty list): the first task starts at its own
// minStartTime, every later one waits for the previous end. For a component
// of one's own that needs the times; the built-in ones read TaskChains.
template <typename F>
inline Minutes walkChain(const TaskAssigningSolution& solution, int employeeIndex,
                         const std::vector<int>& members, F&& onTaskEnd) {
    Minutes previousEnd = 0;
    bool first = true;
    for (int taskIndex : members) {
        const Task& task = solution.tasks[taskIndex];
        const Minutes startTime =
                first ? task.minStartTime : std::max(previousEnd, task.minStartTime);
        previousEnd = startTime + solution.taskDuration(task, employeeIndex);
        first = false;
        onTaskEnd(taskIndex, previousEnd);
    }
    return previousEnd;
}

// ---------------------------------------------------------------------------
// TaskChains -- one walk of an employee's chain for every component
// ---------------------------------------------------------------------------
// Five of the six components are sums along one employee's chain of tasks:
// the missing skills, the end times of each priority's tasks and the square
// of the last end. They share this context, which walks a chain once and
// hands each component its own term:
//   - cost() walks the members it is given, with the interned skill table;
//   - a move preview (the sequence shape's piecewise contract) walks the
//     candidate list's pieces once per preview and unit
//     (SharedConstraintContext::preview_pass), and answers every bound term
//     of the unit in that one call (preview_unit).
// The table (missing skills per employee and task type) is rebuilt once per
// calculator reset, on the first component's on_reset.
struct TaskChains final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "ta.task-chains.v1";

    enum Term : int {
        kMissingTerm,
        kCriticalTerm,
        kMajorTerm,
        kMinorTerm,
        kMakespanTerm,
        kTermCount
    };

    // The raw cost of every term on one chain.
    struct Chain {
        std::int64_t raw[kTermCount] = {};
    };

    static constexpr int termOf(Priority priority) {
        return priority == Priority::CRITICAL ? kCriticalTerm
               : priority == Priority::MAJOR  ? kMajorTerm
                                              : kMinorTerm;
    }

    const TaskAssigningSolution* boundSolution() const { return solution_; }

    void prepare(const TaskAssigningSolution& solution) {
        if (!claimReset()) return;
        solution_ = &solution;
        typeCount_ = static_cast<int>(solution.taskTypes.size());
        const int employeeCount = static_cast<int>(solution.employees.size());
        missing_.assign(static_cast<std::size_t>(employeeCount) * typeCount_, 0);
        for (int e = 0; e < employeeCount; ++e) {
            for (int t = 0; t < typeCount_; ++t) {
                missing_[static_cast<std::size_t>(e) * typeCount_ + t] =
                        solution.missingSkillCount(t, e);
            }
        }
        programs_.assign(static_cast<std::size_t>(employeeCount), Program{});
        for (Slot& slot : slots_) slot.pass = 0;
    }

    // Every term of `members` as the chain of `employee`.
    Chain walk(int employee, const std::vector<int>& members) const {
        Chain chain;
        Walker walker{this, employee, &chain};
        for (int task : members) walker.step(task);
        walker.close();
        return chain;
    }

    // Every term of the candidate list of `employee` given as pieces of the
    // current lists: walked on the first call of a preview, kept for the
    // other components that ask about the same employee in it.
    const Chain& candidate(int employee, const optimaru::ListPiece* pieces, int count) const {
        Slot* slot = &scratch_;
        if (preview_pass != 0) {
            for (Slot& kept : slots_) {
                if (kept.pass == preview_pass && kept.employee == employee) return kept.chain;
            }
            for (Slot& kept : slots_) {
                if (kept.pass != preview_pass) {
                    slot = &kept;
                    break;
                }
            }
            slot->pass = preview_pass;
            slot->employee = employee;
        }
        slot->chain = Chain{};
        Walker walker{this, employee, &slot->chain};
        for (int p = 0; p < count; ++p) {
            const optimaru::ListPiece& piece = pieces[p];
            if (piece.detached()) {
                walker.step(piece.begin);
                continue;
            }
            const std::vector<int>& tasks = solution_->employees[piece.list].tasks;
            if (piece.reversed) {
                for (int i = piece.end - 1; i >= piece.begin; --i) walker.step(tasks[i]);
            } else {
                for (int i = piece.begin; i < piece.end; ++i) walker.step(tasks[i]);
            }
        }
        walker.close();
        return slot->chain;
    }

    bool bind_preview_terms(int unit, const PreviewTerm* terms, int count) override {
        Program& program = programs_[static_cast<std::size_t>(unit)];
        program = Program{};
        if (count == 0) return false;  // nothing to answer for this unit
        int raws = 0;
        for (int i = 0; i < count; ++i) {
            const PreviewTerm& term = terms[i];
            // Another context's id, or one term bound twice: the components
            // answer themselves.
            if (term.term < 0 || term.term >= kTermCount || program.used[term.term]) {
                program = Program{};
                return false;
            }
            const int t = term.term;
            program.used[t] = true;
            program.use[t] = term.use;
            switch (term.use) {
                case TermUse::Hard:
                    program.hardWeight[t] = term.hard_weight;
                    program.limit[t] = term.limit;
                    break;
                case TermUse::Soft:
                    program.softWeight[t] = term.soft_weight;
                    break;
                case TermUse::Raw:
                    program.rawIndex[t] = raws++;
                    break;
            }
        }
        program.bound = true;
        return true;
    }

    bool preview_unit(int unit, const optimaru::ListPiece* pieces, int count,
                      UnitPreview& out) override {
        const Program& program = programs_[static_cast<std::size_t>(unit)];
        if (!program.bound) return false;
        const Chain& chain = candidate(unit, pieces, count);
        std::int64_t hard = 0;
        double soft = 0.0;
        for (int t = 0; t < kTermCount; ++t) {
            if (!program.used[t]) continue;
            const std::int64_t value = chain.raw[t];
            if (program.use[t] == TermUse::Raw) {
                out.raw[program.rawIndex[t]] = value;
            } else if (program.use[t] == TermUse::Hard) {
                // Beyond the limit the product leaves the exact range.
                if (value > program.limit[t] || value < -program.limit[t]) return false;
                hard += program.hardWeight[t] * value;
            } else {
                soft += program.softWeight[t] * static_cast<double>(value);
            }
        }
        out.hard = hard;
        out.soft_total = soft;
        return true;
    }

private:
    // One chain walk, with the times of walkChain().
    struct Walker {
        const TaskChains* context;
        int employee;
        Chain* chain;
        Minutes end = 0;
        bool first = true;

        void step(int taskIndex) {
            const TaskAssigningSolution& solution = *context->solution_;
            const Task& task = solution.tasks[taskIndex];
            const Minutes start = first ? task.minStartTime : std::max(end, task.minStartTime);
            first = false;
            end = start + solution.taskDuration(task, employee);
            chain->raw[kMissingTerm] +=
                    context->missing_[static_cast<std::size_t>(employee) * context->typeCount_ +
                                      task.taskType];
            chain->raw[termOf(task.priority)] += end;
        }
        void close() { chain->raw[kMakespanTerm] = end * end; }
    };

    struct Program {
        bool bound = false;
        bool used[kTermCount] = {};
        TermUse use[kTermCount] = {};
        std::int64_t hardWeight[kTermCount] = {};
        std::int64_t limit[kTermCount] = {};
        double softWeight[kTermCount] = {};
        int rawIndex[kTermCount] = {-1, -1, -1, -1, -1};
    };
    struct Slot {
        std::uint64_t pass = 0;
        int employee = -1;
        Chain chain;
    };

    const TaskAssigningSolution* solution_ = nullptr;
    int typeCount_ = 0;
    std::vector<int> missing_;  // per (employee, task type)
    std::vector<Program> programs_;
    // A preview prices at most two lists; a third, or a call outside a
    // preview, is walked into the scratch slot and kept no longer.
    mutable Slot slots_[2];
    mutable Slot scratch_;
};

// A component whose raw cost is one term of an employee's chain
// (TaskChains): its cost() and its preview answer are that term.
struct ChainTermConstraint : TaUnitConstraint {
    ChainTermConstraint(std::string constraint_name, double weight, optimaru::Level level,
                        TaskChains::Term term)
        : TaUnitConstraint(std::move(constraint_name), weight, level), term_(term) {}

    const char* shared_context_key() const override { return TaskChains::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaskChains>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        chains_ = &optimaru::shared_context_as<TaskChains>(context);
    }
    void on_reset(const TaskAssigningSolution& solution) override { chains_->prepare(solution); }

    // Reads the solution bound at reset, which the engine always passes; what
    // it reads from it (tasks, employees, the skill table) does not change
    // between resets.
    double cost(const TaskAssigningSolution& solution, int unit,
                const std::vector<int>& members) const override {
        assert(chains_ != nullptr && &solution == chains_->boundSolution());
        (void)solution;
        return static_cast<double>(chains_->walk(unit, members).raw[term_]);
    }

    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const TaskAssigningSolution& /*solution*/, int unit,
                        const optimaru::ListPiece* pieces, int count, double& out) const override {
        out = static_cast<double>(chains_->candidate(unit, pieces, count).raw[term_]);
        return true;
    }
    int preview_term() const override { return term_; }

private:
    TaskChains::Term term_;
    TaskChains* chains_ = nullptr;
};

}  // namespace detail

// ---------------------------------------------------------------------------
// Priority end-time family
// ---------------------------------------------------------------------------
// Shared base of the three soft[2] rules (critical x 4 / major x 2 / minor
// x 1): the end times of one priority's tasks along the employee's chain.
// The x 4 / x 2 / x 1 factors are the components' kDefaultWeight, so
// re-pricing one priority is a weight override like any other. Raw cost per
// employee = the summed end times (minutes) of its tasks of that priority;
// 0 = no task of that priority on the list.
struct PriorityTaskEndTimeCostBase : detail::ChainTermConstraint {
    PriorityTaskEndTimeCostBase(std::string constraint_name, double weight, optimaru::Level level,
                                Priority priority)
        : ChainTermConstraint(
                  std::move(constraint_name), weight, level,
                  static_cast<detail::TaskChains::Term>(detail::TaskChains::termOf(priority))) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_COMMON_HPP
