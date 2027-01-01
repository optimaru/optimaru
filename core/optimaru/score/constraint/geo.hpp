// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_SCORE_CONSTRAINT_GEO_HPP
#define OPTIMARU_SCORE_CONSTRAINT_GEO_HPP

// Distances on the globe in meters, for places with a `latitude` and a `longitude` in degrees.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace optimaru {

namespace detail {

constexpr double kEarthRadius = 6371000.0;
constexpr double kPi = 3.14159265358979323846;

struct EnclosingPoint {
    double x;
    double y;
};

struct EnclosingCircle {
    EnclosingPoint center{};
    double radius = -1.0;
};

inline double squared_distance(const EnclosingPoint& a, const EnclosingPoint& b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return dx * dx + dy * dy;
}

inline bool circle_contains(const EnclosingCircle& circle, const EnclosingPoint& point) {
    return circle.radius >= 0.0 &&
           squared_distance(circle.center, point) <= circle.radius * circle.radius * (1.0 + 1e-12);
}

inline EnclosingCircle diameter_circle(const EnclosingPoint& a, const EnclosingPoint& b) {
    const EnclosingPoint center{(a.x + b.x) / 2.0, (a.y + b.y) / 2.0};
    return {center, std::sqrt(squared_distance(center, a))};
}

inline EnclosingCircle circumcircle(const EnclosingPoint& a, const EnclosingPoint& b,
                                    const EnclosingPoint& c) {
    const double d = 2.0 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
    if (std::abs(d) < 1e-12) return {};
    const double aa = a.x * a.x + a.y * a.y;
    const double bb = b.x * b.x + b.y * b.y;
    const double cc = c.x * c.x + c.y * c.y;
    const EnclosingPoint center{(aa * (b.y - c.y) + bb * (c.y - a.y) + cc * (a.y - b.y)) / d,
                                (aa * (c.x - b.x) + bb * (a.x - c.x) + cc * (b.x - a.x)) / d};
    return {center, std::sqrt(squared_distance(center, a))};
}

}  // namespace detail

// The great-circle distance.
template <typename Place>
double haversine_meters(const Place& a, const Place& b) {
    using detail::kPi;
    const double lat1 = a.latitude * kPi / 180.0;
    const double lat2 = b.latitude * kPi / 180.0;
    const double dlat = lat2 - lat1;
    const double dlon = (b.longitude - a.longitude) * kPi / 180.0;
    const double h = std::sin(dlat / 2.0) * std::sin(dlat / 2.0) +
                     std::cos(lat1) * std::cos(lat2) * std::sin(dlon / 2.0) * std::sin(dlon / 2.0);
    return 2.0 * detail::kEarthRadius * std::asin(std::sqrt(std::min(1.0, h)));
}

// The radius of the smallest circle around `places`, on an equirectangular projection around their
// mean latitude. 0 for no places.
template <typename Place>
double smallest_enclosing_radius(const std::vector<Place>& places) {
    if (places.empty()) return 0.0;
    using detail::kPi;
    double mean_latitude = 0.0;
    for (const Place& place : places) mean_latitude += place.latitude;
    mean_latitude = mean_latitude / places.size() * kPi / 180.0;
    std::vector<detail::EnclosingPoint> points;
    points.reserve(places.size());
    for (const Place& place : places) {
        points.push_back(
                {detail::kEarthRadius * place.longitude * kPi / 180.0 * std::cos(mean_latitude),
                 detail::kEarthRadius * place.latitude * kPi / 180.0});
    }

    // The incremental algorithm without shuffling, so the result is deterministic. O(n^3) at worst,
    // on routes of at most a few hundred stops.
    detail::EnclosingCircle circle{points.front(), 0.0};
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (detail::circle_contains(circle, points[i])) continue;
        circle = {points[i], 0.0};
        for (std::size_t j = 0; j < i; ++j) {
            if (detail::circle_contains(circle, points[j])) continue;
            circle = detail::diameter_circle(points[i], points[j]);
            for (std::size_t k = 0; k < j; ++k) {
                if (detail::circle_contains(circle, points[k])) continue;
                const detail::EnclosingCircle candidate =
                        detail::circumcircle(points[i], points[j], points[k]);
                if (candidate.radius >= 0.0) circle = candidate;
            }
        }
    }
    return std::max(0.0, circle.radius);
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_GEO_HPP
