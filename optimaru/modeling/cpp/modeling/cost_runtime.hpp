// What a cost function that optimaru.modeling compiled from Python stands on
// (optimaru/modeling/_compiler/): Python's arithmetic, sums, lists and dicts, on numbers.
//
//   - An int is an Int (64 bits), a float a double, a bool a bool. Any other
//     Python object is an Int: its number among the objects that can be there.
//   - Every function here answers bit for bit what CPython does.
//   - Where Python would raise, and where an int would leave 64 bits, they call
//     ask_python(): the compiled function answers NaN and the engine asks the
//     Python function itself, which raises, or answers.
//
// Standard library only, and little of it: a solve waits for this to compile.
#ifndef MODELING_COST_RUNTIME_HPP
#define MODELING_COST_RUNTIME_HPP

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <type_traits>
#include <utility>

namespace modeling::compiled {

using Int = std::int64_t;

struct AskPython {};
[[noreturn, gnu::noinline, gnu::cold]] inline void ask_python() { throw AskPython{}; }
template <typename T>
[[noreturn]] T ask() {
    ask_python();
}

// What a function reads of the caller's data: numbers, and tables of them.
union Slot {
    Int integer;
    double real;
    const void* table;
};

// A number of a table in which some places have a mark: Python raised there.
inline Int cell(std::int32_t a) {
    if (a == INT32_MIN) ask_python();
    return a;
}
inline Int cell(Int a) {
    if (a == INT64_MIN) ask_python();
    return a;
}
inline double cell(double a) {
    if (std::isnan(a)) ask_python();
    return a;
}
inline bool cell(unsigned char a) {
    if (a > 1) ask_python();
    return a != 0;
}
// None or an int, kept as 0 or the int + 1.
inline Int some(Int a) {
    if (a == 0) ask_python();
    return a - 1;
}

// ---------------------------------------------------------------------------
// Numbers
// ---------------------------------------------------------------------------

inline Int add(Int a, Int b) {
    Int out;
    if (__builtin_add_overflow(a, b, &out)) ask_python();
    return out;
}
inline Int subtract(Int a, Int b) {
    Int out;
    if (__builtin_sub_overflow(a, b, &out)) ask_python();
    return out;
}
inline Int multiply(Int a, Int b) {
    Int out;
    if (__builtin_mul_overflow(a, b, &out)) ask_python();
    return out;
}

// An int where a float is needed and Python would have kept the int: the same
// number, so nothing past 2^53.
inline double exact(Int a) {
    constexpr Int limit = Int{1} << 53;
    if (a > limit || a < -limit) ask_python();
    return static_cast<double>(a);
}

inline double divide(double a, double b) {
    if (b == 0.0) ask_python();
    return a / b;
}

inline Int floor_divide(Int a, Int b) {
    if (b == 0 || (b == -1 && a == INT64_MIN)) ask_python();
    const Int quotient = a / b;
    return a % b != 0 && (a < 0) != (b < 0) ? quotient - 1 : quotient;
}
inline Int modulo(Int a, Int b) {
    if (b == 0) ask_python();
    if (b == -1) return 0;
    const Int rest = a % b;
    return rest != 0 && (rest < 0) != (b < 0) ? rest + b : rest;
}

inline double modulo(double a, double b) {
    if (b == 0.0) ask_python();
    const double rest = std::fmod(a, b);
    if (rest == 0.0) return std::copysign(0.0, b);
    return (b < 0.0) != (rest < 0.0) ? rest + b : rest;
}
inline double floor_divide(double a, double b) {
    if (b == 0.0) ask_python();
    const double rest = std::fmod(a, b);
    double quotient = (a - rest) / b;
    if (rest != 0.0 && (b < 0.0) != (rest < 0.0)) quotient -= 1.0;
    if (quotient == 0.0) return std::copysign(0.0, a / b);
    const double whole = std::floor(quotient);
    return quotient - whole > 0.5 ? whole + 1.0 : whole;
}

inline Int magnitude(Int a) { return a < 0 ? subtract(0, a) : a; }

inline Int power(Int base, Int exponent) {
    if (exponent < 0) ask_python();  // a float in Python
    Int out = 1;
    while (true) {
        if (exponent & 1) out = multiply(out, base);
        exponent >>= 1;
        if (exponent == 0) return out;
        base = multiply(base, base);
    }
}

// What a function of the C library answered, checked as Python does: a NaN that
// is not from a NaN, and an infinity from finite numbers, are errors there.
inline double checked(double out, double a, double b = 0.0) {
    if (std::isnan(out) ? !std::isnan(a) && !std::isnan(b)
                        : std::isinf(out) && std::isfinite(a) && std::isfinite(b)) {
        ask_python();
    }
    return out;
}
inline double power(double base, double exponent) {
    return checked(std::pow(base, exponent), base, exponent);
}
inline bool is_close(double a, double b, double relative, double absolute) {
    if (relative < 0.0 || absolute < 0.0) ask_python();
    if (a == b) return true;
    if (std::isinf(a) || std::isinf(b)) return false;
    const double apart = std::fabs(b - a);
    return apart <= std::fabs(relative * b) || apart <= std::fabs(relative * a) ||
           apart <= absolute;
}

// max(a, b) and min(a, b): the first of two that are equal.
template <typename T>
T larger(T a, T b) {
    return b > a ? b : a;
}
template <typename T>
T smaller(T a, T b) {
    return b < a ? b : a;
}

inline Int truncate(double a) {
    if (!(a > -9.2e18 && a < 9.2e18)) ask_python();
    return static_cast<Int>(a);
}
inline Int round_to_int(double a) {
    double out = std::round(a);
    if (std::fabs(a - out) == 0.5) out = 2.0 * std::round(a / 2.0);  // a tie goes to the even one
    return truncate(out);
}
// round(a, digits): rounded in decimal, so by way of the digits.
inline double round_to_digits(double a, int digits) {
    if (!std::isfinite(a)) return a;
    char text[400];
    std::snprintf(text, sizeof text, "%.*f", digits, a);
    return std::strtod(text, nullptr);
}

// math.hypot and math.dist of `count` differences (vector_norm of CPython's
// mathmodule.c): scaled, squared without loss, and one step of correction.
inline double norm(double* values, int count) {
    double largest = 0.0;
    for (int i = 0; i < count; ++i) {
        values[i] = std::fabs(values[i]);
        if (!std::isfinite(values[i])) ask_python();
        if (values[i] > largest) largest = values[i];
    }
    if (largest == 0.0 || count <= 1) return largest;
    int exponent;
    std::frexp(largest, &exponent);
    if (exponent < -1023) ask_python();  // subnormal
    const double scale = std::ldexp(1.0, -exponent);
    double sum = 1.0, low = 0.0, lost = 0.0;
    const auto square = [&](double a, double b) {
        const double product = a * b;
        low += std::fma(a, b, -product);
        const double next = sum + product;
        lost += (sum - next) + product;
        sum = next;
    };
    for (int i = 0; i < count; ++i) square(values[i] * scale, values[i] * scale);
    const double root = std::sqrt(sum - 1.0 + (low + lost));
    square(-root, root);
    return (root + (sum - 1.0 + (low + lost)) / (2.0 * root)) / scale;
}

// ---------------------------------------------------------------------------
// None or a number
// ---------------------------------------------------------------------------

template <typename T>
struct Maybe {
    T value{};
    bool some = false;

