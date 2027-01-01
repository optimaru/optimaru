// A build's own run settings (docs/build-extensions.md) go from a use case's Config to the engine's
// Settings: from one on SolverConfigBase and from food packaging's, which is on SharedConfig alone.
// Compiled with a pretend build's optimaru/ext/run.hpp (run_extension/) on the include path.

#include <cstdio>

#include "fp/solver.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solver_config.hpp"

namespace {

struct Shared : optimaru::SolverConfigBase<optimaru::Score> {};

template <typename Config>
bool carried() {
    Config config;
    config.extension.weight = 0.25;
    return optimaru::settings_from(config).run.extension.weight == 0.25;
}

}  // namespace

int main() {
    const bool shared = carried<Shared>();
    const bool own = carried<fp::Solver::Config>();
    std::printf("%s run settings reach the engine: SolverConfigBase %d, food packaging %d\n",
                shared && own ? "ok  " : "FAIL", shared, own);
    return shared && own ? 0 : 1;
}
