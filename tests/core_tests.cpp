#include "Analysis.hpp"
#include "Database.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool ok, char const* what) {
    ++checks;
    if (!ok) throw std::runtime_error(what);
}
bool near(double a, double b) { return std::abs(a - b) < 1e-6; }
lens::Entry entry(std::string key) {
    lens::Entry e;
    e.profile = lens::scan({{100, 0, 30, 30, 2}, {200, 0, 30, 30, 2},
        {350, 0, 30, 30, 11}, {500, 0, 30, 30, 5}}, key, "A \"quoted\" \\ name", false);
    e.reference = {{1, true, 0, 0}, {1.1, false, 0, 0}};
    e.duration = 2;
    return e;
}
}
int main() {
    try {
        using namespace lens;
        check(fingerprint("") == "cbf29ce484222325", "standard FNV offset");
        check(fingerprint("a") != fingerprint("b"), "different layout invalidates key");
        auto e = entry("one");
        check(e.profile.objects == 4 && e.profile.hazards == 2 && e.profile.orbs == 1 && e.profile.portals == 1, "object classification");
        check(near(e.profile.spacing, 100), "hazard spacing");
        check(e.profile.demand > 0 && e.profile.demand <= 100, "bounded demand");
        auto decorated = scan({{1e8, 0, 30, 30, 7}}, "decor", "decor", false);
        check(decorated.length == 0 && decorated.demand == 0, "decorations don't inflate demand or length");
        auto bad = scan({{std::numeric_limits<double>::quiet_NaN(), 0, 30, 30, 2}}, "bad", "bad", false);
        check(bad.objects == 0, "non-finite coordinates ignored");
        auto stacked = scan({{100, 0, 30, 30, 2}, {100, 100, 30, 30, 2}}, "s", "s", false);
        check(stacked.spacing == 0, "stacked hazards don't manufacture zero-width timings");
        auto t = compare(e.reference, e.reference, 2, 25);
        check(t.clicks.accuracy() == 100 && t.releases.accuracy() == 100, "exact click and release matches");
        std::vector<Edge> attempt{{.99, true, 0, 0}, {1.12, false, 0, 0}};
        t = compare(e.reference, attempt, 2, 25);
        check(near(t.clicks.signedMs, -10) && near(t.releases.signedMs, 20), "early/late signed error");
        check(t.clicks.within == 1 && t.releases.within == 1, "tolerance inclusivity");
        t = compare(e.reference, attempt, 2, 5);
        check(t.clicks.within == 0 && t.releases.within == 0, "tolerance not fixed");
        t = compare(e.reference, {}, 2, 25);
        check(t.clicks.missed == 1 && t.releases.missed == 1 && t.clicks.accuracy() == 0, "missing edges penalized");
        t = compare({}, e.reference, 2, 25);
        check(t.clicks.extra == 1 && t.releases.extra == 1, "extra edges penalized");
        t = compare(e.reference, {}, .5, 25);
        check(t.clicks.missed == 0 && t.releases.missed == 0, "future reference edges not penalized");
        t = compare(e.reference, {{1.01, true, 1, 0}}, 2, 25);
        check(t.clicks.missed == 1 && t.clicks.extra == 1, "dual players cannot cross match");
        t = compare(e.reference, {{1.01, true, 0, 4}}, 2, 25);
        check(t.clicks.missed == 1 && t.clicks.extra == 1, "modes cannot cross match");
        t = compare({{1, true, 0, 0}}, {{.9, true, 0, 0}, {1.01, true, 0, 0}}, 2, 25);
        check(t.clicks.matched == 1 && t.clicks.extra == 1 && near(t.clicks.signedMs, 10), "nearest extra edge alignment");
        t = compare({{.9, true, 0, 0}, {1.01, true, 0, 0}}, {{1, true, 0, 0}}, 2, 25);
        check(t.clicks.matched == 1 && t.clicks.missed == 1 && near(t.clicks.signedMs, -10), "nearest missing edge alignment");
        t = compare({{1, true, 0, 0}}, {{1.4, true, 0, 0}}, 2, 25);
        check(t.clicks.missed == 1 && t.clicks.extra == 1 && t.clicks.matched == 0, "distant edges don't false match");
        check(near(cadence(e.reference), 100), "cadence is measured separately from timing window");
        check(cadence({}) == 0, "empty cadence");
        auto twin = entry("two"); auto platformer = entry("platform"); platformer.profile.platformer = true;
        auto matches = nearest(e, {e, twin, platformer});
        check(matches.size() == 1 && matches[0].index == 1 && near(matches[0].similarity, 100), "self and cross-mode exclusion");
        twin.reference.clear(); matches = nearest(e, {twin});
        check(near(matches[0].similarity, 100), "no invented cadence for untrained levels");
        Database db; db.upsert(e); db.upsert(twin);
        auto path = std::filesystem::temp_directory_path() / "precision-lens-core-tests.db";
        check(db.save(path), "database save");
        Database restored;
        check(restored.load(path) && restored.entries.size() == 2, "database round trip");
        check(restored.find("one")->profile.name == e.profile.name && restored.find("one")->reference.size() == 2, "escaped names and reference preserved");
        auto rescan = e; rescan.reference.clear(); rescan.duration = 0; rescan.profile.demand = 12;
        db.upsert(rescan);
        check(db.find("one")->reference.size() == 2 && db.find("one")->profile.demand == 12, "rescans preserve references");
        check(db.save(path) && std::filesystem::exists(path.string() + ".bak"), "backup on replacement");
        { std::ofstream f(path); f << "PRECISION_LENS 1 999999\n"; }
        check(!restored.load(path) && restored.entries.size() == 2, "oversized count fails transactionally");
        { std::ofstream f(path); f << "PRECISION_LENS 2 0\n"; }
        check(!restored.load(path), "unknown schema rejected");
        { std::ofstream f(path); f << "PRECISION_LENS 1 1\n\"truncated\""; }
        check(!restored.load(path), "truncated input rejected");
        { std::ofstream f(path); f << "PRECISION_LENS 1 0\ntrailing garbage"; }
        check(!restored.load(path), "trailing corrupt data rejected");
        Database backup;
        check(backup.load(path.string() + ".bak"), "previous version recoverable");
        auto invalid = entry("invalid"); invalid.reference[1].time = .5;
        Database broken; broken.upsert(invalid); check(broken.save(path), "write malformed fixture");
        check(!restored.load(path), "nonmonotonic trace rejected");
        invalid = entry("invalid"); invalid.reference[1].mode = 9;
        broken.entries = {invalid}; check(broken.save(path), "write bad-mode fixture");
        check(!restored.load(path), "out-of-range mode rejected");
        Database bounded;
        for (std::size_t i = 0; i < MaxLevels + 10; ++i) bounded.upsert(entry(std::to_string(i)));
        check(bounded.entries.size() == MaxLevels && !bounded.find("0"), "oldest entry eviction");
        bounded.entries.clear();
        for (int i = 0; i < 12; ++i) {
            auto large = entry(std::to_string(i)); large.reference.assign(MaxEvents, Edge{});
            bounded.upsert(std::move(large));
        }
        check(bounded.entries.size() == 10, "global event budget");
        auto huge = entry("huge"); huge.reference.resize(MaxEvents + 1); bounded.upsert(huge);
        check(bounded.find("huge")->reference.empty(), "per-reference budget");
        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + ".bak");
        std::cout << checks << " checks passed\n";
    } catch (std::exception const& e) {
        std::cerr << "FAILED after " << checks << " checks: " << e.what() << '\n'; return 1;
    }
}