    T get() const {
        if (!some) ask_python();
        return value;
    }
};

// ---------------------------------------------------------------------------
// Tuples
// ---------------------------------------------------------------------------

template <typename... Items>
struct Tuple {};
template <typename First, typename... Rest>
struct Tuple<First, Rest...> {
    First first;
    Tuple<Rest...> rest;
};

template <int N, typename... Items>
const auto& get(const Tuple<Items...>& tuple) {
    if constexpr (N == 0) {
        return tuple.first;
    } else {
        return get<N - 1>(tuple.rest);
    }
}

// Python's order, for sorted(), max() and min(). A NaN has no place in it.
inline bool less(Int a, Int b) { return a < b; }
inline bool less(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) ask_python();
    return a < b;
}
inline bool less(Tuple<>, Tuple<>) { return false; }
template <typename First, typename... Rest>
bool less(const Tuple<First, Rest...>& a, const Tuple<First, Rest...>& b) {
    if (less(a.first, b.first)) return true;
    return !less(b.first, a.first) && less(a.rest, b.rest);
}

// ---------------------------------------------------------------------------
// Lists
// ---------------------------------------------------------------------------

// The place of index i among n elements: from the end when it is negative.
inline Int place(Int i, Int n) {
    if (i < 0) i += n;
    if (static_cast<std::uint64_t>(i) >= static_cast<std::uint64_t>(n)) ask_python();
    return i;
}
// A bound of a slice of n elements.
inline Int bound(Int i, Int n) {
    if (i < 0) i += n;
    return i < 0 ? 0 : i > n ? n : i;
}
// The same for a slice that goes backwards.
inline Int bound_down(Int i, Int n) {
    if (i < 0) i += n;
    return i < 0 ? -1 : i >= n ? n - 1 : i;
}
// The place of i in a table that begins at `low`.
inline Int inside(Int i, Int low, Int size) {
    if (i < low || i - low >= size) ask_python();
    return i - low;
}
// The size of a dict that is gone through: Python raises when it has changed.
inline Int unchanged(Int size, Int before) {
    if (size != before) ask_python();
    return size;
}
// How many ints a range has.
inline Int steps(Int start, Int stop, Int step) {
    if (step == 0) ask_python();
    if (step > 0) return stop > start ? (stop - start - 1) / step + 1 : 0;
    return start > stop ? (start - stop - 1) / -step + 1 : 0;
}

