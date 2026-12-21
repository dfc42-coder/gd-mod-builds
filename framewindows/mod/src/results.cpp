#include "Controller.hpp"
#include "Macro.hpp"
#include <Geode/ui/Notification.hpp>
#include <matjson.hpp>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <system_error>
#include <algorithm>
#include <cmath>
#include <cstddef>

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

namespace {
std::filesystem::path saveDir() {
    return std::filesystem::path(Mod::get()->getSaveDir().string());
}

bool writeText(std::filesystem::path const& path, std::string const& text) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << text;
    return f.good();
}

matjson::Value resultsObject(Controller const& controller) {
    auto windows = matjson::Value::array();
    for (auto const& r : controller.results()) {
        windows.push(matjson::makeObject({
            {"frame", r.frame},
            {"pressWindow", r.pressWindow},
            {"releaseWindow", r.releaseWindow},
            {"player2", r.player2},
            {"hold", r.hold},
            {"comment", r.comment},
            {"manual", r.manual},
            {"x", r.posX},
            {"y", r.posY},
            {"activationFrame", r.activationFrame},
        }));
    }
    return matjson::makeObject({
        {"format", "window-counter-results"},
        {"version", 2},
        {"macro", MacroPlayback::macroName()},
        {"notes", controller.notes()},
        {"accuracy", controller.accuracyMode()},
        {"stats", matjson::makeObject({
            {"edgeRechecks", static_cast<std::int64_t>(controller.edgeRechecks())},
            {"validationRetries", static_cast<std::int64_t>(controller.validationRetries())},
            {"gapDetections", static_cast<std::int64_t>(controller.gapDetections())},
            {"clearanceChecks", static_cast<std::int64_t>(controller.clearanceChecks())},
            {"totalChecks", static_cast<std::int64_t>(controller.totalChecks())},
        })},
        {"count", static_cast<int>(controller.resultCount())},
        {"clicks", windows},
    });
}

matjson::Value nandlObject(Controller const& controller) {
    auto nandlWindows = matjson::Value::array();
    int idx = 1;
    for (auto const& r : controller.results()) {
        double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
        if (fw <= 0) continue;
        nandlWindows.push(matjson::makeObject({
            {"input", idx++},
            {"timePosition", r.frame},
            {"frameWindow", fw},
            {"isPlayer2", r.player2},
            {"isHold", r.hold},
        }));
    }
    return matjson::makeObject({
        {"format", "nandl-calculator"},
        {"version", 1},
        {"settings", matjson::makeObject({
            {"gameFps", 240}, {"windowFps", 240}, {"respawnSeconds", 0}, {"timeUnit", "frames"}
        })},
        {"frameWindows", nandlWindows},
    });
}

WindowResult parseResult(matjson::Value const& item) {
    WindowResult r;
    if (!item.isObject()) return r;
    if (item.contains("frame")) r.frame = static_cast<std::int64_t>(item["frame"].asDouble().unwrapOr(item["frame"].asInt().unwrapOr(0)));
    else if (item.contains("timePosition")) r.frame = static_cast<std::int64_t>(std::llround(item["timePosition"].asDouble().unwrapOr(0.0)));
    if (item.contains("pressWindow")) r.pressWindow = item["pressWindow"].asDouble().unwrapOr(0.0);
    else if (item.contains("frameWindow")) r.pressWindow = item["frameWindow"].asDouble().unwrapOr(0.0);
    if (item.contains("releaseWindow")) r.releaseWindow = item["releaseWindow"].asDouble().unwrapOr(0.0);
    if (item.contains("player2")) r.player2 = item["player2"].asBool().unwrapOr(false);
    else if (item.contains("isPlayer2")) r.player2 = item["isPlayer2"].asBool().unwrapOr(false);
    if (item.contains("hold")) r.hold = item["hold"].asBool().unwrapOr(false);
    else if (item.contains("isHold")) r.hold = item["isHold"].asBool().unwrapOr(false);
    if (item.contains("comment")) r.comment = item["comment"].asString().unwrapOr("");
    if (item.contains("manual")) r.manual = item["manual"].asBool().unwrapOr(false);
    if (item.contains("x")) r.posX = static_cast<float>(item["x"].asDouble().unwrapOr(0.0));
    if (item.contains("y")) r.posY = static_cast<float>(item["y"].asDouble().unwrapOr(0.0));
    if (item.contains("activationFrame")) r.activationFrame = static_cast<std::int64_t>(item["activationFrame"].asDouble().unwrapOr(0));
    if (r.activationFrame < 0) r.activationFrame = r.frame;
    return r;
}
}

