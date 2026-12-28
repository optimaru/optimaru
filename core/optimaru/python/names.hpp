// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_NAMES_HPP
#define OPTIMARU_PYTHON_NAMES_HPP

// The Python spelling of a constraint name, free of pybind11 so that the engine tests can check it.

#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace optimaru {
namespace python {

// Registry name -> snake_case:
//
//   facilityCapacityCost -> facility_capacity_cost
//
// Capitals in a row are split letter by letter ("HTTPTag" -> "h_t_t_p_tag"), so write acronyms like
// words in the C++ name ("httpTagCost").
inline std::string python_name(const std::string& constraint_name) {
    std::string out;
    for (const char c : constraint_name) {
        if (std::isupper(static_cast<unsigned char>(c))) {
            if (!out.empty() && out.back() != '_') out += '_';
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else {
            out += c;
        }
    }
    return out;
}

// The key of each constraint instance in `constraint_costs()`, from the Python names in objective
// order: the name itself, and "<name>#<k>" for the k-th instance (k >= 2). _constraint.py
// instance_keys and the CP-SAT references derive the same keys. A name holding '#' would be
// ambiguous and throws std::invalid_argument.
inline std::vector<std::string> instance_keys(const std::vector<std::string>& python_names) {
    std::map<std::string, int> seen;
    std::vector<std::string> keys;
    keys.reserve(python_names.size());
    for (const std::string& name : python_names) {
        if (name.find('#') != std::string::npos) {
            throw std::invalid_argument("constraint '" + name +
                                        "': a name must not contain '#', which constraint_costs() "
                                        "keys repeated picks with ('<name>#<k>')");
        }
        const int count = ++seen[name];
        keys.push_back(count == 1 ? name : name + "#" + std::to_string(count));
    }
    return keys;
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_NAMES_HPP