inline bool in_range(Int a, Int start, Int stop, Int step) {
    if (step > 0 ? a < start || a >= stop : a > start || a <= stop) return false;
    return step == 1 || modulo(a - start, step) == 0;
}

// The compiler knows that a place it reads is there. Its tests check that.
#ifdef OPTIMARU_CHECK_PLACES
inline int wrong_places = 0;
inline Int known(Int i, Int size) {
    if (i >= 0 && i < size) return i;
    ++wrong_places;
    ask_python();
}
#else
inline Int known(Int i, Int) { return i; }
#endif

// Elements that somebody else keeps.
template <typename T>
struct View {
    const T* items = nullptr;
    Int count = 0;

    const T* data() const { return items; }
    Int size() const { return count; }
    const T& operator[](Int i) const { return items[known(i, count)]; }
};

// A list of the function's own. Short ones need no allocation.
template <typename T>
class List {
public:
    List() = default;
    List(const List& other) { append(other.data_, other.size_); }
    List(List&& other) noexcept { take(other); }
    template <typename From>
    explicit List(const View<From>& from) {
        append(from.items, from.count);
    }
    ~List() { release(); }
    List& operator=(const List& other) {
        if (this != &other) {
            clear();
            append(other.data_, other.size_);
        }
        return *this;
    }
    List& operator=(List&& other) noexcept {
        if (this != &other) {
            release();
            take(other);
        }
        return *this;
    }

    const T* data() const { return data_; }
    T* data() { return data_; }
    Int size() const { return size_; }
    const T& operator[](Int i) const { return data_[known(i, size_)]; }
    T& operator[](Int i) { return data_[known(i, size_)]; }

