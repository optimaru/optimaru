// Tests of optimaru::Shared: copies hold one object until one of them edits it.
#include <cstdio>
#include <memory>
#include <vector>

#include "optimaru/testing/check.hpp"
#include "optimaru/utils/shared.hpp"

using optimaru::Shared;
using optimaru::testing::check;
using optimaru::testing::failures;

int main() {
    check(Shared<std::vector<int>>().get().empty(), "the default is an empty object");

    Shared<std::vector<int>> first(std::vector<int>{1, 2, 3});
    const int* alone = first.get().data();
    first.edit()[0] = 4;
    check(first.get().data() == alone, "the only holder edits in place");

    std::shared_ptr<const std::vector<int>> kept;
    {
        Shared<std::vector<int>> second = first;
        check(&second.get() == &first.get(), "a copy shares the object");
        second.edit()[0] = 5;
        check(first.get()[0] == 4 && second.get()[0] == 5, "an edit changes one holder only");
        kept = second.pointer();
    }
    check((*kept)[0] == 5, "a pointer keeps the object alive");

    if (failures == 0) std::printf("All shared tests PASSED.\n");
    return failures == 0 ? 0 : 1;
}
