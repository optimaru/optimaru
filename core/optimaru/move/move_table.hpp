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

// The built-in strategies with a weight above 0, in the order they were added
// (move/strategies/strategies.hpp).
template <typename Solution>
class StrategyShares {
public:
    // A backstop for check_move_table: an infinite weight or sum would swallow every entry after
    // it.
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

// A move of the use case and its weight within the use-case share, or one of a move library and its
// weight within the libraries' share.
template <typename Solution>
struct UseCaseMove {
    MoveOperator<Solution>* op;
    double weight;
    bool library = false;
};

// Which move a step makes: one draw over one table in which every small move, every built-in
// strategy, every move of the use case and every library's move is an entry.
//
// An entry's share of all steps:
//
//   a strategy               its weight (StrategySettings::*_weight). At a sum of 1 or more the
//                            strategies take every step, in proportion
//   a move of the use case   share * w / (1 + the sum of these weights) of the steps the strategies
//                            leave (CustomMoveSettings::share; w is its weight)
//   a small move             its MoveMix weight's part of the steps left
//   a library's move         its weight's part of CustomMoveSettings::library_share, which is taken
//                            off every other entry in proportion
//
// An entry with share 0 is not in the table. With MoveSelectionSettings::adaptation above 1 the
// shares also follow what each entry gains per unit of work, over a discounted window.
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
        double share = 0.0;                    // of all steps, before adaptation
        double gain = 0.0;                     // discounted (adaptation only)
        double work = 0.0;                     // discounted (adaptation only)
    };

    // `small_moves`: the small moves of this shape and their weights (MoveMixSampler::kinds).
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
        // What every other entry keeps of its share: all of it, to the bit, without a library.
        const double kept = 1.0 - library_share;
        double small_part = rest;
        std::vector<double> use_case_share;  // 0 for a library's move
        double share = settings.custom_moves.share;
        share = share > 0.0 ? std::min(share, 1.0) : 0.0;  // NaN too: no share
        for (const auto& move : use_case_moves) {
            const double weight = move.library ? 0.0 : std::max(0.0, move.weight);
            use_case_share.push_back(rest * share * weight / parts);
            small_part -= use_case_share.back();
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
            e.share = small_part * part;
            add(e, kept);
        }
        for (const auto& s : strategies.all()) {
            Entry e;
            e.name = s.op->name();
            e.op = s.op;
            e.share = s.weight * scale;
            add(e, kept);
        }
        for (std::size_t i = 0; i < use_case_moves.size(); ++i) {
            Entry e;
            e.name = use_case_moves[i].op->name();
            e.op = use_case_moves[i].op;
            e.use_case = true;
            e.library = use_case_moves[i].library;
            if (!e.library) {
                e.share = use_case_share[i];
            } else if (library_share > 0.0) {
                e.share = std::max(0.0, use_case_moves[i].weight) / library_parts;
            }
            add(e, e.library ? library_share : kept);
        }
        probability_.assign(entries_.size(), 0.0);
        rebuild();
    }

    const std::vector<Entry>& entries() const { return entries_; }
    // Whether the table learns; the solver then reports what every step earned (learn).
    bool adaptive() const { return adaptation_ > 1.0; }

    // The index of the step's entry. A table with one entry draws no random number.
    std::size_t draw(std::mt19937_64& rng) {
        if (adaptive() && (++tick_ & kPeriodMask) == 0) {
            for (Entry& e : entries_) {
                e.gain *= kDiscount;
                e.work *= kDiscount;
            }
            rebuild();
        }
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

    // What the step of entry `index` earned. `work` is what it spent (the difference of
    // Editor::work); the scores are the best and the current one before and after it. A new best
    // counts in full (a hard improvement as 1, a soft one by its relative size), an improvement of
    // the current solution alone a quarter of that.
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
    // Every 256 draws gain and work are discounted and the shares worked out again. What an entry
    // earned about a quarter of a million draws ago has faded to a third.
    static constexpr std::uint64_t kPeriodMask = 255;
    static constexpr double kDiscount = 0.999;
    // Every entry is measured as if it had also done this part of all the work at the mean rate, so
    // that one lucky step does not move it.
    static constexpr double kPrior = 0.02;

    static double relative(double from, double to) {
        return std::min(1.0, (to - from) / std::max(std::fabs(from), 1e-9));
    }

    void add(Entry entry, double scale) {
        entry.share *= scale;
        if (entry.share > 0.0) entries_.push_back(entry);
    }

    void rebuild() {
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
            probability_[i] = e.share * factor;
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
    std::uint64_t tick_ = 0;
    std::size_t drawable_ = 0;
    std::size_t only_ = 0;
};

// Refuses weights and shares that are not finite, or whose sum is not, by their Python names.
// Strategy weights are checked for both shapes. Called before anything is touched.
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
    if (!(settings.acceptance.closing_descent >= 0.0 &&
          settings.acceptance.closing_descent <= 1.0)) {
        throw std::invalid_argument("acceptance.closing_descent must be from 0 to 1");
    }
    // Not finite would leave no small move a share (inf / inf).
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