    void reserve(Int capacity) {
        if (capacity <= capacity_) return;
        T* const larger =
                static_cast<T*>(std::malloc(static_cast<std::size_t>(capacity) * sizeof(T)));
        if (larger == nullptr) throw std::bad_alloc();
        for (Int i = 0; i < size_; ++i) {
            new (larger + i) T(std::move(data_[i]));
            data_[i].~T();
        }
        if (data_ != own()) std::free(data_);
        data_ = larger;
        capacity_ = capacity;
    }
    void push(T item) {
        if (size_ == capacity_) reserve(capacity_ * 2);
        new (data_ + size_) T(std::move(item));
        ++size_;
    }
    template <typename From>
    void append(const From* from, Int count) {
        reserve(size_ + count);
        for (Int i = 0; i < count; ++i) new (data_ + size_ + i) T(static_cast<T>(from[i]));
        size_ += count;
    }
    // So many more, each a zero.
    void fill(Int count) {
        reserve(size_ + count);
        for (Int i = 0; i < count; ++i) new (data_ + size_ + i) T();
        size_ += count;
    }
    void insert(Int at, T item) {
        push(std::move(item));
        for (Int i = size_ - 1; i > at; --i) std::swap(data_[i], data_[i - 1]);
    }
    T take_out(Int at) {
        T out = std::move(data_[at]);
        for (Int i = at; i + 1 < size_; ++i) data_[i] = std::move(data_[i + 1]);
        data_[--size_].~T();
        return out;
    }
    void clear() {
        for (Int i = 0; i < size_; ++i) data_[i].~T();
        size_ = 0;
    }
    void reverse() {
        for (Int i = 0, j = size_ - 1; i < j; ++i, --j) std::swap(data_[i], data_[j]);
    }

private:
    static constexpr Int kOwn = 512 / sizeof(T) > 4 ? 512 / sizeof(T) : 4;

    T* own() { return reinterpret_cast<T*>(own_); }
    void release() {
        clear();
        if (data_ != own()) std::free(data_);
        data_ = own();
        capacity_ = kOwn;
    }
    // From an empty list without memory of its own to give back.
    void take(List& other) {
        if (other.data_ == other.own()) {
            append(other.data_, other.size_);
            return;
        }
        data_ = other.data_;
        size_ = other.size_;
        capacity_ = other.capacity_;
        other.data_ = other.own();
        other.size_ = 0;
        other.capacity_ = kOwn;
    }

    alignas(T) unsigned char own_[kOwn * sizeof(T)];
    T* data_ = own();
    Int size_ = 0;
    Int capacity_ = kOwn;
};

// Where `item` is among the elements, or -1.
template <typename T, typename Item>
Int find(const T* items, Int count, Item item) {
    for (Int i = 0; i < count; ++i) {
        if (items[i] == item) return i;
    }
    return -1;
}

// sorted(): `keys` has the key of each item. Stable, also when it is reversed.
template <bool kReverse, typename T, typename Key>
void sort(List<T>& items, List<Key>& keys) {
    const Int count = items.size();
    const auto before = [](const Key& a, const Key& b) {
        return kReverse ? less(b, a) : less(a, b);
    };
    constexpr Int kRun = 16;  // short runs by insertion, then merged
    for (Int start = 0; start < count; start += kRun) {
        const Int end = start + kRun < count ? start + kRun : count;
        for (Int i = start + 1; i < end; ++i) {
            T item = std::move(items.data()[i]);
            Key key = std::move(keys.data()[i]);
            Int at = i;
            for (; at > start && before(key, keys.data()[at - 1]); --at) {
                items.data()[at] = std::move(items.data()[at - 1]);
                keys.data()[at] = std::move(keys.data()[at - 1]);
            }
            items.data()[at] = std::move(item);
            keys.data()[at] = std::move(key);
        }
    }
    for (Int width = kRun; width < count; width *= 2) {
        List<T> merged;
        List<Key> merged_keys;
        merged.reserve(count);
        merged_keys.reserve(count);
        for (Int start = 0; start < count; start += 2 * width) {
            const Int middle = start + width < count ? start + width : count;
            const Int end = middle + width < count ? middle + width : count;
            Int left = start, right = middle;
            while (left < middle || right < end) {
                const bool from_right =
                        left == middle ||
                        (right < end && before(keys.data()[right], keys.data()[left]));
                const Int from = from_right ? right++ : left++;
                merged.push(std::move(items.data()[from]));
                merged_keys.push(std::move(keys.data()[from]));
            }
        }
        items = std::move(merged);
        keys = std::move(merged_keys);
    }
}

