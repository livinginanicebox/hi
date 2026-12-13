#include "Analysis.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace lens {
namespace {
double quantile(std::vector<double> v, double q) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[static_cast<std::size_t>((v.size() - 1) * q)];
}
bool orb(int t) {
    return t == 11 || t == 12 || t == 13 || t == 29 || t == 32 || t == 35 ||
        t == 36 || t == 37 || t == 38 || t == 43 || t == 46;
}
bool portal(int t) {
    return (t >= 3 && t <= 6) || (t >= 14 && t <= 19) || t == 23 || t == 24 ||
        t == 26 || t == 27 || t == 28 || t == 33 || t == 41 || t == 42;
}
}
double Stats::accuracy() const {
    auto total = matched + missed + extra;
    return total ? 100.0 * within / total : 0;
}
std::string fingerprint(std::string const& s) {
    std::uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << h;
    return out.str();
}
Profile scan(std::vector<Object> const& objects, std::string key, std::string name, bool platformer) {
    Profile p;
    p.key = std::move(key); p.name = std::move(name); p.platformer = platformer;
    std::vector<double> xs;
    double minX = 0, maxX = 0;
    for (auto const& o : objects) {
        if (!std::isfinite(o.x) || !std::isfinite(o.y) || !std::isfinite(o.width)) continue;
        ++p.objects;
        if (o.trigger) ++p.triggers;
        bool hazard = o.type == 2 || o.type == 47;
        if (hazard) { ++p.hazards; xs.push_back(o.x); }
        if (orb(o.type)) ++p.orbs;
        if (portal(o.type)) ++p.portals;
        // Decorations / distant trigger nodes must not inflate playable length.
        if (hazard || orb(o.type) || portal(o.type) || o.type == 0 || o.type == 25) {
            minX = std::min(minX, o.x);
            maxX = std::max(maxX, o.x + std::abs(o.width) / 2);
        }
    }
    p.length = std::max(0.0, maxX - minX);
    std::sort(xs.begin(), xs.end());
    std::vector<double> gaps;
    for (std::size_t i = 1; i < xs.size(); ++i)
        if (xs[i] - xs[i - 1] > 1) gaps.push_back(xs[i] - xs[i - 1]);
    p.spacing = quantile(gaps, .1);
    double units = std::max(1.0, p.length / 1000);
    double density = p.hazards / units;
    // A structural demand INDEX, never a demon rating or a physics-derived timing window.
    p.demand = p.hazards == 0 && p.orbs == 0 ? 0 : std::clamp(
        14 * std::log1p(density) + 7 * std::log1p(p.orbs / units) +
        5 * std::log1p(p.portals / units) + (p.spacing > 0 ? 12 / (1 + p.spacing / 30) : 0), 0.0, 100.0);
    return p;
}
Timing compare(std::vector<Edge> const& reference, std::vector<Edge> const& attempt,
               double until, double toleranceMs) {
    Timing result;
    const double tolerance = std::clamp(toleranceMs, 5.0, 150.0) / 1000;
    // Independent, chronological one-to-one alignment for every player/mode/edge type.
    // Beyond the catchment (>=150ms), count a missing + extra edge, not a false match.
    const double catchment = std::max(.150, tolerance * 2);
    for (int player = 0; player < 2; ++player) for (int mode = 0; mode < 8; ++mode)
    for (bool down : {false, true}) {
        std::vector<double> r, a;
        for (auto const& e : reference)
            if (e.player == player && e.mode == mode && e.down == down && e.time <= until)
                r.push_back(e.time);
        for (auto const& e : attempt)
            if (e.player == player && e.mode == mode && e.down == down && e.time <= until)
                a.push_back(e.time);
        std::sort(r.begin(), r.end()); std::sort(a.begin(), a.end());
        auto& stats = down ? result.clicks : result.releases;
        std::size_t i = 0, j = 0;
        while (i < r.size() && j < a.size()) {
            double d = a[j] - r[i];
            if (d < -catchment) { ++stats.extra; ++j; }
            else if (d > catchment) { ++stats.missed; ++i; }
            else if (j + 1 < a.size() && std::abs(a[j + 1] - r[i]) < std::abs(d)) {
                ++stats.extra; ++j;
            } else if (i + 1 < r.size() && std::abs(a[j] - r[i + 1]) < std::abs(d)) {
                ++stats.missed; ++i;
            } else {
                ++stats.matched;
                stats.within += std::abs(d) <= tolerance + 1e-9;
                stats.absoluteMs += std::abs(d) * 1000;
                stats.signedMs += d * 1000;
                ++i; ++j;
            }
        }
        stats.missed += static_cast<int>(r.size() - i);
        stats.extra += static_cast<int>(a.size() - j);
    }
    return result;
}
double cadence(std::vector<Edge> const& edges) {
    std::vector<double> intervals;
    for (int player = 0; player < 2; ++player) {
        double last = -1;
        for (auto const& e : edges) if (e.player == player) {
            if (last >= 0 && e.time - last > .001) intervals.push_back((e.time - last) * 1000);
            last = e.time;
        }
    }
    return quantile(intervals, .1);
}
std::vector<Match> nearest(Entry const& current, std::vector<Entry> const& entries, std::size_t limit) {
    auto features = [](Profile const& p) {
        double units = std::max(1.0, p.length / 1000);
        return std::array<double, 6>{std::log1p(p.hazards / units), std::log1p(p.spacing / 30),
            std::log1p(p.orbs / units), std::log1p(p.portals / units),
            std::log1p(p.length / 1000), p.demand / 25};
    };
    auto a = features(current.profile);
    double ca = cadence(current.reference);
    std::vector<Match> matches;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        auto const& e = entries[i];
        if (e.profile.key == current.profile.key || e.profile.platformer != current.profile.platformer ||
            e.profile.objects == 0) continue;
        auto b = features(e.profile);
        double distance = 0;
        for (std::size_t k = 0; k < a.size(); ++k) distance += (a[k] - b[k]) * (a[k] - b[k]);
        double cb = cadence(e.reference);
        if (ca > 0 && cb > 0) distance += 2 * std::pow(std::log(ca / cb), 2);
        matches.push_back({i, 100 * std::exp(-std::sqrt(distance / 6))});
    }
    std::stable_sort(matches.begin(), matches.end(), [](auto a, auto b) { return a.similarity > b.similarity; });
    if (matches.size() > limit) matches.resize(limit);
    return matches;
}
}
