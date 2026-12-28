// A build's own run settings (docs/build-extensions.md) go from a use case's Config to the engine's
// Settings: from one on SolverConfigBase and from food packaging's, which declares them itself.
// Compiled with a pretend build's optimaru/ext/run.hpp (run_extension/) on the include path.

#include <chrono>
#include <cstdio>

#include "fp/solver.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solver_config.hpp"

namespace {

struct Shared : optimaru::SolverConfigBase<optimaru::Score> {};
struct Without {
    std::chrono::milliseconds time_limit{0};
};

static_assert(optimaru::detail::HasRunExtension<Shared>::value);
static_assert(optimaru::detail::HasRunExtension<fp::Solver::Config>::value);
static_assert(!optimaru::detail::HasRunExtension<Without>::value);

template <typename Config>
bool carried() {
    Config config;
    config.extension.weight = 0.25;
    return optimaru::settings_from(config).run.extension.weight == 0.25 &&
           optimaru::detail::run_extension_of(config).weight == 0.25;
}

}  // namespace

int main() {
    const bool shared = carried<Shared>();
    const bool own = carried<fp::Solver::Config>();
    const bool none = optimaru::detail::run_extension_of(Without{}).weight == 0.0;
    std::printf(
            "%s run settings reach the engine: SolverConfigBase %d, food packaging %d, none %d\n",
            shared && own && none ? "ok  " : "FAIL", shared, own, none);
    return shared && own && none ? 0 : 1;
}