struct Nothing {};

// The same for items that are their own keys.
template <bool kReverse, typename T>
void sort(List<T>& items) {
    List<Nothing> beside;
    beside.reserve(items.size());
    for (Int i = 0; i < items.size(); ++i) beside.push(Nothing{});
    sort<kReverse>(beside, items);
}

// ---------------------------------------------------------------------------
// heapq: the same steps, so the same order in the list
// ---------------------------------------------------------------------------

template <typename T>
void sift_down(List<T>& heap, Int start, Int at) {
    T item = std::move(heap[at]);
    while (at > start && less(item, heap[(at - 1) / 2])) {
        heap[at] = std::move(heap[(at - 1) / 2]);
        at = (at - 1) / 2;
    }
    heap[at] = std::move(item);
}
template <typename T>
void sift_up(List<T>& heap, Int start) {
    T item = std::move(heap[start]);
    Int at = start;
    for (Int child = 2 * at + 1; child < heap.size(); child = 2 * at + 1) {
        if (child + 1 < heap.size() && !less(heap[child], heap[child + 1])) ++child;
        heap[at] = std::move(heap[child]);
        at = child;
    }
    heap[at] = std::move(item);
    sift_down(heap, start, at);
}
template <typename T>
void heapify(List<T>& heap) {
    for (Int i = heap.size() / 2 - 1; i >= 0; --i) sift_up(heap, i);
}
template <typename T>
void heappush(List<T>& heap, T item) {
    heap.push(std::move(item));
    sift_down(heap, 0, heap.size() - 1);
}
template <typename T>
T heapreplace(List<T>& heap, T item) {
    if (heap.size() == 0) ask_python();
    std::swap(heap[0], item);
    sift_up(heap, 0);
    return item;
}
template <typename T>
T heappop(List<T>& heap) {
    if (heap.size() == 0) ask_python();
    T last = heap.take_out(heap.size() - 1);
    return heap.size() == 0 ? last : heapreplace(heap, std::move(last));
}
template <typename T>
T heappushpop(List<T>& heap, T item) {
    return heap.size() != 0 && less(heap[0], item) ? heapreplace(heap, std::move(item)) : item;
}

// ---------------------------------------------------------------------------
// Dicts and sets
// ---------------------------------------------------------------------------

// What Python's hash() of an int is.
inline Int hash_of(Int a) {
    const Int hash = a % ((Int{1} << 61) - 1);
    return hash == -1 ? -2 : hash;
}

// A set as CPython keeps it (setobject.c), for a loop over it to have the same
// order. Every key comes with its hash.
class Set {
public:
    Set() { renew(kLeast); }

    Int size() const { return used_; }
    bool has(Int key, Int hash) const { return taken(table_[slot_of(key, hash)]); }
    void add(Int key, Int hash) {
        Int gone = -1;
        const Int slot = slot_of(key, hash, &gone);
        if (taken(table_[slot])) return;
        ++used_;
        if (gone >= 0) {  // the place of a key that was taken out
            table_[gone] = Entry{key, hash};
            return;
        }
        table_[slot] = Entry{key, hash};
        if (++filled_ * 5 >= (table_.size() - 1) * 3) resize(used_ > 50000 ? used_ * 2 : used_ * 4);
    }
    bool discard(Int key, Int hash) {
        Entry& entry = table_[slot_of(key, hash)];
        if (!taken(entry)) return false;
        entry = Entry{0, kGone};
        --used_;
        return true;
    }
    // .remove(key): a KeyError when it is not there.
    void remove(Int key, Int hash) {
        if (!discard(key, hash)) ask_python();
    }
    Int pop() {
        if (used_ == 0) ask_python();
        Int slot = finger_ & (table_.size() - 1);
        while (!taken(table_[slot])) slot = slot + 1 < table_.size() ? slot + 1 : 0;
        finger_ = slot + 1;
        --used_;
        return std::exchange(table_[slot], Entry{0, kGone}).key;
    }
    void clear() {
        renew(kLeast);
        used_ = filled_ = 0;
    }

