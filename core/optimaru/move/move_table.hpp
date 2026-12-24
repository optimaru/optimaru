// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_MOVE_TABLE_HPP
#define OPTIMARU_MOVE_MOVE_TABLE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/score.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// A built-in strategy and its share of all steps (StrategySettings::*_weight).
template <typename Solution>
struct StrategyShare {
    double weight;
    MoveOperator<Solution>* op;
};

// The built-in strategies of a solve with a weight above 0, in the order
// they were added (move/strategies/strategies.hpp fills it).
template <typename Solution>
class StrategyShares {
public:
    // A backstop for check_move_table, which refuses the same settings by
    // their Python names before a solve touches the problem: an infinite
    // weight, or weights whose sum is not finite, would take every entry
    // after them with them in one draw.
    void add(double weight, MoveOperator<Solution>* op) {
        if (!std::isfinite(weight)) {
            throw std::invalid_argument(std::string("the weight of the built-in strategy ") +
                                        op->name() + " must be a finite number");
        }
        if (!std::isfinite(total_ + weight)) {
            throw std::invalid_argument("the strategy weights must add up to a finite number");
        }
        if (weight <= 0.0) return;
        shares_.push_back({weight, op});
        total_ += weight;
    }

    std::size_t size() const { return shares_.size(); }
    double total() const { return total_; }
    const std::vector<StrategyShare<Solution>>& all() const { return shares_; }

private:
    std::vector<StrategyShare<Solution>> shares_;
    double total_ = 0.0;
};

// A move of the use case (Solver::add_move_operator) and its weight within
// the use-case share, or one of a move library (move/custom/move_library.hpp)
// and its weight within the libraries' share.
template <typename Solution>
struct UseCaseMove {
    MoveOperator<Solution>* op;
    double weight;
    bool library = false;
};

// ---------------------------------------------------------------------------
// MoveTable
// ---------------------------------------------------------------------------
// What one step moves with: ONE draw over one table in which every single
// move is an entry of its own, none of them inside a bundle:
//
//   each small move          change, swap (assignment); relocate, swap,
//                            2-opt, Or-opt, 2-opt*, CROSS-exchange (sequence);
//   each built-in strategy   descent, the ejection chain, ...;
//   each move of the use case;
//   each move of the caller's move libraries.
//
// An entry's share of all steps comes from the settings:
//
//   a strategy               its weight (StrategySettings::*_weight). Weights
//                            that add up to 1 or more take every step, in
//                            proportion, and leave none for the others;
//   a move of the use case   of the steps the strategies leave,
//                            CustomMoveSettings::share is divided between the
//                            small moves together (a part of 1) and the use
//                            case's moves (each its weight, 1 unless
//                            Solver::add_move_operator is given another): a
//                            move with weight w gets share * w / (1 + the sum
//                            of the weights);
//   a small move             its MoveMix weight's part of the steps left;
//   a library's move         its weight's part of CustomMoveSettings::library_share,
//                            which is taken off every other entry in
//                            proportion.
//
// In a later stage of late acceptance the use-case share is scaled by
// AcceptanceSettings::later_stage_custom_move_share, so the table holds two
// rows of shares; the libraries' share is the same in both. An entry with
// share 0 in both is not in the table.
//
// With MoveSelectionSettings::adaptation above 1 the table also learns: an
// entry's share is its configured one times a factor in [1/adaptation,
// adaptation], what the entry gains per unit of work (Editor::work) over the
// mean of all entries, on a discounted window. The work is a count, not a
// time, so a seed still gives the same run. The scaled shares are brought
// back to a sum of 1. While nothing gains every factor
// is 1 and the configured shares hold. (MoveSelectionSettings has what was
// measured.)
template <typename Solution>
class MoveTable {
public:
    struct Entry {
        const char* name = "";
        MoveOperator<Solution>* op = nullptr;  // nullptr: a small move, by its kind
        bool use_case = false;                 // a move of the use case or of a library: when it
                                               // finds nothing, a small move takes the step
        bool library = false;                  // a move of a library
        int kind = -1;                         // small move: MoveMixSampler's kind
        double share[2] = {0.0, 0.0};          // first stage, later stages
        double gain = 0.0;                     // discounted (adaptation only)
        double work = 0.0;                     // discounted (adaptation only)
    };

