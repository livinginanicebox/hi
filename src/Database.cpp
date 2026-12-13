#include "Database.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace lens {
namespace {
constexpr std::size_t MaxTotalEvents = 200000;
bool valid(double v) { return std::isfinite(v) && v >= 0 && v <= 1e9; }
}
Entry* Database::find(std::string const& key) {
    for (auto& e : entries) if (e.profile.key == key) return &e;
    return nullptr;
}
void Database::upsert(Entry e) {
    if (auto old = find(e.profile.key)) {
        if (e.reference.empty()) { e.reference = std::move(old->reference); e.duration = old->duration; }
        entries.erase(std::remove_if(entries.begin(), entries.end(), [&](auto const& x) {
            return x.profile.key == e.profile.key;
        }), entries.end());
    }
    if (e.reference.size() > MaxEvents) { e.reference.clear(); e.duration = 0; }
    entries.push_back(std::move(e));
    std::size_t total = 0;
    for (auto const& row : entries) total += row.reference.size();
    while (entries.size() > MaxLevels || total > MaxTotalEvents) {
        total -= entries.front().reference.size(); entries.erase(entries.begin());
    }
}
bool Database::load(std::filesystem::path const& file) {
    std::error_code ec;
    auto size = std::filesystem::file_size(file, ec);
    if (ec || size > 16 * 1024 * 1024) return false;
    std::ifstream in(file);
    std::string magic; int version = 0; std::size_t count = 0, total = 0;
    if (!(in >> magic >> version >> count) || magic != "PRECISION_LENS" || version != 1 || count > MaxLevels) return false;
    Database parsed;
    for (std::size_t i = 0; i < count; ++i) {
        Entry e; auto& p = e.profile; std::size_t n = 0;
        if (!(in >> std::quoted(p.key) >> std::quoted(p.name) >> p.objects >> p.hazards >> p.orbs >>
            p.portals >> p.triggers >> p.length >> p.spacing >> p.demand >> p.platformer >> e.duration >> n)) return false;
        if (p.key.size() > 128 || p.name.size() > 256 || !valid(p.length) || !valid(p.spacing) ||
            !valid(p.demand) || p.demand > 100 || !valid(e.duration) || n > MaxEvents ||
            total + n > MaxTotalEvents || parsed.find(p.key)) return false;
        total += n;
        double last = -1;
        for (std::size_t j = 0; j < n; ++j) {
            Edge edge;
            if (!(in >> edge.time >> edge.down >> edge.player >> edge.mode) || !valid(edge.time) ||
                edge.time < last || edge.time > e.duration || edge.player < 0 || edge.player > 1 ||
                edge.mode < 0 || edge.mode > 7) return false;
            last = edge.time; e.reference.push_back(edge);
        }
        parsed.entries.push_back(std::move(e));
    }
    in >> std::ws;
    if (!in.eof()) return false;
    entries = std::move(parsed.entries);
    return true;
}
bool Database::save(std::filesystem::path const& file) const {
    auto tmp = file; tmp += ".tmp";
    auto backup = file; backup += ".bak";
    std::ofstream out(tmp, std::ios::trunc);
    out << "PRECISION_LENS 1 " << entries.size() << '\n' << std::setprecision(17);
    for (auto const& e : entries) {
        auto const& p = e.profile;
        out << std::quoted(p.key) << ' ' << std::quoted(p.name) << ' ' << p.objects << ' ' << p.hazards << ' '
            << p.orbs << ' ' << p.portals << ' ' << p.triggers << ' ' << p.length << ' ' << p.spacing << ' '
            << p.demand << ' ' << p.platformer << ' ' << e.duration << ' ' << e.reference.size() << '\n';
        for (auto const& edge : e.reference)
            out << edge.time << ' ' << edge.down << ' ' << edge.player << ' ' << edge.mode << '\n';
    }
    out.flush(); bool ok = out.good(); out.close();
    if (!ok) return false;
    std::error_code ec;
    bool existed = std::filesystem::exists(file, ec);
    if (ec) return false;
    if (existed) {
        std::filesystem::remove(backup, ec); ec.clear();
        std::filesystem::rename(file, backup, ec);
        if (ec) return false;
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        if (existed) { std::error_code ignored; std::filesystem::rename(backup, file, ignored); }
        return false;
    }
    return true;
}
}
