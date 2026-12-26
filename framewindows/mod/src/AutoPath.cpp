#include "AutoPath.hpp"
#include "Macro.hpp"
#include <Level.hpp>
#include <Player.hpp>
#include <thread>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <random>
#include <set>
#include <fstream>
#include <filesystem>
#include <matjson.hpp>

using namespace geode::prelude;

namespace AutoPath {
namespace {
struct L2 : public Level {
    bool press = false;
    using Level::Level;
};

std::atomic<bool> g_stop{false};
std::atomic<bool> g_running{false};

struct RouteResult {
    bool ok = false;
    std::vector<std::pair<int, bool>> events;
};

static void rebindLevel(L2& snapshot) {
    for (auto& st : snapshot.gameStates) st.level = &snapshot;
}

int tryInputs(L2& lvl, std::set<int> inputs, bool* aliveOut = nullptr) {
    auto frame = lvl.currentFrame();
    auto pressBefore = lvl.press;
    while (!inputs.empty() && !lvl.gameStates.back().dead) {
        if (inputs.contains(lvl.currentFrame())) {
            lvl.press = !lvl.press;
            inputs.erase(lvl.currentFrame());
        }
        lvl.runFrame(lvl.press);
    }
    int final = lvl.currentFrame();
    bool alive = !lvl.latestState().dead;
    bool canReachNext = alive;
    // Verify the state can survive to the next input/tick boundary, not just
    // that the candidate's final click happened before death.
    if (alive) {
        for (int tail = 0; tail < 8 && !lvl.gameStates.empty() &&
             lvl.latestState().pos.x < lvl.length; ++tail) {
            lvl.runFrame(lvl.press, 1.0f / 240.0f);
            if (lvl.latestState().dead) { canReachNext = false; break; }
        }
    }
    if (aliveOut) *aliveOut = alive && canReachNext;
    float lastX = lvl.latestState().pos.x;
    float lastY = lvl.latestState().pos.y;
    lvl.rollback(frame);
    lvl.press = pressBefore;
    if (lastX < lvl.length && (lastY > 1300 || lastY < 0)) return 0;
    return final;
}


static bool routeStillWorks(std::string const& lvlString, std::vector<int> const& toggles) {
    L2 lvl(lvlString);
    lvl.press = false;
    std::size_t idx = 0;
    int guard = 0;
    while (!lvl.gameStates.empty() && lvl.latestState().pos.x < lvl.length &&
           !lvl.latestState().dead && guard++ < 200000) {
        int f = lvl.currentFrame();
        while (idx < toggles.size() && toggles[idx] <= f) {
            if (toggles[idx] == f) lvl.press = !lvl.press;
            ++idx;
        }
        lvl.runFrame(lvl.press);
    }
    return !lvl.gameStates.empty() && !lvl.latestState().dead &&
           lvl.latestState().pos.x >= lvl.length;
}

static std::vector<std::pair<int, bool>> simplifyRoute(std::string const& lvlString,
                                                       std::vector<std::pair<int, bool>> events) {
    if (events.empty()) return events;
    std::vector<int> toggles;
    toggles.reserve(events.size());
    for (auto const& ev : events) toggles.push_back(std::max(0, ev.first - 1));
    // Greedily drop useless click sets (two consecutive toggles = press+release)
    // while verifying the simplified route still reaches the level end.
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    for (int pass = 0; pass < 12 && toggles.size() >= 2; ++pass) {
        bool removedAny = false;
        for (int i = static_cast<int>(toggles.size()) - 2; i >= 0; --i) {
            if ((i % 8) == 0 && std::chrono::steady_clock::now() > deadline) break;
            auto trial = toggles;
            trial.erase(trial.begin() + i + 1);
            trial.erase(trial.begin() + i);
            if (routeStillWorks(lvlString, trial)) {
                toggles.swap(trial);
                removedAny = true;
            }
        }
        if (!removedAny) break;
    }
    if (toggles.size() >= 1) {
        auto trial = toggles; trial.pop_back();
        if (routeStillWorks(lvlString, trial)) toggles.swap(trial);
    }
    std::vector<std::pair<int, bool>> out;
    bool state = false;
    for (int f : toggles) {
        state = !state;
        out.push_back({f + 1, state});
    }
    auto G = toggles.size();
    (void)G;
    return out;
}

// Exact 240Hz frame-gate fallback: branch every tick and test hazards/solids
// directly through the simulator until a short gated section is passed.
static bool gateDfs(L2& lvl, int depth, int maxDepth, int& nodes, int maxNodes,
                    std::chrono::steady_clock::time_point const& deadline) {
    if (lvl.gameStates.empty()) return false;
    auto const& cur = lvl.latestState();
    if (cur.dead) return false;
    if (cur.pos.x >= lvl.length) return true;
    if (depth >= maxDepth || ++nodes > maxNodes || std::chrono::steady_clock::now() > deadline) return false;
    int before = lvl.currentFrame();
    bool oldPress = lvl.press;
    for (int k = 0; k < 2; ++k) {
        bool pressed = (k == 0) ? oldPress : !oldPress;
        lvl.press = pressed;
        // Explicit fixed 240Hz tick; frame gates only pass with exact per-tick checks.
        lvl.runFrame(pressed, 1.0f / 240.0f);
        if (!lvl.latestState().dead) {
            if (gateDfs(lvl, depth + 1, maxDepth, nodes, maxNodes, deadline)) return true;
        }
        lvl.rollback(before);
        lvl.press = oldPress;
    }
    return false;
}

RouteResult findRoute(std::string const& lvlString) {
    RouteResult out;
    L2 lvl(lvlString);
    if (lvl.gameStates.empty() || lvl.sections.empty() || lvl.length <= 0.f) return out;
    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<int> dist(0, 999);
    int trueBest = 0, fail = 1, numAway = 1000;
    int bestFrameSeen = lvl.currentFrame();
    bool bestEndReached = false;
    std::vector<std::pair<int, bool>> bestEvents;
    auto captureBest = [&]() {
        if (lvl.gameStates.empty() || lvl.currentFrame() <= bestFrameSeen) return;
        bestFrameSeen = lvl.currentFrame();
        bestEndReached = !lvl.latestState().dead && lvl.latestState().pos.x >= lvl.length;
        bestEvents.clear();
        for (std::size_t i = 1; i < lvl.gameStates.size(); ++i) {
            auto const& st = lvl.gameStates[i];
            auto const& prev = lvl.gameStates[i - 1];
            if (st.frame > 1 && st.button != prev.button) {
                bestEvents.push_back({static_cast<int>(st.frame), st.button});
            }
        }
    };
    int outerIterations = 0;
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!lvl.gameStates.empty() && lvl.gameStates.back().pos.x < lvl.length) {
        if (g_stop.load()) break;
        if (++outerIterations > 6000 || std::chrono::steady_clock::now() > deadline) break;
        auto frame = lvl.currentFrame();
        const bool wave = lvl.latestState().vehicle.type == VehicleType::Wave;
        // Wave needs frequent direction changes in a short horizon; sparse random
        // toggles over 1000 frames rarely survive corridors.
        const int horizon = wave ? 180 : 999;
        const int toggleCount = wave ? 34 : 30;
        const int attempts = wave ? 420 : 300;
        std::set<int> bestInputs;
        int bestFrame = frame;
        bool bestAlive = false;
        for (int i = 0; i < attempts; ++i) {
            if (g_stop.load() || (i % 20 == 0 && std::chrono::steady_clock::now() > deadline)) break;
            std::set<int> inputs;
            for (int j = 0; j < toggleCount; ++j) inputs.insert(frame + (dist(rng) % (horizon + 1)));
            bool alive = false;
            int nf = tryInputs(lvl, inputs, &alive);
            // Prefer candidate branches that remain alive; near-equal dead routes only
            // serve as partial progress evidence, they do not lock in the next click.
            bool better = nf > bestFrame + 8 ||
                          (nf > bestFrame) ||
                          (nf >= bestFrame - 4 && alive && !bestAlive);
            if (better) {
                bestFrame = nf;
                bestInputs = inputs;
                bestAlive = alive;
                if (bestFrame - frame > (wave ? 80 : 500) && fail < 1000) break;
            }
        }
        if (bestFrame == frame || (wave && bestFrame - frame < 24)) {
            // Frame-gate fallback: try exact 240Hz per-tick branch search before rewinding.
            {
                int gateNodes = 0;
                auto gateDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(wave ? 900 : 500);
                int gateBefore = lvl.currentFrame();
                if (gateDfs(lvl, 0, wave ? 120 : 36, gateNodes, wave ? 80000 : 30000, gateDeadline)) {
                    if (lvl.currentFrame() > trueBest) trueBest = lvl.currentFrame();
                    fail = 0;
                    numAway = 1000;
                    captureBest();
                    continue;
                }
                lvl.rollback(gateBefore);
            }
            lvl.rollback(std::max(std::max(frame - fail, trueBest - numAway), 1));
            if (!lvl.gameStates.empty()) lvl.press = lvl.latestState().button;
            fail += 5;
            if (fail > numAway + 1000) {
                numAway += 1000;
                fail = 1;
                if (numAway > 10000) { numAway = 1000; trueBest = 0; lvl.rollback(1); lvl.press = false; }
            } else if (fail > 100) {
                fail += 50;
            }
        } else {
            // The candidate was already validated to bestFrame. Commit most of that
            // confirmed plan (keep a small tail margin) so the next planned input is
            // receding-horizon feasible instead of re-guessing immediately.
            int span = bestFrame - frame;
            int margin = std::min(24, std::max(1, span / 12));
            int commitEnd = bestFrame - margin;
            if (commitEnd <= frame) commitEnd = frame + 1;
            for (int i = frame; i < commitEnd; ++i) {
                if (bestInputs.contains(i)) lvl.press = !lvl.press;
                lvl.runFrame(lvl.press);
            }
        }
        if (lvl.currentFrame() > trueBest) {
            trueBest = lvl.currentFrame();
            fail = 0;
            numAway = 1000;
        }
        captureBest();
    }
    captureBest();
    // Also check the current state directly in case the best frame was reached
    // on the final iteration before the loop condition stopped.
    if (lvl.gameStates.back().pos.x >= lvl.length && !lvl.latestState().dead) {
        bestEndReached = true;
        if (lvl.currentFrame() >= bestFrameSeen) {
            bestFrameSeen = lvl.currentFrame();
            bestEvents.clear();
            for (std::size_t i = 1; i < lvl.gameStates.size(); ++i) {
                auto const& st = lvl.gameStates[i];
                auto const& prev = lvl.gameStates[i - 1];
                if (st.frame > 1 && st.button != prev.button) {
                    bestEvents.push_back({static_cast<int>(st.frame), st.button});
                }
            }
        }
    }
    out.ok = bestEndReached;
    out.events = std::move(bestEvents);
    if (out.ok && !out.events.empty()) {
        out.events = simplifyRoute(lvlString, std::move(out.events));
    }
    return out;
}

void runAuto(std::string levelString, std::string levelName, int levelId, bool autoPlayAfter) {
    auto route = findRoute(levelString);
    g_running.store(false);
    if (g_stop.load() || (!route.ok && route.events.empty()) || (route.ok && route.events.empty())) {
        bool stopped = g_stop.load();
        bool ok = route.ok;
        std::size_t count = route.events.size();
        geode::queueInMainThread([stopped, ok, count] {
            if (stopped) Notification::create("Auto Pathfinder stopped", NotificationIcon::Info, 1.5f)->show();
            else if (ok && count == 0) Notification::create("Auto Pathfinder: no inputs needed for this level", NotificationIcon::Info, 2.0f)->show();
            else Notification::create("Auto Pathfinder failed to find a route; try Pathfinder latest.gdr2", NotificationIcon::Warning, 2.5f)->show();
        });
        return;
    }
    geode::queueInMainThread([events = route.events, levelName, levelId, autoPlayAfter] {
        auto arr = matjson::Value::array();
        for (auto const& ev : events) {
            arr.push(matjson::makeObject({
                {"frame", ev.first},
                {"down", ev.second},
                {"button", 1},
                {"player2", false},
            }));
        }
        auto root = matjson::makeObject({
            {"format", "window-counter-macro"},
            {"version", 1},
            {"level", levelName},
            {"levelId", levelId},
            {"levelHash", MacroPlayback::currentLevelHash()},
            {"count", static_cast<int>(events.size())},
            {"inputs", arr},
        });
        auto dir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        auto path = dir / "auto_macro.json";
        std::ofstream f(path, std::ios::binary);
        if (!f) return;
        f << root.dump(2);
        f.close();
        auto gdrPath = path;
        gdrPath.replace_extension(".gdr2");
        std::vector<MacroInput> gdrInputs;
        for (auto const& ev : events) {
            MacroInput mi; mi.frame = ev.first; mi.down = ev.second; mi.button = 1; mi.player2 = false;
            gdrInputs.push_back(mi);
        }
        std::string gerr;
        if (MacroPlayback::saveGdr2(gdrInputs, gdrPath, &gerr)) path = gdrPath;
        std::string err;
        MacroPlayback::resetAutoAlignment();
        if (MacroPlayback::loadFile(path, &err)) {
            Notification::create(fmt::format("Auto macro ready: {} inputs", events.size()), NotificationIcon::Success, 2.5f)->show();
            if (autoPlayAfter) {
                if (auto* pl = PlayLayer::get(); pl && pl->m_level) {
                    const std::string cur = pl->m_level->m_levelName;
                    if (levelName.empty() || cur.empty() || cur == levelName) {
                        MacroPlayback::start();
                    }
                }
            }
        } else {
            Notification::create("Auto macro load failed: " + err, NotificationIcon::Error, 2.5f)->show();
        }
    });
}
}

bool running() { return g_running.load(); }

void stop() {
    g_stop.store(true);
}

void start(GJGameLevel* level, bool autoPlayAfter) {
    if (g_running.exchange(true)) {
        Notification::create("Auto Pathfinder already running", NotificationIcon::Info, 1.5f)->show();
        return;
    }
    if (!level || level->m_levelString.empty()) {
        g_running.store(false);
        Notification::create("Enter a level first", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    std::string raw = level->m_levelString;
    std::string lvl;
    try {
        lvl = cocos2d::ZipUtils::decompressString(raw, true, 0);
    } catch (...) {
        lvl.clear();
    }
    if (lvl.empty()) lvl = raw;
    std::string levelName = level->m_levelName;
    int levelId = level->m_levelID;
    g_stop.store(false);
    Notification::create(autoPlayAfter ? "Auto Pathfinder generating macro (gd-sim)..." : "Auto Pathfinder started (gd-sim)...",
                         NotificationIcon::Info, 2.0f)->show();
    std::thread([lvl, levelName, levelId, autoPlayAfter] { runAuto(lvl, levelName, levelId, autoPlayAfter); }).detach();
}

}
