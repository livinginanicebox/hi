#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include "Analysis.hpp"
#include "Database.hpp"
#include <cmath>
#include <sstream>

using namespace geode::prelude;
namespace {
lens::Database database;
bool loaded = false;
bool storageWarning = false;
std::filesystem::path databasePath() {
    // Geode 6 uses asp::fs::Path; native() preserves Unicode Windows paths.
    return std::filesystem::path((Mod::get()->getSaveDir() / "levels-v1.db").native());
}
void loadDatabase() {
    if (loaded) return;
    loaded = true;
    auto file = databasePath();
    std::error_code ec;
    bool exists = std::filesystem::exists(file, ec);
    if (ec) { storageWarning = true; return; }
    if (exists && !database.load(file)) {
        auto backup = file; backup += ".bak";
        storageWarning = true;
        if (!database.load(backup)) log::warn("Precision Lens database could not be read; starting an empty in-memory database");
    }
}
void persist() {
    if (!database.save(databasePath())) {
        storageWarning = true;
        log::warn("Precision Lens could not save the level database");
    }
}
struct Session {
    PlayLayer* owner = nullptr; // identity only; never dereferenced
    lens::Entry entry;
    std::vector<lens::Edge> attempt, reference;
    bool held[2] = {false, false};
    bool recording = false, clean = false, overflow = false, ended = false;
    double until = 0, hudTime = 0;
    CCLabelBMFont* hud = nullptr; // owned by owner; accessed only in that layer's postUpdate
    std::string lastTiming;
} session;
std::string safeName(std::string const& raw) {
    std::string out;
    for (unsigned char c : raw) {
        // FLAlertLayer rich text must not interpret names as markup.
        if (c >= 32 && c < 127 && c != '<' && c != '>') out += static_cast<char>(c);
        if (out.size() >= 64) break;
    }
    return out.empty() ? "Untitled level" : out;
}
int mode(PlayerObject* p) {
    if (p->m_isShip) return 1;
    if (p->m_isBall) return 2;
    if (p->m_isBird) return 3;
    if (p->m_isDart) return 4;
    if (p->m_isRobot) return 5;
    if (p->m_isSpider) return 6;
    if (p->m_isSwing) return 7;
    return 0;
}
bool eligible(PlayLayer* p) {
    return !p->m_isPracticeMode && !p->m_startPosObject && !p->m_isTestMode && !p->m_useReplay;
}
void beginAttempt(PlayLayer* p) {
    session.attempt.clear();
    session.held[0] = session.held[1] = false;
    session.overflow = session.ended = false;
    session.until = 0; session.hudTime = 0;
    session.clean = eligible(p) && p->m_gameState.m_levelTime < .1;
    session.recording = !p->m_isPlatformer;
    session.reference.clear();
    if (auto row = database.find(session.entry.profile.key)) session.reference = row->reference;
}
std::string statsLine(char const* label, lens::Stats const& stats) {
    if (!stats.matched && !stats.missed && !stats.extra) return fmt::format("{}: no edges yet\n", label);
    std::string line = fmt::format("{}: {:.1f}% within tolerance\n", label, stats.accuracy());
    if (stats.matched) line += fmt::format("  MAE {:.1f} ms | bias {:+.1f} ms\n",
        stats.absoluteMs / stats.matched, stats.signedMs / stats.matched);
    line += fmt::format("  matched {} / missing {} / extra {}\n", stats.matched, stats.missed, stats.extra);
    return line;
}
std::string timingText() {
    if (session.entry.profile.platformer)
        return "Platformer: scan stored separately.\nTiming references are disabled: routes and restarts do not share a reliable timeline.";
    if (session.reference.empty())
        return "<cy>No completion reference yet.</c>\nFinish this exact level from the beginning in normal mode to learn clicks AND releases.\n\nThe scan alone cannot infer valid release windows. No accuracy percentage is fabricated.";
    auto result = lens::compare(session.reference, session.attempt, session.until,
        static_cast<double>(Mod::get()->getSettingValue<int64_t>("tolerance-ms")));
    return statsLine("Clicks", result.clicks) + statsLine("Releases", result.releases) +
        fmt::format("\nTolerance: +/- {} ms (user setting).\nNegative bias = early; positive = late.\nConsistency vs YOUR completed run, not a survival-window test.",
            Mod::get()->getSettingValue<int64_t>("tolerance-ms"));
}
void showReport(char const* title, std::string const& text) {
    FLAlertLayer::create(nullptr, title, text, "Close", nullptr, 390.f, true, 260.f, .65f)->show();
}
}