    // A loop over the slots: the first after `slot` that has a key, or -1.
    Int next(Int slot) const {
        while (++slot < table_.size()) {
            if (taken(table_[slot])) return slot;
        }
        return -1;
    }
    // The same, of a set that had `before` keys when the loop began.
    Int next(Int slot, Int before) const {
        unchanged(used_, before);
        return next(slot);
    }
    Int key(Int slot) const { return table_[slot].key; }
    void rename(Int slot, Int key) { table_[slot].key = key; }

    // Room for the keys of a set that is added.
    void expect(Int more) {
        if ((filled_ + more) * 5 >= (table_.size() - 1) * 3) resize((used_ + more) * 2);
    }
    void update(const Set& other) {
        if (&other == this) return;
        expect(other.used_);
        const bool empty = filled_ == 0;
        if (empty) used_ = filled_ = other.used_;
        if (empty && table_.size() == other.table_.size() && other.filled_ == other.used_) {
            table_ = other.table_;
            return;
        }
        for (Int i = other.next(-1); i >= 0; i = other.next(i)) {
            const Entry& entry = other.table_[i];
            if (empty) {
                table_[slot_of(entry.key, entry.hash)] = entry;
            } else {
                add(entry.key, entry.hash);
            }
        }
    }
    // After keys were taken out one by one: without the places they left.
    void tidy() {
        if (filled_ - used_ > (table_.size() - 1) / 4)
            resize(used_ > 50000 ? used_ * 2 : used_ * 4);
    }

private:
    struct Entry {
        Int key = 0;
        Int hash = kFree;
    };
    static constexpr Int kLeast = 8, kFree = INT64_MIN, kGone = -1;  // no hash is -1

    static bool taken(const Entry& entry) { return entry.hash != kFree && entry.hash != kGone; }
    void renew(Int slots) {
        table_.clear();
        table_.reserve(slots);
        for (Int i = 0; i < slots; ++i) table_.push(Entry{});
    }
    // Where the key is, or the first free place on its way; `gone`: the last place on
    // the way there whose key was taken out, which is where Python puts a new one.
    Int slot_of(Int key, Int hash, Int* gone = nullptr) const {
        const auto mask = static_cast<std::uint64_t>(table_.size() - 1);
        auto perturb = static_cast<std::uint64_t>(hash);
        for (std::uint64_t at = perturb & mask;; at = (at * 5 + 1 + perturb) & mask) {
            const std::uint64_t last = at + 9 <= mask ? at + 9 : at;
            for (std::uint64_t i = at; i <= last; ++i) {
                const Entry& entry = table_[static_cast<Int>(i)];
                if (entry.hash == kFree || (entry.hash == hash && entry.key == key)) {
                    return static_cast<Int>(i);
                }
                if (gone != nullptr && entry.hash == kGone) *gone = static_cast<Int>(i);
            }
            perturb >>= 5;
        }
    }
    void resize(Int keys) {
        Int slots = kLeast;
        while (slots <= keys) slots *= 2;
        if (slots == kLeast && table_.size() == kLeast && filled_ == used_) return;
        const List<Entry> before = std::move(table_);
        renew(slots);
        filled_ = used_;
        for (Int i = 0; i < before.size(); ++i) {
            if (taken(before[i])) table_[slot_of(before[i].key, before[i].hash)] = before[i];
        }
    }

    List<Entry> table_;
    Int used_ = 0, filled_ = 0,
        finger_ = 0;  // `filled_` counts the places of keys that are gone, too
};

// A dict, in the order its keys came in. A few keys are looked through, more
// are hashed.
template <typename Value>
class Dict {
public:
    Int size() const { return keys_.size(); }
    Int key(Int at) const { return keys_[at]; }
    const Value& value(Int at) const { return values_[at]; }

    // Where the key is, or -1.
    Int find(Int key) const {
        if (hashed_.size() == 0) return compiled::find(keys_.data(), keys_.size(), key);
        const Int mask = hashed_.size() - 1;
        for (Int at = hash(key) & mask;; at = (at + 1) & mask) {
            const Int held = hashed_.data()[at];
            if (held < 0 || keys_.data()[held] == key) return held;
        }
    }
    bool has(Int key) const { return find(key) >= 0; }