    // `small_moves`: the small moves of the solution's shape and their MoveMix
    // weights, in the order of their kinds (MoveMixSampler::kinds).
    MoveTable(const Settings& settings, const StrategyShares<Solution>& strategies,
              const std::vector<UseCaseMove<Solution>>& use_case_moves,
              const std::vector<std::pair<const char*, double>>& small_moves)
        : adaptation_(settings.move_selection.adaptation) {
        const double strategy_total = strategies.total();
        const double scale = strategy_total > 1.0 ? 1.0 / strategy_total : 1.0;
        const double rest = std::max(0.0, 1.0 - strategy_total);

        double parts = 1.0;  // the small moves' part of the use-case share
        double library_parts = 0.0;
        for (const auto& move : use_case_moves) {
            (move.library ? library_parts : parts) += std::max(0.0, move.weight);
        }
        if (!std::isfinite(parts) || !std::isfinite(library_parts)) {  // every share would be 0
            throw std::invalid_argument(
                    "the weights of the custom moves must add up to a finite number");
        }
        double library_share = library_parts > 0.0 ? settings.custom_moves.library_share : 0.0;
        library_share = library_share > 0.0 ? std::min(library_share, 1.0) : 0.0;  // NaN too: none
        // What every other entry keeps of its share: all of it, to the bit,
        // without a library. At a library share of 1 none of them is drawn; the
        // small move that takes a step from a move that found nothing still is,
        // since it does not come from the table.
        const double kept = 1.0 - library_share;
        double small_part[2] = {rest, rest};
        std::vector<double> use_case_share[2];  // 0 for a library's move
        for (int stage = 0; stage < 2; ++stage) {
            double share = use_case_moves.empty() ? 0.0 : settings.custom_moves.share;
            if (stage == 1) share *= settings.acceptance.later_stage_custom_move_share;
            share = share > 0.0 ? std::min(share, 1.0) : 0.0;  // NaN too: no share
            for (const auto& move : use_case_moves) {
                const double weight = move.library ? 0.0 : std::max(0.0, move.weight);
                use_case_share[stage].push_back(rest * share * weight / parts);
                small_part[stage] -= use_case_share[stage].back();
            }
        }

        double small_total = 0.0;
        for (const auto& [name, weight] : small_moves) small_total += std::max(0.0, weight);
        int kind = 0;
        for (const auto& [name, weight] : small_moves) {
            Entry e;
            e.name = name;
            e.kind = kind++;
            // No weight at all: the first kind, which is the sampler's own fallback.
            const double part = small_total > 0.0 ? std::max(0.0, weight) / small_total
                                                  : (e.kind == 0 ? 1.0 : 0.0);
            e.share[0] = small_part[0] * part;
            e.share[1] = small_part[1] * part;
            add(e, kept);
        }
        for (const auto& s : strategies.all()) {
            Entry e;
            e.name = s.op->name();
            e.op = s.op;
            e.share[0] = e.share[1] = s.weight * scale;
            add(e, kept);
        }
        for (std::size_t i = 0; i < use_case_moves.size(); ++i) {
            Entry e;
            e.name = use_case_moves[i].op->name();
            e.op = use_case_moves[i].op;
            e.use_case = true;
            e.library = use_case_moves[i].library;
            if (!e.library) {
                e.share[0] = use_case_share[0][i];
                e.share[1] = use_case_share[1][i];
            } else if (library_share > 0.0) {
                e.share[0] = e.share[1] = std::max(0.0, use_case_moves[i].weight) / library_parts;
            }
            add(e, e.library ? library_share : kept);
        }
        probability_.assign(entries_.size(), 0.0);
        rebuild(0);
    }

    const std::vector<Entry>& entries() const { return entries_; }
    // Whether the table learns (MoveSelectionSettings::adaptation above 1):
    // the solver then tells it what every step earned (learn).
    bool adaptive() const { return adaptation_ > 1.0; }

    // One draw: the index of the step's entry (entries()). A table with one
    // entry draws no random number.
    std::size_t draw(std::mt19937_64& rng, bool later_stage) {
        const int stage = later_stage ? 1 : 0;
        const bool window = adaptive() && (++tick_ & kPeriodMask) == 0;
        if (window) {
            for (Entry& e : entries_) {
                e.gain *= kDiscount;
                e.work *= kDiscount;
            }
        }
        if (window || stage != stage_) rebuild(stage);
        if (drawable_ <= 1) return only_;
        double u = random_unit(rng);
        std::size_t last = only_;  // the last drawable entry
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (probability_[i] <= 0.0) continue;
            if (u < probability_[i]) return i;
            u -= probability_[i];
            last = i;
        }
        return last;  // rounding left u past the last entry
    }

    // What the step of entry `index` earned, for a table that learns: `work`
    // is what it spent (the difference of Editor::work), the scores are the
    // best and the current solution's before and after it. A new best counts
    // in full (a hard improvement as 1, a soft one by its relative size), an
    // improvement of the current solution alone a quarter of that.
    void learn(std::size_t index, std::uint64_t work, const Score& best_before,
               const Score& best_after, const Score& current_before, const Score& current_after) {
        Entry& e = entries_[index];
        // At least one: a move that found nothing to do still took the step.
        e.work += static_cast<double>(std::max<std::uint64_t>(1, work));
        if (best_after > best_before) {
            e.gain += best_after.hard > best_before.hard
                              ? 1.0
                              : relative(best_before.soft, best_after.soft);
        } else if (current_after > current_before) {
            e.gain += 0.25 * (current_after.hard > current_before.hard
                                      ? 1.0
                                      : relative(current_before.soft, current_after.soft));
        }
    }

    // The share of entry `index` in the draw as it stands (for tests and traces).
    double probability(std::size_t index) const { return probability_[index]; }

