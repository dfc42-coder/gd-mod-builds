#include "Recorder.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <matjson.hpp>
#include <fstream>
#include <algorithm>
#include <filesystem>

using namespace geode::prelude;

namespace MacroRecorder {
bool saveDefault(std::string* error);
namespace {
bool g_recording = false;
std::vector<MacroInput> g_inputs;
}

void reset() { g_inputs.clear(); }
void start() {
    g_inputs.clear();
    g_recording = true;
    Notification::create("Macro recording started", NotificationIcon::Info, 1.5f)->show();
}
void stop() {
    if (!g_recording) return;
    g_recording = false;
    if (!g_inputs.empty()) {
        std::string err;
        if (saveDefault(&err)) {
            Notification::create(fmt::format("Recording stopped: saved {} inputs", g_inputs.size()),
                                 NotificationIcon::Success, 2.0f)->show();
            return;
        } else {
            Notification::create(fmt::format("Recording stopped ({} inputs, save failed: {})", g_inputs.size(), err),
                                 NotificationIcon::Warning, 2.5f)->show();
            return;
        }
    }
    Notification::create("Macro recording stopped (0 inputs)", NotificationIcon::Info, 1.5f)->show();
}
void onReset() {
    // A death/retry starts a fresh attempt from the level start. Keep recording
    // active so the next attempt is captured as a complete playable macro.
    if (!g_recording) return;
    if (!g_inputs.empty()) {
        Notification::create("Recording restarted from start (new attempt)", NotificationIcon::Info, 1.5f)->show();
    }
    g_inputs.clear();
}
void onFullRestart() {
    if (!g_recording) return;
    g_inputs.clear();
}
bool recording() { return g_recording; }
bool hasRecording() { return !g_inputs.empty(); }
void record(int frame, bool down, int button, bool player2) {
    if (!g_recording) return;
    MacroInput in;
    in.frame = std::max(0, frame);
    in.down = down;
    in.button = button > 0 ? button : 1;
    in.player2 = player2;
    g_inputs.push_back(in);
}
std::size_t count() { return g_inputs.size(); }
std::vector<MacroInput> const& inputs() { return g_inputs; }

std::string defaultPath() {
    auto dir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / "recorded_macro.json").string();
}

bool save(std::filesystem::path const& path, std::string* error) {
    try {
        std::error_code ec;
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
        auto ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".txt") {
            std::ofstream f(path);
            if (!f) { if (error) *error = "Cannot open txt"; return false; }
            for (auto const& in : g_inputs) {
                f << in.frame << "," << in.button << "," << (in.down ? 1 : 0) << "," << (in.player2 ? 1 : 0) << "\n";
            }
            return f.good();
        }
        auto arr = matjson::Value::array();
        for (auto const& in : g_inputs) {
            arr.push(matjson::makeObject({
                {"frame", in.frame},
                {"down", in.down},
                {"button", in.button},
                {"player2", in.player2},
            }));
        }
        std::string levelName;
        int levelId = 0;
        if (auto* pl = PlayLayer::get(); pl && pl->m_level) {
            levelName = pl->m_level->m_levelName;
            levelId = pl->m_level->m_levelID;
        }
        auto root = matjson::makeObject({
            {"format", "window-counter-macro"},
            {"version", 1},
            {"level", levelName},
            {"levelId", levelId},
            {"count", static_cast<int>(g_inputs.size())},
            {"inputs", arr},
        });
        std::ofstream f(path, std::ios::binary);
        if (!f) { if (error) *error = "Cannot open json"; return false; }
        f << root.dump(2);
        return f.good();
    } catch (std::exception const& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool saveDefault(std::string* error) {
    if (g_inputs.empty()) {
        if (error) *error = "Nothing recorded";
        return false;
    }
    auto path = defaultPath();
    bool ok = save(path, error);
    if (ok) {
        std::string err;
        if (MacroPlayback::loadFile(path, &err)) {
            Notification::create(fmt::format("Saved macro: {} ({} inputs)", path, g_inputs.size()),
                                 NotificationIcon::Success, 2.0f)->show();
        } else {
            Notification::create(fmt::format("Saved macro file but load failed: {}", err),
                                 NotificationIcon::Warning, 2.5f)->show();
        }
    } else {
        Notification::create("Macro save failed" + (error && !error->empty() ? ": " + *error : std::string()),
                             NotificationIcon::Error, 2.5f)->show();
    }
    return ok;
}

}
