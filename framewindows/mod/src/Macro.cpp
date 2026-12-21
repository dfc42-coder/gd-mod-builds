#include "Macro.hpp"
#include "Controller.hpp"
#include <gdr/gdr.hpp>
#include <matjson.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/file.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <cmath>
#include <set>

using namespace geode::prelude;
using namespace cocos2d;

namespace {
struct MyReplay : gdr::Replay<MyReplay, gdr::Input<>> {
    MyReplay() : gdr::Replay<MyReplay, gdr::Input<>>("FrameWindows", 1) {}
};

struct PlaybackState {
    bool loaded = false;
    bool playing = false;
    std::string name;
    std::vector<MacroInput> inputs;
    std::size_t index = 0;
    int lastFrame = -1;
};
PlaybackState g_state;

int physicsFrame(PlayLayer* layer) {
    if (!layer) return 0;
    double t = std::max(0.0, static_cast<double>(layer->m_gameState.m_levelTime));
    return static_cast<int>(std::floor(t * 240.0 + 1e-7));
}

template <typename P>
std::filesystem::path toStdPath(P const& p) {
    return std::filesystem::path(p.string());
}

void addScanDir(std::vector<std::filesystem::path>& out, std::filesystem::path const& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || ec) return;
    for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".gdr2" || ext == ".txt" || ext == ".json") {
            out.push_back(entry.path());
        }
    }
}

bool parseText(std::filesystem::path const& path, std::vector<MacroInput>& out) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::replace(line.begin(), line.end(), ',', ' ');
        std::istringstream ss(line);
        int frame = 0;
        int down = 0;
        int p2 = 0;
        if (!(ss >> frame >> down)) continue;
        ss >> p2;
        MacroInput in;
        in.frame = frame;
        in.button = 1;
        in.down = down != 0;
        in.player2 = p2 != 0;
        out.push_back(in);
    }
    std::stable_sort(out.begin(), out.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    return !out.empty();
}
}

namespace MacroPlayback {

std::vector<std::filesystem::path> findMacroFiles() {
    std::vector<std::filesystem::path> out;
    auto addModDir = [&](char const* id, char const* sub = nullptr) {
        if (!Loader::get()->isModLoaded(id)) return;
        auto* mod = Loader::get()->getLoadedMod(id);
        if (!mod) return;
        std::filesystem::path dir = toStdPath(mod->getSaveDir());
        if (sub) dir /= sub;
        addScanDir(out, dir);
    };
    addScanDir(out, toStdPath(Mod::get()->getSaveDir()) / "imports");
    addScanDir(out, toStdPath(Mod::get()->getSaveDir()));
    addModDir("camila314.pathfinder");
    addModDir("camila314.pathfinder", "replays");
    addModDir("window.counter");
    addModDir("window.counter", "exports");
    addModDir("zilko.xdbot");
    addModDir("zilko.xdbot", "macros");
    addModDir("eclipse.eclipse-menu", "replays");
    addScanDir(out, "/storage/emulated/0/Download");
    addScanDir(out, "/storage/emulated/0/Documents");
    std::error_code ec;
    std::sort(out.begin(), out.end(), [&](auto const& a, auto const& b) {
        auto ta = std::filesystem::last_write_time(a, ec);
        auto tb = std::filesystem::last_write_time(b, ec);
        if (ta != tb) return ta > tb;
        return a.filename().string() < b.filename().string();
    });
    // de-dup by canonical-ish path
    std::set<std::string> seen;
    std::vector<std::filesystem::path> unique;
    for (auto const& p : out) {
        auto key = p.string();
        if (seen.insert(key).second) unique.push_back(p);
    }
    return unique;
}

bool loadFile(std::filesystem::path const& path, std::string* error) {
    try {
        std::vector<MacroInput> inputs;
        auto ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".txt") {
            if (!parseText(path, inputs)) {
                if (error) *error = "No valid inputs in txt";
                return false;
            }
        } else if (ext == ".json") {
            std::ifstream f(path);
            if (!f) { if (error) *error = "Cannot open json"; return false; }
            std::stringstream buf; buf << f.rdbuf();
            auto parsed = matjson::parse(buf.str());
            if (parsed.isErr()) { if (error) *error = "Invalid json"; return false; }
            auto root = parsed.unwrap();
            matjson::Value arr;
            if (root.isArray()) arr = root;
            else if (root.contains("inputs") && root["inputs"].isArray()) arr = root["inputs"];
            else if (root.contains("events") && root["events"].isArray()) arr = root["events"];
            else if (root.contains("actions") && root["actions"].isArray()) arr = root["actions"];
            else { if (error) *error = "JSON has no inputs array"; return false; }
            for (auto const& item : arr.asArray().unwrap()) {
                MacroInput mi;
                mi.frame = static_cast<int>(item.contains("frame") ? item["frame"].asInt().unwrapOr(0)
                    : item.contains("f") ? item["f"].asInt().unwrapOr(0) : 0);
                if (item.contains("down")) mi.down = item["down"].asBool().unwrapOr(false);
                else if (item.contains("hold")) mi.down = item["hold"].asBool().unwrapOr(false);
                else if (item.contains("isHold")) mi.down = item["isHold"].asBool().unwrapOr(false);
                mi.button = item.contains("button") ? item["button"].asInt().unwrapOr(1) : 1;
                if (item.contains("player2")) mi.player2 = item["player2"].asBool().unwrapOr(false);
                else if (item.contains("p2")) mi.player2 = item["p2"].asBool().unwrapOr(false);
                inputs.push_back(mi);
            }
            std::stable_sort(inputs.begin(), inputs.end(), [](MacroInput const& a, MacroInput const& b) {
                if (a.frame != b.frame) return a.frame < b.frame;
                return a.down && !b.down;
            });
        } else {
            std::vector<gdr::Input<>> raw;
            float fps = 240.f;
            if (ext == ".gdr2") {
                auto res = MyReplay::importData(path.string());
                if (res.isErr()) { if (error) *error = "Failed to parse gdr2"; return false; }
                auto& rep = res.unwrap();
                raw = rep.inputs;
                fps = rep.framerate;
            } else {
                if (error) *error = "Legacy .gdr unsupported; export as .gdr2";
                return false;
            }
            if (fps <= 0.f) fps = 240.f;
            double scale = 240.0 / static_cast<double>(fps);
            for (auto const& in : raw) {
                MacroInput mi;
                mi.frame = static_cast<int>(std::llround(static_cast<double>(in.frame) * scale));
                mi.button = in.button > 0 ? in.button : 1;
                mi.down = in.down;
                mi.player2 = in.player2;
                inputs.push_back(mi);
            }
            std::stable_sort(inputs.begin(), inputs.end(), [](MacroInput const& a, MacroInput const& b) {
                if (a.frame != b.frame) return a.frame < b.frame;
                return a.down && !b.down;
            });
        }
        if (inputs.empty()) {
            if (error) *error = "Macro is empty";
            return false;
        }
        g_state.inputs = std::move(inputs);
        g_state.name = path.filename().string();
        g_state.loaded = true;
        g_state.playing = false;
        g_state.index = 0;
        g_state.lastFrame = -1;
        Notification::create(fmt::format("Macro loaded: {} ({} inputs)", g_state.name, g_state.inputs.size()), NotificationIcon::Success, 2.0f)->show();
        return true;
    } catch (std::exception const& e) {
        if (error) *error = e.what();
        return false;
    }
}


