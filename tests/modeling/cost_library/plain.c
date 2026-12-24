// Costs without anything of optimaru: C functions, as any language can export them, one of each
// form that the engine calls. They read the struct that optimaru/modeling/_cost_library.py
// documents.
#include <math.h>
#include <stddef.h>

struct data {
    double limit;
    struct {
        const long long* data;
        long long size;
    } weights;
    struct {
        const double* data;
        long long rows, cols;
    } road;
    struct {
        const long long* data;
        const long long* starts;
        long long rows;
    } groups;
};

// The weights over the limit, plus the size of the unit's group.
double heavy(int unit, const int* members, int count, int scenario, const void* given) {
    const struct data* data = given;
    double load = scenario;
    for (int i = 0; i < count; ++i) {
        if (members[i] < 0 || members[i] >= data->weights.size) return NAN;
        load += data->weights.data[members[i]];
    }
    return fmax(0, load - data->limit) +
           (data->groups.starts[unit + 1] - data->groups.starts[unit]);
}

// The size of the longest list, or how many entities have no value.
double balance(const int* members, const int* starts, int count, int scenario, const void* given) {
    int most = 0;
    for (int i = 0; i < count; ++i) {
        if (starts == NULL) {
            most += members[i] < 0;
        } else if (starts[i + 1] - starts[i] > most) {
            most = starts[i + 1] - starts[i];
        }
    }
    return most;
}

double metres(int a, int b, const void* given) {
    const struct data* data = given;
    return data->road.data[a * data->road.cols + b];
}

#ifdef LAYOUT
const char* optimaru_costs_layout(void) { return LAYOUT; }
#endif
