// Costs of a routing model, each what the Python function of the same name in Routes
// (tests/modeling/test_cost_library.py) is. Two are called what a function of the C library is.
#include <numeric>

static double leg(const Data& data, int from, int to) { return data.rate * data.minutes[from][to]; }

OPTIMARU_COST(capacity, vehicle, visits, data) {
    double load = 0;
    for (int visit : visits) load += data.demand[visit];
    return std::max(0.0, load - data.capacity[vehicle]);
}

OPTIMARU_COST(travel, vehicle, visits, data) {
    if (visits.empty()) return 0;
    double total = leg(data, data.depot, visits.front()) + leg(data, visits.back(), data.depot);
    for (int i = 1; i < visits.size(); ++i) total += leg(data, visits[i - 1], visits[i]);
    return total;
}

OPTIMARU_COST(lateness, vehicle, visits, data) {
    double clock = 0, late = 0;
    int here = data.depot;
    for (int visit : visits) {
        const auto window = data.windows[visit];
        clock = std::max(clock + data.minutes[here][visit], double(window[0]));
        if (clock > window[1]) late += (clock - window[1]) * (data.urgent[visit] ? 10 : 1);
        here = visit;
    }
    return late;
}

OPTIMARU_COST(missing_skills, vehicle, visits, data) {
    int missing = 0;
    for (int visit : visits) {
        for (long long skill : data.needs[visit]) missing += !data.skills[vehicle][skill];
    }
    return missing;
}

OPTIMARU_COST(round, vehicle, visits, data) {
    std::vector<long long> loads;
    for (int visit : visits) loads.push_back(data.demand[visit]);
    std::sort(loads.begin(), loads.end());
    loads.erase(std::unique(loads.begin(), loads.end()), loads.end());
    return round(std::accumulate(loads.begin(), loads.end(), 0LL) / 4.0 + 0.1);
}

OPTIMARU_SCENARIO_COST(time, vehicle, visits, scenario, data) {
    double total = scenario;
    for (int visit : visits) total += data.delay[scenario][visit];
    return total;
}
