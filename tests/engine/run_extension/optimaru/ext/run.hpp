// The run settings of a pretend build (docs/build-extensions.md, "A build's own run settings and search
// hooks"), on the include path of run_extension_test only.
#ifndef OPTIMARU_EXT_RUN_HPP
#define OPTIMARU_EXT_RUN_HPP

namespace optimaru::ext {

struct RunExtension {
    double weight = 0.0;
};

struct StartGroup {
    StartGroup(const RunExtension&, int) {}
    void enter(RunExtension&, int) {}
    void leave(int) {}
};

}  // namespace optimaru::ext

#endif  // OPTIMARU_EXT_RUN_HPP
