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
#include "optimaru/score/constraint/preview_slots.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ta {

// Bases of the six constraints. A unit is an employee, its members the task indices in the order
// they are done. Five constraints are sums along that chain, read from the shared TaskChains.
// unassignedTasksCost counts tasks in no unit, so it is a global.
//
// A component never reads Task::employee or Task::startTime: a cost has to depend on the members it
// is given, so TaskChains computes the times from them. A changed list is costed again as a whole.
//
// A weight is in units of its level: the 10^9 of a missing skill comes from kMediumFold. See
// domain.hpp for the four score levels.

using DecomposedCalculator = optimaru::DecomposedObjective<TaskAssigningSolution>;
using ConstraintAssembly = optimaru::ConstraintAssembly<TaskAssigningSolution>;
using TaUnitConstraint = optimaru::UnitConstraint<TaskAssigningSolution>;
using TaGlobalConstraint = optimaru::GlobalConstraint<TaskAssigningSolution>;

namespace detail {

// Calls `onTaskEnd(taskIndex, endTime)` for each task of one employee's list, in order, and returns
// the last end (0 for an empty list). For a component of your own that needs the times; the
// built-in ones read TaskChains.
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

// Walks an employee's chain once for all five components: missing skills, end times per priority,
// squared last end. A move preview walks the pieces of the candidate list once per employee and
// answers every term from that (preview_pass, preview_unit). The table of missing skills per
// employee and task type is built once per calculator reset.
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
        if (!claim_reset()) return;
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
        slots_.clear();
    }

    // Every term of `members` as the list of `employee`.
    Chain walk(int employee, const std::vector<int>& members) const {
        Chain chain;
        Walker walker{this, employee, &chain};
        for (int task : members) walker.step(task);
        walker.close();
        return chain;
    }

    // Every term of a candidate list, given as pieces of the current lists. Walked on the first
    // call of a preview and kept for the other components.
    const Chain& candidate(int employee, const optimaru::ListPiece* pieces, int count) const {
        const auto claim = slots_.claim(preview_pass, employee);
        Chain& chain = claim.value;
        if (!claim.fresh) return chain;
        chain = Chain{};
        Walker walker{this, employee, &chain};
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
        return chain;
    }

    bool bind_preview_terms(int unit, const PreviewTerm* terms, int count) override {
        Program& program = programs_[static_cast<std::size_t>(unit)];
        program = Program{};
        if (count == 0) return false;  // nothing to answer for this unit
        int raws = 0;
        for (int i = 0; i < count; ++i) {
            const PreviewTerm& term = terms[i];
            // Another context's id, or a term bound twice: the components answer themselves.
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
                // Beyond the limit the product is no longer exact.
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
    // One walk, with the times of walkChain().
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
    const TaskAssigningSolution* solution_ = nullptr;
    int typeCount_ = 0;
    std::vector<int> missing_;  // per (employee, task type)
    std::vector<Program> programs_;
    mutable optimaru::PreviewSlots<Chain> slots_;
};

// A component whose raw cost is one term of TaskChains.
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

    // Ignores `solution`: TaskChains reads the one bound at reset, which is what the engine passes.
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

// End times of one priority's tasks. Per employee: the sum in minutes. The factors 4 / 2 / 1 are
// the components' default weights.
struct PriorityTaskEndTimeCostBase : detail::ChainTermConstraint {
    PriorityTaskEndTimeCostBase(std::string constraint_name, double weight, optimaru::Level level,
                                Priority priority)
        : ChainTermConstraint(
                  std::move(constraint_name), weight, level,
                  static_cast<detail::TaskChains::Term>(detail::TaskChains::termOf(priority))) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_COMMON_HPP
