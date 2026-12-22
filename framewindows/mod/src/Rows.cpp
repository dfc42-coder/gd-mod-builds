#include "Rows.hpp"
#include <matjson.hpp>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cstddef>

using namespace geode::prelude;

namespace wc_rows {
namespace {
bool g_loaded = false;
bool g_custom = false;
std::vector<CounterRowPreset> g_presets;
int g_nextId = 1;

std::filesystem::path rowsFile() {
    return std::filesystem::path(Mod::get()->getSaveDir().string()) / "window_counter_rows.json";
}

void makeDefaults() {
    g_presets.clear();
    struct Def { const char* label; double lo; double hi; cocos2d::ccColor3B color; };
    static const Def defs[] = {
        {"9-12", 9.0, 12.0, {0x78, 0x77, 0xFE}},
        {"7-8", 7.0, 8.0, {0x8D, 0xC7, 0xFE}},
        {"5-6", 5.0, 6.0, {0x8B, 0xFE, 0x8B}},
        {"4", 4.0, 4.0, {0xFE, 0xFE, 0xFE}},
        {"3", 3.0, 3.0, {0xFD, 0xFE, 0x78}},
        {"2", 2.0, 2.0, {0xFF, 0xB3, 0x55}},
        {"1", 1.0, 1.0, {0xFE, 0x4F, 0x50}},
    };
    g_nextId = 1;
    for (auto const& d : defs) {
        CounterRowPreset p;
        p.id = g_nextId++;
        p.label = d.label;
        p.minWindow = d.lo;
        p.maxWindow = d.hi;
        p.color = d.color;
        p.showInHud = true;
        g_presets.push_back(p);
    }
    std::sort(g_presets.begin(), g_presets.end(), [](CounterRowPreset const& a, CounterRowPreset const& b) {
        if (a.maxWindow != b.maxWindow) return a.maxWindow > b.maxWindow;
        return a.minWindow > b.minWindow;
    });
}

void loadLocked() {
    if (g_loaded) return;
    g_loaded = true;
    makeDefaults();
    std::ifstream f(rowsFile());
    if (!f) return;
    std::stringstream buf; buf << f.rdbuf();
    auto parsed = matjson::parse(buf.str());
    if (parsed.isErr()) return;
    auto root = parsed.unwrap();
    if (!root.isObject()) return;
    if (root.contains("customEnabled")) g_custom = root["customEnabled"].asBool().unwrapOr(false);
    if (root.contains("rows") && root["rows"].isArray()) {
        std::vector<CounterRowPreset> loaded;
        for (auto const& item : root["rows"].asArray().unwrap()) {
            if (!item.isObject()) continue;
            CounterRowPreset p;
            p.id = item.contains("id") ? item["id"].asInt().unwrapOr(g_nextId++) : g_nextId++;
            p.label = item.contains("label") ? item["label"].asString().unwrapOr("") : "";
            p.minWindow = item.contains("min") ? item["min"].asDouble().unwrapOr(0.0) : 1.0;
            p.maxWindow = item.contains("max") ? item["max"].asDouble().unwrapOr(0.0) : p.minWindow;
            if (p.maxWindow < p.minWindow) std::swap(p.minWindow, p.maxWindow);
            auto byteOf = [&](char const* key) -> GLubyte {
                int v = item.contains(key) ? static_cast<int>(item[key].asInt().unwrapOr(255)) : 255;
                return static_cast<GLubyte>(std::clamp(v, 0, 255));
            };
            p.color = { byteOf("r"), byteOf("g"), byteOf("b") };
            p.shape = item.contains("shape") ? static_cast<int>(item["shape"].asInt().unwrapOr(0)) : 0;
            p.audioPath = item.contains("audio") ? item["audio"].asString().unwrapOr("") : "";
            p.showInHud = item.contains("show") ? item["show"].asBool().unwrapOr(true) : true;
            loaded.push_back(p);
            g_nextId = std::max(g_nextId, p.id + 1);
        }
        if (!loaded.empty()) g_presets = std::move(loaded);
    }
    std::sort(g_presets.begin(), g_presets.end(), [](CounterRowPreset const& a, CounterRowPreset const& b) {
        if (a.maxWindow != b.maxWindow) return a.maxWindow > b.maxWindow;
        return a.minWindow > b.minWindow;
    });
}
}

void load() { loadLocked(); }
void save() {
    loadLocked();
    auto arr = matjson::Value::array();
    for (auto const& p : g_presets) {
        arr.push(matjson::makeObject({
            {"id", p.id},
            {"label", p.label},
            {"min", p.minWindow},
            {"max", p.maxWindow},
            {"r", static_cast<int>(p.color.r)},
            {"g", static_cast<int>(p.color.g)},
            {"b", static_cast<int>(p.color.b)},
            {"shape", p.shape},
            {"audio", p.audioPath},
            {"show", p.showInHud},
        }));
    }
    auto root = matjson::makeObject({
        {"format", "window-counter-rows"},
        {"version", 1},
        {"customEnabled", g_custom},
        {"rows", arr},
    });
    std::ofstream f(rowsFile(), std::ios::binary);
    if (f) f << root.dump(2);
}
bool customEnabled() { loadLocked(); return g_custom; }
void setCustomEnabled(bool enabled) { loadLocked(); g_custom = enabled; save(); }
std::vector<CounterRowPreset>& presets() { loadLocked(); return g_presets; }
void resetDefaults() { loadLocked(); g_custom = false; makeDefaults(); save(); }
void addPreset(double minW, double maxW) {
    loadLocked();
    CounterRowPreset p;
    p.id = g_nextId++;
    p.minWindow = std::min(minW, maxW);
    p.maxWindow = std::max(minW, maxW);
    p.label = fmt::format("{}", p.minWindow == p.maxWindow ? fmt::format("{:.0f}", p.minWindow)
                                                        : fmt::format("{:.0f}-{:.0f}", p.minWindow, p.maxWindow));
    p.color = {255, 255, 255};
    p.showInHud = true;
    p.audioPath = "";
    g_presets.push_back(p);
    std::sort(g_presets.begin(), g_presets.end(), [](CounterRowPreset const& a, CounterRowPreset const& b) {
        if (a.maxWindow != b.maxWindow) return a.maxWindow > b.maxWindow;
        return a.minWindow > b.minWindow;
    });
    save();
}
void removePreset(std::size_t index) {
    loadLocked();
    if (index >= g_presets.size()) return;
    g_presets.erase(g_presets.begin() + static_cast<std::ptrdiff_t>(index));
    save();
}
bool colorFor(double windowFrames, cocos2d::ccColor3B& out) {
    loadLocked();
    if (!g_custom) return false;
    double w = std::max(0.0, windowFrames);
    for (auto const& p : g_presets) {
        if (w >= p.minWindow - 1e-9 && w <= p.maxWindow + 1e-9) {
            out = p.color;
            return true;
        }
    }
    return false;
}
std::string resolveAudioPath(std::string const& path) {
    if (path.empty()) return "";
    std::filesystem::path p(path);
    std::error_code ec;
    if (p.is_absolute()) {
        if (std::filesystem::exists(p, ec) && !ec) return p.string();
        return "";
    }
    auto rel = std::filesystem::path(Mod::get()->getSaveDir().string()) / p;
    if (std::filesystem::exists(rel, ec) && !ec) return rel.string();
    std::filesystem::path direct(path);
    if (std::filesystem::exists(direct, ec) && !ec) return direct.string();
    return "";
}
int shapeFor(double windowFrames) {
    loadLocked();
    if (!g_custom) return 0;
    double w = std::max(0.0, windowFrames);
    for (auto const& p : g_presets) {
        if (w >= p.minWindow - 1e-9 && w <= p.maxWindow + 1e-9) return p.shape % 4;
    }
    return 0;
}
std::string shapeName(int shape) {
    switch ((shape % 4 + 4) % 4) {
        case 1: return "Diamond";
        case 2: return "Square";
        case 3: return "Triangle";
        default: return "Ring";
    }
}
std::string audioFor(double windowFrames) {
    loadLocked();
    if (!g_custom) return "";
    double w = std::max(0.0, windowFrames);
    for (auto const& p : g_presets) {
        if (p.audioPath.empty()) continue;
        if (w >= p.minWindow - 1e-9 && w <= p.maxWindow + 1e-9) {
            return resolveAudioPath(p.audioPath);
        }
    }
    return "";
}
}