std::string Controller::accuracyMode() const {
    try {
        return Mod::get()->getSettingValue<std::string>("counting-accuracy");
    } catch (...) {
        return "Normal";
    }
}

std::vector<WindowResult>& Controller::results() { return m_results; }
std::vector<WindowResult> const& Controller::results() const { return m_results; }
std::size_t Controller::resultCount() const { return m_results.size(); }
std::string Controller::notes() const { return m_notes; }
void Controller::setNotes(std::string const& text) { m_notes = text; }

void Controller::addManualResult(std::int64_t frame) {
    if (frame < 0) {
        if (!m_results.empty()) frame = m_results.back().frame + 1;
        else if (auto* pl = PlayLayer::get()) {
            frame = std::max<std::int64_t>(0, static_cast<std::int64_t>(
                std::floor(std::max(0.0, static_cast<double>(pl->m_gameState.m_levelTime)) * 240.0)));
        } else {
            frame = 0;
        }
    }
    WindowResult r;
    r.frame = frame;
    r.pressWindow = 1.0;
    r.releaseWindow = 0.0;
    r.manual = true;
    r.activationFrame = frame;
    r.comment = "manual";
    m_results.push_back(r);
    std::stable_sort(m_results.begin(), m_results.end(), [](WindowResult const& a, WindowResult const& b) {
        return a.frame < b.frame;
    });
    saveResults();
}

void Controller::removeResult(std::size_t index) {
    if (index >= m_results.size()) return;
    m_results.erase(m_results.begin() + static_cast<std::ptrdiff_t>(index));
    saveResults();
}

void Controller::adjustResult(std::size_t index, double pressDelta, double releaseDelta) {
    if (index >= m_results.size()) return;
    auto& r = m_results[index];
    r.pressWindow = std::max(0.0, r.pressWindow + pressDelta);
    r.releaseWindow = std::max(0.0, r.releaseWindow + releaseDelta);
    if (std::abs(pressDelta) > 1e-9 || std::abs(releaseDelta) > 1e-9) r.manual = true;
    saveResults();
}

void Controller::toggleResultHold(std::size_t index) {
    if (index >= m_results.size()) return;
    m_results[index].hold = !m_results[index].hold;
    m_results[index].manual = true;
    saveResults();
}

void Controller::setResultComment(std::size_t index, std::string const& comment) {
    if (index >= m_results.size()) return;
    m_results[index].comment = comment;
    saveResults();
}

