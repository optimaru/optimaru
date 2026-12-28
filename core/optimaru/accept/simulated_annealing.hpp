// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_ACCEPT_SIMULATED_ANNEALING_HPP
#define OPTIMARU_ACCEPT_SIMULATED_ANNEALING_HPP

#include <algorithm>
#include <cmath>
#include <random>

#include "optimaru/accept/acceptor.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Simulated annealing (Kirkpatrick et al.): keeps a worse candidate with probability exp(delta /
// temperature), per score level. The temperature falls linearly from `start_temperature` to 0 with
// `progress`.
class SimulatedAnnealing final : public Acceptor {
public:
    explicit SimulatedAnnealing(const Score& start_temperature)
        : start_temperature_(start_temperature) {}

    bool accepts(const Score& candidate, const Score& current, const Score&, const int*, int,
                 double progress, std::mt19937_64& rng) override {
        if (candidate >= current) return true;
        double probability = 1.0;
        double hard_delta = static_cast<double>(candidate.hard - current.hard);
        if (hard_delta < 0) {
            double temp = static_cast<double>(start_temperature_.hard) * (1.0 - progress);
            if (temp <= 0) return false;
            probability *= std::exp(hard_delta / temp);
        }
        double soft_delta = candidate.soft - current.soft;
        if (soft_delta < 0) {
            double temp = start_temperature_.soft * (1.0 - progress);
            if (temp <= 0) return false;
            probability *= std::exp(soft_delta / temp);
        }
        return random_unit(rng) < probability;
    }

private:
    Score start_temperature_;
};

// The starting temperature when only a fraction is given: hard 0, so that a hard-worse move is
// never taken, and soft that fraction of |soft_level|, at least 1. Pass a soft level without a
// medium level folded into it (unfolded_soft in score/levels.hpp), or the temperature accepts every
// move.
inline Score automatic_start_temperature(double soft_level, double fraction) {
    return {0, std::max(1.0, fraction * std::fabs(soft_level))};
}

}  // namespace optimaru

#endif  // OPTIMARU_ACCEPT_SIMULATED_ANNEALING_HPP
