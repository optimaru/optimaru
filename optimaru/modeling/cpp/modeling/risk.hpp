// How a cost evaluated once per scenario becomes one number: the risk measure.
//
// The costs are penalties (higher is worse), one total per scenario, every
// scenario equally likely:
//   Expected       the mean
//   Quantile(a)    the value at risk: the smallest total t with at least a
//                  share a of the scenarios at or below it (the lower
//                  a-quantile, sorted[ceil(a * S) - 1])
//   CVaR(a)        the conditional value at risk: the mean of the worst
//                  (1 - a) share of the scenarios, a scenario on the boundary
//                  counted in part (Rockafellar and Uryasev):
//                  VaR(a) + sum(max(0, t - VaR(a))) / ((1 - a) * S)
//   Worst          the largest
// CVaR(0) is the mean and CVaR(a) tends to the worst case as a tends to 1;
// the Python mirror (optimaru.modeling.risk_value) is the same formula.
#ifndef MODELING_RISK_HPP
#define MODELING_RISK_HPP

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace modeling {

struct Risk {
    enum class Kind { Expected, Quantile, CVaR, Worst };
    Kind kind = Kind::Expected;
    double alpha = 0.0;  // Quantile and CVaR: in [0, 1); unused otherwise
};

inline double risk_value(const Risk& risk, std::vector<double> totals) {
    if (totals.empty()) throw std::invalid_argument("a scenario constraint needs scenarios");
    const auto count = static_cast<double>(totals.size());
    switch (risk.kind) {
        case Risk::Kind::Expected: {
            double sum = 0.0;
            for (double t : totals) sum += t;
            return sum / count;
        }
        case Risk::Kind::Worst:
            return *std::max_element(totals.begin(), totals.end());
        case Risk::Kind::Quantile:
        case Risk::Kind::CVaR: {
            std::sort(totals.begin(), totals.end());
            // alpha * count in floating point can land just above a whole number
            // (0.07 * 100 = 7.000000000000001): such a rank is the whole number.
            const auto rank = static_cast<long>(std::ceil(risk.alpha * count - 1e-9)) - 1;
            const double var = totals[static_cast<std::size_t>(
                    std::clamp<long>(rank, 0, static_cast<long>(totals.size()) - 1))];
            if (risk.kind == Risk::Kind::Quantile) return var;
            double excess = 0.0;
            for (double t : totals) excess += std::max(0.0, t - var);
            return var + excess / ((1.0 - risk.alpha) * count);
        }
    }
    return 0.0;
}

}  // namespace modeling

#endif  // MODELING_RISK_HPP
