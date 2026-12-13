#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lens {
constexpr std::size_t MaxEvents = 20000;
constexpr std::size_t MaxLevels = 512;
struct Object {
    double x = 0, y = 0, width = 0, height = 0;
    int type = 7, id = 0;
    bool trigger = false;
};
struct Profile {
    std::string key, name;
    std::uint32_t objects = 0, hazards = 0, orbs = 0, portals = 0, triggers = 0;
    double length = 0, spacing = 0, demand = 0;
    bool platformer = false;
};
struct Edge {
    double time = 0; // simulation seconds from level start, not wall clock
    bool down = false;
    int player = 0, mode = 0;
};
struct Entry {
    Profile profile;
    std::vector<Edge> reference;
    double duration = 0;
};
struct Stats {
    int matched = 0, missed = 0, extra = 0, within = 0;
    double absoluteMs = 0, signedMs = 0;
    double accuracy() const;
};
struct Timing {
    Stats clicks, releases;
};
struct Match { std::size_t index; double similarity; };
std::string fingerprint(std::string const& encodedLevel);
Profile scan(std::vector<Object> const&, std::string key, std::string name, bool platformer);
Timing compare(std::vector<Edge> const& reference, std::vector<Edge> const& attempt,
               double until, double toleranceMs);
std::vector<Match> nearest(Entry const&, std::vector<Entry> const&, std::size_t limit = 5);
double cadence(std::vector<Edge> const&);
}