bool Controller::saveResultsTo(std::string const& filename, bool notify) {
    try {
        auto dir = saveDir();
        auto root = resultsObject(*this);
        bool ok = writeText(dir / filename, root.dump(2));
        ok = writeText(dir / "window_counter_nandl.json", nandlObject(*this).dump(2)) && ok;
        if (notify) {
            Notification::create(ok ? fmt::format("Saved {} windows to {}", m_results.size(), filename)
                                    : "Failed to save results", ok ? NotificationIcon::Success : NotificationIcon::Error, 2.0f)->show();
        }
        return ok;
    } catch (...) {
        if (notify) Notification::create("Failed to save results", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

void Controller::saveResults() {
    saveResultsTo("window_counter_results.json", false);
}

bool Controller::loadResultsFrom(std::string const& filename, bool notify) {
    try {
        auto dir = saveDir();
        std::filesystem::path path(filename);
        if (!path.is_absolute()) path = dir / path;
        std::ifstream f(path);
        if (!f) {
            if (notify) Notification::create(fmt::format("No file: {}", filename), NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        std::stringstream buf; buf << f.rdbuf();
        auto parsed = matjson::parse(buf.str());
        if (parsed.isErr()) {
            if (notify) Notification::create("Invalid results JSON", NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        auto root = parsed.unwrap();
        std::vector<WindowResult> loaded;
        std::string notes = m_notes;
        if (root.isObject() && root.contains("notes")) {
            notes = root["notes"].asString().unwrapOr(notes);
        }
        if (root.isArray()) {
            for (auto const& item : root.asArray().unwrap()) loaded.push_back(parseResult(item));
        } else if (root.isObject() && root.contains("clicks") && root["clicks"].isArray()) {
            for (auto const& item : root["clicks"].asArray().unwrap()) loaded.push_back(parseResult(item));
        } else if (root.isObject() && root.contains("frameWindows") && root["frameWindows"].isArray()) {
            for (auto const& item : root["frameWindows"].asArray().unwrap()) {
                WindowResult r = parseResult(item);
                r.manual = true;
                if (r.comment.empty()) r.comment = "nandl";
                loaded.push_back(r);
            }
        } else {
            if (notify) Notification::create("JSON has no windows/clicks", NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        std::stable_sort(loaded.begin(), loaded.end(), [](WindowResult const& a, WindowResult const& b) {
            return a.frame < b.frame;
        });
        m_results = std::move(loaded);
        m_notes = notes;
        m_loadedSession = true;
        rebuildRingsFromResults();
        if (notify) {
            Notification::create(fmt::format("Loaded {} saved windows (no recount)", m_results.size()),
                                 NotificationIcon::Success, 2.0f)->show();
        }
        return true;
    } catch (...) {
        if (notify) Notification::create("Failed to load results", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::loadDefaultResults(bool notify) {
    if (loadResultsFrom("window_counter_results.json", false)) {
        if (notify) Notification::create(fmt::format("Loaded {} saved windows", m_results.size()), NotificationIcon::Success, 2.0f)->show();
        return true;
    }
    if (loadResultsFrom("window_counter_nandl.json", false)) {
        if (notify) Notification::create(fmt::format("Imported {} NaNDL windows", m_results.size()), NotificationIcon::Success, 2.0f)->show();
        return true;
    }
    if (notify) Notification::create("No saved results found", NotificationIcon::Warning, 2.0f)->show();
    return false;
}

bool Controller::exportResults(bool notify) {
    try {
        auto dir = saveDir() / "exports";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        bool ok = writeText(dir / "results.json", resultsObject(*this).dump(2));
        ok = writeText(dir / "nandl.json", nandlObject(*this).dump(2)) && ok;
        ok = saveResultsTo("window_counter_results.json", false) && ok;
        if (notify) {
            Notification::create(ok ? "Exported results.json + nandl.json to exports/" : "Export failed",
                                 ok ? NotificationIcon::Success : NotificationIcon::Error, 2.0f)->show();
        }
        return ok;
    } catch (...) {
        if (notify) Notification::create("Export failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::importResults(bool notify) {
    if (loadResultsFrom("window_counter_results.json", false) ||
        loadResultsFrom("exports/results.json", false) ||
        loadResultsFrom("window_counter_nandl.json", false)) {
        if (notify) Notification::create(fmt::format("Imported {} windows", m_results.size()), NotificationIcon::Success, 2.0f)->show();
        return true;
    }
    if (notify) Notification::create("No results to import", NotificationIcon::Warning, 2.0f)->show();
    return false;
}

void Controller::clearResults() {
    m_results.clear();
    m_notes.clear();
    m_loadedSession = false;
    clearRings();
    saveResults();
}

void Controller::rebuildRingsFromResults() {
    if (!m_level) return;
    clearRings();
    if (!showRings() || !m_level->m_objectLayer) return;
    for (auto const& r : m_results) {
        if (r.pressWindow <= 0.0) continue;
        if (r.posX == 0.f && r.posY == 0.f) continue;
        auto* marker = newRing(r.pressWindow);
        if (!marker) continue;
        marker->retain();
        m_level->addChild(marker, 1000000);
        m_markers.push_back({marker, {r.posX, r.posY}});
    }
    moveRings(m_level);
}

}
