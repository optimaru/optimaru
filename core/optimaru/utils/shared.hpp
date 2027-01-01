// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_SHARED_HPP
#define OPTIMARU_UTILS_SHARED_HPP

#include <memory>
#include <utility>

namespace optimaru {

// A large fact of a solution, such as a distance matrix, which copies of the solution share. Every
// parallel start solves a copy, and none of them changes the facts. It reads like a T. edit() gives
// this one a T of its own first when others hold it too. It is for setting a solution up, not while
// copies of it are being solved.
template <typename T>
class Shared {
public:
    Shared() : value_(std::make_shared<T>()) {}
    Shared(T value) : value_(std::make_shared<T>(std::move(value))) {}

    const T& get() const { return *value_; }
    operator const T&() const& { return *value_; }
    operator const T&() const&& = delete;  // it would outlive this
    template <typename Key>
    decltype(auto) operator[](const Key& key) const {
        return get()[key];
    }
    // The shared object itself, for what outlives the solution.
    std::shared_ptr<const T> pointer() const { return value_; }

    T& edit() {
        if (value_.use_count() > 1) value_ = std::make_shared<T>(*value_);
        return *value_;
    }

private:
    std::shared_ptr<T> value_;  // never null
};

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_SHARED_HPP