private:
    // The window of a table that learns: every 256 draws gain and work are
    // discounted and the shares worked out again, so what an entry earned
    // about a quarter of a million draws ago has faded to a third.
    static constexpr std::uint64_t kPeriodMask = 255;
    static constexpr double kDiscount = 0.999;
    // An entry is measured against the mean as if it had also done this part
    // of all the work at the mean rate, so one lucky step does not move it.
    static constexpr double kPrior = 0.02;

    static double relative(double from, double to) {
        return std::min(1.0, (to - from) / std::max(std::fabs(from), 1e-9));
    }

    void add(Entry entry, double scale) {
        entry.share[0] *= scale;
        entry.share[1] *= scale;
        if (entry.share[0] > 0.0 || entry.share[1] > 0.0) entries_.push_back(entry);
    }

    void rebuild(int stage) {
        stage_ = stage;
        double total_gain = 0.0, total_work = 0.0;
        for (const Entry& e : entries_) {
            total_gain += e.gain;
            total_work += e.work;
        }
        const double mean = total_work > 0.0 ? total_gain / total_work : 0.0;
        const double prior = kPrior * total_work;
        double sum = 0.0;
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const Entry& e = entries_[i];
            double factor = 1.0;
            if (adaptive() && mean > 0.0) {
                factor = (e.gain + mean * prior) / ((e.work + prior) * mean);
                factor = std::clamp(factor, 1.0 / adaptation_, adaptation_);
            }
            probability_[i] = e.share[stage] * factor;
            sum += probability_[i];
        }
        drawable_ = 0;
        only_ = 0;
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            probability_[i] = sum > 0.0 ? probability_[i] / sum : 0.0;
            if (probability_[i] > 0.0) {
                ++drawable_;
                only_ = i;
            }
        }
    }

    double adaptation_;
    std::vector<Entry> entries_;
    std::vector<double> probability_;
    int stage_ = 0;
    std::uint64_t tick_ = 0;
    std::size_t drawable_ = 0;
    std::size_t only_ = 0;
};

// Refuses move-table settings a draw cannot use, by their Python names
// (move_selection.adaptation is the engine's alone): a
// strategy weight, a small move's weight, the use-case share or its
// later-stage factor, the libraries' share that is not a finite number, or
// weights whose sum is not. Every strategy
// weight is checked whatever the solution's shape, also the sequence-only
// ones an assignment solve does not register. Solver::solve and
// solve_multistart call it before anything is touched.
inline void check_move_table(const Settings& settings) {
    const StrategySettings& st = settings.strategies;
    const std::pair<const char*, double> weights[] = {
            {"strategies.route_elimination_weight", st.route_elimination_weight},
            {"strategies.ejection_chain_weight", st.ejection_chain_weight},
            {"strategies.iterated_local_search_weight", st.iterated_local_search_weight},
            {"strategies.descent_weight", st.descent_weight},
            {"strategies.ruin_recreate_weight", st.ruin_recreate_weight},
    };
    double total = 0.0;
    for (const auto& [name, weight] : weights) {
        if (!std::isfinite(weight)) {
            throw std::invalid_argument(std::string(name) + " must be a finite number");
        }
        if (weight > 0.0) total += weight;
    }
    if (!std::isfinite(total)) {
        throw std::invalid_argument(
                "the strategies.*_weight settings must add up to a finite number");
    }
    if (!std::isfinite(settings.custom_moves.share)) {
        throw std::invalid_argument("custom_moves.share must be a finite number");
    }
    if (!std::isfinite(settings.custom_moves.library_share)) {
        throw std::invalid_argument("custom_moves.library_share must be a finite number");
    }
    if (!std::isfinite(settings.acceptance.later_stage_custom_move_share)) {
        throw std::invalid_argument(
                "acceptance.later_stage_custom_move_share must be a finite number");
    }
    if (!(settings.acceptance.closing_descent >= 0.0 &&
          settings.acceptance.closing_descent <= 1.0)) {
        throw std::invalid_argument("acceptance.closing_descent must be from 0 to 1");
    }
    // A small move's weight that is not finite would leave no small move a
    // share (inf / inf), and with them possibly the whole table.
    const MoveMix& mix = settings.moves;
    const std::pair<const char*, double> small[] = {
            {"moves.change_weight", mix.change_weight},
            {"moves.swap_weight", mix.swap_weight},
            {"moves.relocate_weight", mix.relocate_weight},
            {"moves.list_swap_weight", mix.list_swap_weight},
            {"moves.two_opt_weight", mix.two_opt_weight},
            {"moves.or_opt_weight", mix.or_opt_weight},
            {"moves.tail_swap_weight", mix.tail_swap_weight},
            {"moves.inter_exchange_weight", mix.cross_exchange_weight},
    };
    double small_total = 0.0;
    for (const auto& [name, weight] : small) {
        if (!std::isfinite(weight)) {
            throw std::invalid_argument(std::string(name) + " must be a finite number");
        }
        if (weight > 0.0) small_total += weight;
    }
    if (!std::isfinite(small_total)) {
        throw std::invalid_argument("the moves.*_weight settings must add up to a finite number");
    }
    if (!std::isfinite(settings.move_selection.adaptation)) {
        throw std::invalid_argument("move_selection.adaptation must be a finite number");
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_MOVE_TABLE_HPP