class $modify(PrecisionPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        // Invalidate the previous layer before init can emit hooks or reuse its address.
        session = Session{};
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (dontCreateObjects || !m_objects) return true;
        loadDatabase();
        session.owner = this;
        std::vector<lens::Object> objects;
        objects.reserve(m_objects->count());
        for (auto* object : CCArrayExt<GameObject*>(m_objects)) {
            auto const& r = object->getObjectRect();
            objects.push_back({object->getPositionX(), object->getPositionY(),
                r.size.width, r.size.height, static_cast<int>(object->m_objectType),
                object->m_objectID, object->m_isTrigger});
        }
        // Content fingerprint invalidates the reference when the layout is edited.
        // Include name and numeric ID to keep separately published copies distinct.
        std::string identity = fmt::format("{}:{}:", static_cast<int>(level->m_levelID), level->m_levelName);
        session.entry.profile = lens::scan(objects,
            lens::fingerprint(identity + level->m_levelString), safeName(level->m_levelName), m_isPlatformer);
        database.upsert(session.entry);
        persist();
        beginAttempt(this);
        auto size = CCDirector::sharedDirector()->getWinSize();
        session.hud = CCLabelBMFont::create("Precision Lens | pause for report", "chatFont.fnt");
        session.hud->setID("precision-lens-hud");
        session.hud->setAnchorPoint({0, 1});
        session.hud->setPosition({8, size.height - 36});
        session.hud->setScale(.45f);
        session.hud->setOpacity(190);
        addChild(session.hud, 1000);
        return true;
    }
    void resetLevel() {
        if (session.owner == this) {
            if (!session.attempt.empty()) session.lastTiming = timingText();
            session.recording = false; // ignore synthetic button resets from the game
        }
        PlayLayer::resetLevel();
        if (session.owner == this) beginAttempt(this);
    }
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (session.owner != this) return;
        if (!eligible(this)) session.clean = false;
        if (!session.ended) session.until = m_gameState.m_levelTime;
        if (!session.hud) return;
        session.hud->setVisible(Mod::get()->getSettingValue<bool>("show-hud"));
        session.hudTime += dt;
        if (session.hudTime < .2) return;
        session.hudTime = 0;
        std::string text;
        if (m_isPlatformer) text = "Precision Lens | platformer scan only";
        else if (session.reference.empty()) text = "Precision Lens | finish normal mode to learn timing";
        else {
            auto t = lens::compare(session.reference, session.attempt, session.until,
                static_cast<double>(Mod::get()->getSettingValue<int64_t>("tolerance-ms")));
            auto format = [](lens::Stats const& s) {
                return s.matched + s.extra + s.missed ? fmt::format("{:.0f}%", s.accuracy()) : std::string("--");
            };
            text = fmt::format("Consistency | click {} | release {}", format(t.clicks), format(t.releases));
        }
        session.hud->setString(text.c_str());
    }
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (session.owner == this && player && player->m_isDead && !session.ended) {
            session.until = m_gameState.m_levelTime;
            session.ended = true;
            session.recording = false;
            session.clean = false;
            session.lastTiming = timingText();
        }
    }
    void levelComplete() {
        if (session.owner == this && !session.ended) {
            session.until = m_gameState.m_levelTime;
            session.lastTiming = timingText();
            session.recording = false;
            session.ended = true;
            if (session.clean && eligible(this) && !m_isPlatformer && !session.overflow &&
                !session.attempt.empty() && Mod::get()->getSettingValue<bool>("save-reference")) {
                auto* stored = database.find(session.entry.profile.key);
                bool replace = Mod::get()->getSettingValue<bool>("replace-reference");
                if (!stored || stored->reference.empty() || replace) {
                    auto row = session.entry;
                    row.reference = session.attempt;
                    row.duration = session.until;
                    database.upsert(std::move(row));
                    persist();
                    if (replace) Mod::get()->setSettingValue<bool>("replace-reference", false);
                    log::info("Precision Lens saved a completed-run timing reference");
                }
            }
        }
        PlayLayer::levelComplete();
    }
};

