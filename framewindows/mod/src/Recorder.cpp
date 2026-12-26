#include "Recorder.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <matjson.hpp>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <ctime>
#include <cctype>

using namespace geode::prelude;

namespace MacroRecorder {
bool saveDefault(std::string* error);
namespace {
bool g_recording = false;
std::vector<MacroInput> g_inputs;
std::vector<MacroFrameFix> g_fixes;
}

void reset() { g_inputs.clear(); g_fixes.clear(); }
void start() {
    g_inputs.clear(); g_fixes.clear();
    g_recording = true;
    bool hide = false;
    try { hide = Mod::get()->getSettingValue<bool>("nan-hide-recording"); } catch (...) {}
    if (!hide) Notification::create("Macro recording started", NotificationIcon::Info, 1.5f)->show();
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
    // Normal mode death/retry starts a fresh attempt from the level start.
    if (!g_recording) return;
    if (!g_inputs.empty()) {
        Notification::create("Recording restarted from start (new attempt)", NotificationIcon::Info, 1.5f)->show();
    }
    g_inputs.clear();
    g_fixes.clear();
}

void onPracticeReset(int frame) {
    // Practice respawn from a checkpoint: keep the successful prefix up to the
    // checkpoint, drop the failed continuation, and continue recording forward.
    if (!g_recording) return;
    const int cut = std::max(0, frame);
    const std::size_t before = g_inputs.size();
    if (cut <= 1) {
        g_inputs.clear();
        g_fixes.clear();
        return;
    }
    g_inputs.erase(std::remove_if(g_inputs.begin(), g_inputs.end(), [cut](MacroInput const& in) {
        return in.frame >= cut;
    }), g_inputs.end());
    g_fixes.erase(std::remove_if(g_fixes.begin(), g_fixes.end(), [cut](MacroFrameFix const& fx) {
        return fx.frame >= cut;
    }), g_fixes.end());
    std::stable_sort(g_inputs.begin(), g_inputs.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    // Release buttons that were still held when the checkpoint was restored so
    // the macro does not stick a hold across respawns.
    bool held[2][4] = {};
    for (auto const& in : g_inputs) {
        int p = in.player2 ? 1 : 0;
        int b = std::clamp(in.button <= 0 ? 1 : in.button, 1, 3);
        held[p][b] = in.down;
    }
    for (int p = 0; p < 2; ++p) {
        for (int b = 1; b <= 3; ++b) {
            if (!held[p][b]) continue;
            MacroInput rel;
            rel.frame = std::max(1, cut - 1);
            rel.down = false;
            rel.button = b;
            rel.player2 = p != 0;
            g_inputs.push_back(rel);
        }
    }
    std::stable_sort(g_inputs.begin(), g_inputs.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    if (before != g_inputs.size()) {
        Notification::create(fmt::format("Practice recording: kept {} inputs up to checkpoint", g_inputs.size()),
                             NotificationIcon::Info, 1.5f)->show();
    }
}
void onFullRestart() {
    if (!g_recording) return;
    g_inputs.clear();
    g_fixes.clear();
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
void recordFrameFix(int frame, PlayerObject* p1, PlayerObject* p2) {
    if (!g_recording || !p1) return;
    MacroFrameFix fx;
    fx.frame = std::max(0, frame);
    auto normRot = [](float r) {
        while (r < 0.f || r > 360.f) r += (r < 0.f ? 360.f : -360.f);
        return r;
    };
    auto pos1 = p1->getPosition();
    fx.p1x = pos1.x; fx.p1y = pos1.y; fx.p1vy = p1->m_yVelocity; fx.p1r = normRot(p1->getRotation());
    if (p2) {
        auto pos2 = p2->getPosition();
        fx.p2x = pos2.x; fx.p2y = pos2.y; fx.p2vy = p2->m_yVelocity; fx.p2r = normRot(p2->getRotation());
    }
    if (!g_fixes.empty() && g_fixes.back().frame == fx.frame) g_fixes.back() = fx;
    else g_fixes.push_back(fx);
}
std::vector<MacroFrameFix> const& fixes() { return g_fixes; }
void setFixes(std::vector<MacroFrameFix> const& fixes) { g_fixes = fixes; }
std::size_t count() { return g_inputs.size(); }
std::vector<MacroInput> const& inputs() { return g_inputs; }

std::string defaultPath() {
    auto dir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / "current_macro.json").string();
}

static void backupCurrentMacro(std::filesystem::path const& current) {
    std::error_code ec;
    auto dir = current.parent_path() / "backups";
    std::filesystem::create_directories(dir, ec);
    std::string levelPart = "level";
    if (auto* pl = PlayLayer::get(); pl && pl->m_level && !pl->m_level->m_levelName.empty()) {
        levelPart = pl->m_level->m_levelName;
        std::string clean;
        for (unsigned char c : levelPart) {
            if (std::isalnum(c) || c == '-' || c == '_') clean.push_back(static_cast<char>(c));
            else if (c == ' ') clean.push_back('_');
        }
        if (clean.empty()) clean = "level";
        if (clean.size() > 40) clean.resize(40);
        levelPart = clean;
    }
    std::time_t now = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tmv);
    std::string base = fmt::format("recorded_{}_{}", levelPart, stamp);
    auto backup = dir / (base + ".json");
    int suffix = 2;
    while (std::filesystem::exists(backup)) {
        backup = dir / (base + "_" + std::to_string(suffix++) + ".json");
    }
    std::filesystem::copy_file(current, backup, std::filesystem::copy_options::overwrite_existing, ec);
    auto gdr = current; gdr.replace_extension(".gdr2");
    if (!ec && std::filesystem::exists(gdr, ec)) {
        auto bgdr = backup; bgdr.replace_extension(".gdr2");
        std::filesystem::copy_file(gdr, bgdr, std::filesystem::copy_options::overwrite_existing, ec);
    }
    Notification::create(fmt::format("Backup: {}", backup.filename().string()), NotificationIcon::Info, 1.6f)->show();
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
        auto fixesArr = matjson::Value::array();
        for (auto const& fx : g_fixes) {
            fixesArr.push(matjson::makeObject({
                {"frame", fx.frame},
                {"p1x", fx.p1x}, {"p1y", fx.p1y}, {"p1vy", fx.p1vy}, {"p1r", fx.p1r},
                {"p2x", fx.p2x}, {"p2y", fx.p2y}, {"p2vy", fx.p2vy}, {"p2r", fx.p2r},
            }));
        }
        auto root = matjson::makeObject({
            {"format", "window-counter-macro"},
            {"version", 1},
            {"level", levelName},
            {"levelId", levelId},
            {"levelHash", MacroPlayback::currentLevelHash()},
            {"count", static_cast<int>(g_inputs.size())},
            {"inputs", arr},
            {"frameFixes", fixesArr},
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
    std::filesystem::path gdrPath = path;
    gdrPath.replace_extension(".gdr2");
    if (ok) {
        std::string gerr;
        (void)MacroPlayback::saveGdr2(g_inputs, gdrPath, &gerr);
        backupCurrentMacro(path);
    }
    if (ok) {
        std::string err;
        if (MacroPlayback::loadFile(path, &err)) {
            int firstFrame = g_inputs.empty() ? 0 : g_inputs.front().frame;
            int lastFrame = g_inputs.empty() ? 0 : g_inputs.back().frame;
            Notification::create(fmt::format("Saved macro: {} ({} inputs, frames {}-{})", path, g_inputs.size(), firstFrame, lastFrame),
                                 NotificationIcon::Success, 2.5f)->show();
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