    // dict[key]: a KeyError in Python when it is not there.
    const Value& at(Int key) const {
        const Int place = find(key);
        if (place < 0) ask_python();
        return values_.data()[place];
    }
    Value& at(Int key) {
        const Int place = find(key);
        if (place < 0) ask_python();
        return values_.data()[place];
    }
    // The key's value, which is added when it is not there.
    Value& operator[](Int key) {
        Int place = find(key);
        if (place < 0) {
            place = keys_.size();
            keys_.push(key);
            values_.push(Value{});
            if (hashed_.size() != 0 && 2 * keys_.size() <= hashed_.size()) {
                enter(place);
            } else if (keys_.size() > kFew) {
                rehash();
            }
        }
        return values_.data()[place];
    }
    // .remove(key): a KeyError when it is not there.
    void remove(Int key) {
        if (!has(key)) ask_python();
        erase(key);
    }
    void erase(Int key) {
        const Int place = find(key);
        if (place < 0) return;
        keys_.take_out(place);
        values_.take_out(place);
        if (hashed_.size() != 0) rehash();
    }
    void clear() {
        keys_.clear();
        values_.clear();
        hashed_.clear();
    }

private:
    static constexpr Int kFew = 8;

    static Int hash(Int key) {
        return static_cast<Int>((static_cast<std::uint64_t>(key) * 0x9E3779B97F4A7C15ull) >> 20);
    }
    void enter(Int place) {
        const Int mask = hashed_.size() - 1;
        Int at = hash(keys_.data()[place]) & mask;
        while (hashed_.data()[at] >= 0) at = (at + 1) & mask;
        hashed_.data()[at] = place;
    }
    void rehash() {
        Int slots = 32;
        while (slots < 4 * keys_.size()) slots *= 2;
        hashed_.clear();
        hashed_.reserve(slots);
        for (Int i = 0; i < slots; ++i) hashed_.push(-1);
        for (Int i = 0; i < keys_.size(); ++i) enter(i);
    }

    List<Int> keys_;
    List<Value> values_;
    List<Int> hashed_;  // places by hash, -1 = free; empty while the keys are few
};

// ---------------------------------------------------------------------------
// statistics: close to Python's, which computes with fractions
// ---------------------------------------------------------------------------

inline double mean(const List<double>& items) {
    double sum = 0.0;
    for (Int i = 0; i < items.size(); ++i) sum += items.data()[i];
    return divide(sum, static_cast<double>(items.size()));
}
inline double variance(const List<double>& items, Int taken) {
    if (items.size() <= taken) ask_python();
    const double middle = mean(items);
    double sum = 0.0, rest = 0.0;
    for (Int i = 0; i < items.size(); ++i) {
        const double apart = items.data()[i] - middle;
        sum += apart * apart;
        rest += apart;
    }
    const auto count = static_cast<double>(items.size());
    return (sum - rest * rest / count) / (count - static_cast<double>(taken));
}

// ---------------------------------------------------------------------------
// sum()
// ---------------------------------------------------------------------------

struct IntSum {
    Int total = 0;
    void add(Int a) { total = compiled::add(total, a); }
    Int value() const { return total; }
};

// Of floats, before Python 3.12, and of numpy's numbers.
struct PlainSum {
    double total = 0.0;
    void add(double a) { total += a; }
    double value() const { return total; }
};

// Of floats, since Python 3.12: what rounding lost is added at the end.
struct CompensatedSum {
    double total = 0.0;
    double lost = 0.0;
    void add(double a) {
        const double next = total + a;
        lost += std::fabs(total) >= std::fabs(a) ? (total - next) + a : (a - next) + total;
        total = next;
    }
    double value() const { return lost != 0.0 && std::isfinite(lost) ? total + lost : total; }
};