class $modify(PrecisionInput, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (static_cast<GJBaseGameLayer*>(session.owner) == static_cast<GJBaseGameLayer*>(this) &&
            session.recording && button == 1 && !session.ended) {
            auto* layer = session.owner;
            int player = isPlayer1 ? 0 : 1;
            auto* p = isPlayer1 ? m_player1 : m_player2;
            if (p && !p->m_isDead && !layer->m_isPaused &&
                (isPlayer1 || m_gameState.m_isDualMode) && session.held[player] != down) {
                session.held[player] = down;
                if (session.attempt.size() < lens::MaxEvents) {
                    double time = m_gameState.m_levelTime;
                    if (std::isfinite(time) && time >= 0 &&
                        (session.attempt.empty() || time >= session.attempt.back().time))
                        session.attempt.push_back({time, down, player, mode(p)});
                    else session.clean = false;
                } else { session.overflow = true; session.clean = false; }
            }
        }
        // Observation only: always pass the original input through unchanged.
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PrecisionPause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto* play = PlayLayer::get();
        if (!play || session.owner != play) return;
        auto size = CCDirector::sharedDirector()->getWinSize();
        auto* menu = CCMenu::create();
        menu->setID("precision-lens-menu");
        menu->setPosition({size.width / 2, 26});
        auto add = [&](char const* text, SEL_MenuHandler selector, float x) {
            auto* sprite = ButtonSprite::create(text);
            sprite->setScale(.55f);
            auto* button = CCMenuItemSpriteExtra::create(sprite, this, selector);
            button->setPosition({x, 0});
            menu->addChild(button);
        };
        add("Timing", menu_selector(PrecisionPause::onTiming), -110);
        add("Compare", menu_selector(PrecisionPause::onCompare), 0);
        add("Database", menu_selector(PrecisionPause::onDatabase), 110);
        addChild(menu, 100);
    }
    void onTiming(CCObject*) {
        std::string text = timingText();
        if (session.attempt.empty() && !session.lastTiming.empty()) text = "<cy>Previous attempt</c>\n" + session.lastTiming;
        if (session.overflow) text += "\n<cr>20,000-edge cap reached; run cannot become a reference.</c>";
        if (!session.clean) text += "\nThis attempt is not eligible to train a reference.";
        showReport("Click / release timing", text);
    }
    void onCompare(CCObject*) {
        auto current = session.entry;
        if (auto* row = database.find(current.profile.key)) current = *row;
        auto const& p = current.profile;
        std::string text = fmt::format("<cy>{}</c>\nStructural demand: {:.1f}/100 (heuristic)\n{} hazards | {} orbs | {} portals\n10th-percentile hazard X spacing: {:.1f} units\n",
            safeName(p.name), p.demand, p.hazards, p.orbs, p.portals, p.spacing);
        double rhythm = lens::cadence(current.reference);
        if (rhythm > 0) text += fmt::format("Reference fast-edge cadence: {:.1f} ms\n", rhythm);
        auto matches = lens::nearest(current, database.entries);
        if (matches.empty()) text += "\nPlay other levels to populate comparisons. No fabricated benchmark precision is included.\n";
        for (auto const& m : matches) {
            auto const& e = database.entries[m.index];
            text += fmt::format("\n<cg>{}</c> - {:.0f}% similar\n  demand {:.1f}/100 | {}\n",
                safeName(e.profile.name), m.similarity, e.profile.demand,
                e.reference.empty() || current.reference.empty() ? "structure only" : "structure + recorded cadence");
        }
        text += "\nNot an official rating. Static object spacing is NOT a valid click window. Triggers, motion, routes and physics may change real difficulty.";
        showReport("Similar played levels", text);
    }
    void onDatabase(CCObject*) {
        std::size_t references = 0;
        for (auto const& e : database.entries) references += !e.reference.empty();
        std::string text = fmt::format("{} scanned levels | {} completed-run references\n\nOffline, automatically populated from levels you play. Classic and platformer comparisons are separated. Up to 512 levels / 200,000 stored edges.\n\nStored in the mod save directory as levels-v1.db (with .bak recovery). No uploads, downloads or input automation.\n\nTo replace a reference, enable Replace next reference in mod settings, then complete a full normal run.\n\nExport: copy levels-v1.db. Reset: close GD and remove it and its .bak file.", database.entries.size(), references);
        if (storageWarning) text += "\n\n<cr>A database load/save failed this session. Check the Geode log and save directory.</c>";
        showReport("Precision Lens database", text);
    }
};
