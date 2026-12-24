// Reads back what it was given: the unit says which entry of the data, the members where in it.
// The entries are EVERY_TYPE in tests/modeling/test_cost_library.py.
#include <stdexcept>

struct ValueAt {
    optimaru::Members place;

    double operator()(double number) const { return number; }
    template <typename T>
    double operator()(const optimaru::Array<T>& numbers) const {
        return numbers[place[0]];
    }
    template <template <typename> class Rows, typename T>
    double operator()(const Rows<T>& rows) const {  // Table and Rows
        return rows[place[0]][place[1]];
    }
};

// Every number of an entry, in its order.
struct All {
    std::vector<double> operator()(double number) const { return {number}; }
    template <typename T>
    std::vector<double> operator()(const optimaru::Array<T>& numbers) const {
        return {numbers.begin(), numbers.end()};
    }
    template <template <typename> class Rows, typename T>
    std::vector<double> operator()(const Rows<T>& rows) const {
        std::vector<double> all;
        for (int row = 0; row < rows.size(); ++row) {
            for (T number : rows[row]) all.push_back(number);
        }
        return all;
    }
};

// 0: how many numbers or rows, 1 and up: the columns of a table, or the sizes of the rows.
struct Extent {
    int which;

    double operator()(double) const { return 1; }
    template <typename T>
    double operator()(const optimaru::Array<T>& numbers) const {
        return numbers.empty() ? 0 : numbers.size();
    }
    template <typename T>
    double operator()(const optimaru::Table<T>& table) const {
        return which == 0 ? table.size() : table.cols();
    }
    template <typename T>
    double operator()(const optimaru::Rows<T>& rows) const {
        return which == 0 ? rows.size() : rows[which - 1].size();
    }
};

template <typename Read>
static auto entry_of(const Data& data, int entry, const Read& read) {
    switch (entry) {
        case 0:
            return read(data.flag);
        case 1:
            return read(data.whole);
        case 2:
            return read(data.real);
        case 3:
            return read(data.flags);
        case 4:
            return read(data.wholes);
        case 5:
            return read(data.reals);
        case 6:
            return read(data.stretch);
        case 7:
            return read(data.codes);
        case 8:
            return read(data.backwards);
        case 9:
            return read(data.nothing);
        case 10:
            return read(data.flag_table);
        case 11:
            return read(data.whole_table);
        case 12:
            return read(data.real_table);
        case 13:
            return read(data.code_table);
        case 14:
            return read(data.empty_table);
        case 15:
            return read(data.flag_rows);
        case 16:
            return read(data.whole_rows);
        case 17:
            return read(data.real_rows);
    }
    throw std::invalid_argument("no such entry");
}

OPTIMARU_COST(value_at, entry, place, data) { return entry_of(data, entry, ValueAt{place}); }

OPTIMARU_COST(number, entry, place, data) { return entry_of(data, entry, All{}).at(place[0]); }

OPTIMARU_COST(extent, entry, which, data) { return entry_of(data, entry, Extent{which[0]}); }

OPTIMARU_COST(first, unit, members, data) { return members.front(); }

OPTIMARU_COST(last, unit, members, data) { return members.back(); }

// Every way to have no cost.
OPTIMARU_COST(fails, how, members, data) {
    if (how == 0) throw std::runtime_error("no road to visit " + std::to_string(members[0]));
    if (how == 1) throw 7;
    if (how == 2) return std::sqrt(-1.0);
    if (how == 3) throw std::runtime_error(std::string(1000, 'x'));
    return how;
}

extern "C" OPTIMARU_COST_EXPORT int size_of_data() { return sizeof(Data); }