bool loadLatest(std::string* error) {
    auto files = findMacroFiles();
    if (files.empty()) {
        if (error) *error = "No macros found";
        return false;
    }
    // Prefer Pathfinder's latest.gdr2 if present, otherwise try newest files in order.
    for (auto const& p : files) {
        if (p.filename().string() == "latest.gdr2") {
            if (loadFile(p, error)) return true;
        }
    }
    for (auto const& p : files) {
        if (loadFile(p, error)) return true;
    }
    if (error) *error = "No valid macro found";
    return false;
}

bool hasMacro() { return g_state.loaded; }
std::string macroName() { return g_state.name; }
std::size_t macroCount() { return g_state.inputs.size(); }
bool playing() { return g_state.playing; }

void stop() {
    if (!g_state.playing) return;
    g_state.playing = false;
    g_state.index = 0;
    g_state.lastFrame = -1;
    Notification::create("Macro playback stopped", NotificationIcon::Info, 1.2f)->show();
}

void start() {
    if (!g_state.loaded) {
        Notification::create("Load a macro first (Load button)", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    auto* pl = PlayLayer::get();
    if (!pl) {
        Notification::create("Enter a level first", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    g_state.index = 0;
    g_state.lastFrame = -1;
    g_state.playing = true;

    auto* scene = CCDirector::get()->getRunningScene();
    if (scene) {
        if (auto* pause = scene->getChildByType<PauseLayer>(0)) {
            pause->onResume(nullptr);
        }
    }
    pl->resetLevelFromStart();
    if (pl->m_isPaused) pl->resume();
    Notification::create(fmt::format("Playing macro: {} ({} inputs)", g_state.name, g_state.inputs.size()), NotificationIcon::Info, 2.0f)->show();
}

void tick(GJBaseGameLayer* base) {
    if (!g_state.playing || !g_state.loaded) return;
    auto* pl = typeinfo_cast<PlayLayer*>(base);
    if (!pl || pl != PlayLayer::get()) return;
    auto& controller = frame_windows::Controller::get();
    if (!controller.allowMacroPlayback(pl)) return;
    if (pl->m_player1 && pl->m_player1->m_isDead) {
        g_state.playing = false;
        Notification::create("Macro stopped: player died", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    int cur = physicsFrame(pl);
    if (cur < g_state.lastFrame) {
        g_state.index = 0;
    }
    g_state.lastFrame = cur;
    while (g_state.index < g_state.inputs.size() && g_state.inputs[g_state.index].frame <= cur) {
        auto const& in = g_state.inputs[g_state.index++];
        pl->handleButton(in.down, in.button, !in.player2);
    }
    if (g_state.index >= g_state.inputs.size()) {
        g_state.playing = false;
        Notification::create("Macro inputs finished; counting live windows", NotificationIcon::Success, 2.0f)->show();
    }
}

}