// math.fsum: the float next to the sum that the numbers really have. The parts have no digits in
// common and add up to it (Shewchuk's algorithm, by the steps of mathmodule.c).
struct ExactSum {
    List<double> parts;
    void add(double a) {
        Int kept = 0;
        for (Int i = 0; i < parts.size(); ++i) {
            double part = parts[i];
            if (std::fabs(a) < std::fabs(part)) std::swap(a, part);
            const double sum = a + part;
            const double lost = part - (sum - a);
            if (lost != 0.0) parts[kept++] = lost;
            a = sum;
        }
        if (!std::isfinite(a)) ask_python();
        while (parts.size() > kept) parts.take_out(parts.size() - 1);
        if (a != 0.0) parts.push(a);
    }
    double value() const {
        if (parts.size() == 0) return 0.0;
        Int left = parts.size() - 1;
        double sum = parts[left], lost = 0.0;
        while (left > 0 && lost == 0.0) {
            const double larger = sum, part = parts[--left];
            sum = larger + part;
            lost = part - (sum - larger);
        }
        // A half is rounded to even, unless what is left of the sum says which side it is on.
        if (left > 0 &&
            ((lost < 0.0 && parts[left - 1] < 0.0) || (lost > 0.0 && parts[left - 1] > 0.0))) {
            const double twice = lost * 2.0, other = sum + twice;
            if (twice == other - sum) sum = other;
        }
        return sum;
    }
};

// ---------------------------------------------------------------------------
// numpy's arrays
// ---------------------------------------------------------------------------

// An array of the function's own, one row after the other.
template <typename T, int kDims>
struct Array {
    List<T> items;
    Int sizes[kDims] = {};

    Array() = default;
    template <typename... Sizes>
    explicit Array(Int first, Sizes... others) : sizes{first, others...} {
        Int count = 1;
        for (Int size : sizes) count *= size;
        items.fill(count);
    }
    Int place(Int i) const { return known(i, sizes[0]); }
    Int place(Int i, Int j) const { return known(i, sizes[0]) * sizes[1] + known(j, sizes[1]); }
    Int place(Int i, Int j, Int k) const { return place(i, j) * sizes[2] + known(k, sizes[2]); }
    template <typename... Places>
    T& at(Places... places) {
        return items[place(places...)];
    }
    template <typename... Places>
    const T& at(Places... places) const {
        return items[place(places...)];
    }
};

// The size of two arrays that go together element by element. One of 1 goes with any other in
// numpy: Python is asked, which knows.
inline Int together(Int a, Int b) {
    if (a != b) ask_python();
    return a;
}

// .sum() of floats: in halves down to 128 numbers, and those in eight sums.
template <typename At>
double pairwise(const At& at, Int start, Int count) {
    if (count > 128) {
        const Int half = count / 2 / 8 * 8;
        return pairwise(at, start, half) + pairwise(at, start + half, count - half);
    }
    double sum = 0.0;
    Int i = 0;
    if (count >= 8) {
        double sums[8];
        for (; i < 8; ++i) sums[i] = at(start + i);
        for (; i < count / 8 * 8; ++i) sums[i % 8] += at(start + i);
        sum = ((sums[0] + sums[1]) + (sums[2] + sums[3])) +
              ((sums[4] + sums[5]) + (sums[6] + sums[7]));
    }
    for (; i < count; ++i) sum += at(start + i);
    return sum;
}

// np.maximum and np.minimum, for which NaN is more and less than anything.
inline double at_least(double a, double b) { return a >= b || a != a ? a : b; }
inline double at_most(double a, double b) { return a <= b || a != a ? a : b; }
inline Int at_least(Int a, Int b) { return a >= b ? a : b; }
inline Int at_most(Int a, Int b) { return a <= b ? a : b; }
inline double sign(double a) { return a > 0.0 ? 1.0 : a < 0.0 ? -1.0 : a; }
inline Int sign(Int a) { return a > 0 ? 1 : a < 0 ? -1 : 0; }

}  // namespace modeling::compiled

#endif  // MODELING_COST_RUNTIME_HPP
