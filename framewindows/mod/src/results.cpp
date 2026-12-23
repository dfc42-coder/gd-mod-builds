#include "Controller.hpp"
#include "Macro.hpp"
#include "Precision.hpp"
#include "Rows.hpp"
#include "Scbf.hpp"
#include <Geode/ui/Notification.hpp>
#include <matjson.hpp>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <system_error>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <map>
#include <ctime>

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
            {"releaseFrame", r.releaseFrame},
            {"ifCount", r.ifCount},
            {"earlierWindow", r.earlierWindow},
            {"laterWindow", r.laterWindow},
            {"releaseEarlier", r.releaseEarlier},
            {"releaseLater", r.releaseLater},
            {"alignMin", r.alignMin},
            {"alignMax", r.alignMax},
            {"alignVariants", r.alignVariants},
            {"alignCut", r.alignCut},
            {"suggestedWindow", r.suggestedWindow},
            {"alignIndependent", r.alignIndependent},
            {"disconnected", r.disconnected},
            {"splitGap", r.splitGap},
            {"seg1Start", r.seg1Start}, {"seg1End", r.seg1End},
            {"seg2Start", r.seg2Start}, {"seg2End", r.seg2End},
            {"alignPrevPress", r.alignPrevPress},
            {"alignPrevRelease", r.alignPrevRelease},
            {"alignBestDelta", r.alignBestDelta},
            {"alignBestWindow", r.alignBestWindow},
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
        auto pushOne = [&](double framePos, double fw, bool isHold) {
            if (fw <= 0) return;
            nandlWindows.push(matjson::makeObject({
                {"input", idx++},
                {"timePosition", framePos},
                {"frameWindow", fw},
                {"isPlayer2", r.player2},
                {"isHold", isHold},
            }));
        };
        int k = std::max(1, r.ifCount);
        if (r.pressWindow > 0) {
            if (k <= 1) {
                pushOne(static_cast<double>(r.frame), r.pressWindow, r.hold);
            } else {
                double wMain = std::max(r.pressWindow - (k - 1.0) / k, 1.0 / k);
                double wSub = 1.0 / k;
                pushOne(static_cast<double>(r.frame), wMain, r.hold);
                for (int s = 1; s < k; ++s) {
                    pushOne(static_cast<double>(r.frame) + static_cast<double>(s) / k, wSub, r.hold);
                }
            }
        }
        if (r.releaseWindow > 0 && r.releaseFrame >= 0) {
            pushOne(static_cast<double>(r.releaseFrame), r.releaseWindow, false);
        }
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
    if (item.contains("releaseFrame")) r.releaseFrame = static_cast<std::int64_t>(item["releaseFrame"].asDouble().unwrapOr(-1));
    if (item.contains("ifCount") || item.contains("if")) {
        auto const& v = item.contains("ifCount") ? item["ifCount"] : item["if"];
        r.ifCount = std::max(1, static_cast<int>(v.asInt().unwrapOr(1)));
    }
    if (item.contains("earlierWindow")) r.earlierWindow = item["earlierWindow"].asDouble().unwrapOr(0.0);
    if (item.contains("laterWindow")) r.laterWindow = item["laterWindow"].asDouble().unwrapOr(0.0);
    if (item.contains("releaseEarlier")) r.releaseEarlier = item["releaseEarlier"].asDouble().unwrapOr(0.0);
    if (item.contains("releaseLater")) r.releaseLater = item["releaseLater"].asDouble().unwrapOr(0.0);
    if (item.contains("alignMin")) r.alignMin = item["alignMin"].asDouble().unwrapOr(0.0);
    if (item.contains("alignMax")) r.alignMax = item["alignMax"].asDouble().unwrapOr(0.0);
    if (item.contains("alignVariants")) r.alignVariants = static_cast<int>(item["alignVariants"].asInt().unwrapOr(0));
    if (item.contains("alignCut")) r.alignCut = item["alignCut"].asBool().unwrapOr(false);
    if (item.contains("suggestedWindow")) r.suggestedWindow = item["suggestedWindow"].asDouble().unwrapOr(0.0);
    if (item.contains("alignIndependent")) r.alignIndependent = item["alignIndependent"].asBool().unwrapOr(false);
    if (item.contains("disconnected")) r.disconnected = item["disconnected"].asBool().unwrapOr(false);
    if (item.contains("splitGap")) r.splitGap = item["splitGap"].asDouble().unwrapOr(0.0);
    if (item.contains("seg1Start")) r.seg1Start = item["seg1Start"].asDouble().unwrapOr(0.0);
    if (item.contains("seg1End")) r.seg1End = item["seg1End"].asDouble().unwrapOr(0.0);
    if (item.contains("seg2Start")) r.seg2Start = item["seg2Start"].asDouble().unwrapOr(0.0);
    if (item.contains("seg2End")) r.seg2End = item["seg2End"].asDouble().unwrapOr(0.0);
    if (item.contains("alignPrevPress")) r.alignPrevPress = item["alignPrevPress"].asInt().unwrapOr(-1);
    if (item.contains("alignPrevRelease")) r.alignPrevRelease = item["alignPrevRelease"].asInt().unwrapOr(-1);
    if (item.contains("alignBestDelta")) r.alignBestDelta = item["alignBestDelta"].asInt().unwrapOr(0);
    if (item.contains("alignBestWindow")) r.alignBestWindow = item["alignBestWindow"].asDouble().unwrapOr(0.0);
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
        wc_precision::markDirty();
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
        wc_precision::markDirty();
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
        loadResultsFrom("window_counter_nandl.json", false) ||
        importFwc("window_counter_results.fwc", false)) {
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

std::string Controller::resultsSummary() const {
    if (m_results.empty()) return "No windows";
    double sum = 0.0;
    double best = 1e9;
    std::size_t counted = 0;
    for (auto const& r : m_results) {
        double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
        if (fw <= 0) continue;
        sum += fw;
        best = std::min(best, fw);
        ++counted;
    }
    if (counted == 0) return fmt::format("{} windows (manual)", m_results.size());
    double avg = sum / static_cast<double>(counted);
    return fmt::format("{} windows | avg {:.2f}f ({:.1f}ms) | min {:.2f}f",
                       m_results.size(), avg, avg * 1000.0 / 240.0, best);
}

namespace {
std::string sanitizeSessionName(std::string name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_') out.push_back(static_cast<char>(c));
        else if (c == ' ') out.push_back('_');
    }
    if (out.empty()) out = "session";
    return out;
}
std::filesystem::path sessionsDir() { return saveDir() / "sessions"; }
}

std::vector<std::string> Controller::sessionNames(std::string const& filter) const {
    std::vector<std::string> out;
    std::error_code ec;
    auto dir = sessionsDir();
    if (!std::filesystem::exists(dir, ec) || ec) return out;
    std::string needle = filter;
    std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;
        if (entry.path().extension() == ".json") {
            auto name = entry.path().stem().string();
            if (!needle.empty()) {
                std::string low = name;
                std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (low.find(needle) == std::string::npos) continue;
            }
            out.push_back(name);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool Controller::saveSession(std::string const& name, bool notify) {
    auto clean = sanitizeSessionName(name);
    std::error_code ec;
    std::filesystem::create_directories(sessionsDir(), ec);
    bool ok = writeText(sessionsDir() / (clean + ".json"), resultsObject(*this).dump(2));
    if (notify) {
        Notification::create(ok ? fmt::format("Saved session: {}", clean) : "Session save failed",
                             ok ? NotificationIcon::Success : NotificationIcon::Error, 2.0f)->show();
    }
    return ok;
}

bool Controller::loadSession(std::string const& name, bool notify) {
    auto clean = sanitizeSessionName(name);
    return loadResultsFrom((sessionsDir() / (clean + ".json")).string(), notify);
}

bool Controller::deleteSession(std::string const& name, bool notify) {
    auto clean = sanitizeSessionName(name);
    std::error_code ec;
    bool removed = std::filesystem::remove(sessionsDir() / (clean + ".json"), ec);
    if (notify) {
        Notification::create(removed ? fmt::format("Deleted session: {}", clean) : "Session not found",
                             removed ? NotificationIcon::Success : NotificationIcon::Warning, 1.8f)->show();
    }
    return removed;
}

std::string Controller::compareSession(std::string const& name) const {
    auto clean = sanitizeSessionName(name);
    auto path = sessionsDir() / (clean + ".json");
    std::ifstream f(path);
    if (!f) return "Session not found";
    std::stringstream buf; buf << f.rdbuf();
    auto parsed = matjson::parse(buf.str());
    if (parsed.isErr()) return "Invalid session";
    auto root = parsed.unwrap();
    if (!root.isObject() || !root.contains("clicks") || !root["clicks"].isArray()) return "No clicks";
    std::vector<WindowResult> other;
    for (auto const& item : root["clicks"].asArray().unwrap()) other.push_back(parseResult(item));
    auto stats = [](std::vector<WindowResult> const& list) {
        double sum = 0.0; std::size_t n = 0;
        for (auto const& r : list) {
            double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
            if (fw > 0) { sum += fw; ++n; }
        }
        return n ? sum / static_cast<double>(n) : 0.0;
    };
    double a = stats(m_results);
    double b = stats(other);
    return fmt::format("{}: {} windows avg {:.2f}f (now {} avg {:.2f}f)",
                       clean, other.size(), b, m_results.size(), a);
}

bool Controller::mergeSession(std::string const& name, bool notify) {
    auto clean = sanitizeSessionName(name);
    auto path = sessionsDir() / (clean + ".json");
    std::ifstream f(path);
    if (!f) {
        if (notify) Notification::create("Session not found", NotificationIcon::Warning, 1.8f)->show();
        return false;
    }
    std::stringstream buf; buf << f.rdbuf();
    auto parsed = matjson::parse(buf.str());
    if (parsed.isErr()) return false;
    auto root = parsed.unwrap();
    if (!root.isObject() || !root.contains("clicks") || !root["clicks"].isArray()) return false;
    int added = 0;
    for (auto const& item : root["clicks"].asArray().unwrap()) {
        WindowResult r = parseResult(item);
        bool duplicate = false;
        for (auto const& existing : m_results) {
            if (existing.frame == r.frame && existing.player2 == r.player2 &&
                std::abs(existing.pressWindow - r.pressWindow) < 1e-6) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            m_results.push_back(r);
            ++added;
        }
    }
    std::stable_sort(m_results.begin(), m_results.end(), [](WindowResult const& a, WindowResult const& b) {
        if (a.frame != b.frame) return a.frame < b.frame;
        return !a.player2 && b.player2;
    });
    saveResults();
    if (notify) Notification::create(fmt::format("Merged {} windows from {}", added, clean), NotificationIcon::Success, 2.0f)->show();
    return true;
}

bool Controller::exportSharePackage(bool notify) {
    try {
        auto base = saveDir() / "exports";
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#if defined(GEODE_IS_WINDOWS)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        std::string stamp = fmt::format("{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
        auto dir = base / ("share_" + stamp);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        bool ok = writeText(dir / "results.json", resultsObject(*this).dump(2));
        ok = writeText(dir / "nandl.json", nandlObject(*this).dump(2)) && ok;
        exportBreakdown(false);
        auto bd = saveDir() / "exports" / "breakdown.txt";
        if (std::filesystem::exists(bd, ec) && !ec) {
            std::filesystem::copy_file(bd, dir / "breakdown.txt", std::filesystem::copy_options::overwrite_existing, ec);
        }
        auto macroFile = MacroPlayback::macroPath();
        if (!macroFile.empty() && std::filesystem::exists(macroFile, ec) && !ec) {
            std::filesystem::copy_file(macroFile, dir / macroFile.filename(),
                std::filesystem::copy_options::overwrite_existing, ec);
        }
        std::string summary = fmt::format(
            "Window Counter share package\nMacro: {}\n{}\nWindows: {}\nAccuracy: {}\n",
            MacroPlayback::macroName().empty() ? "none" : MacroPlayback::macroName(),
            resultsSummary(), m_results.size(), accuracyMode());
        ok = writeText(dir / "summary.txt", summary) && ok;
        if (notify) {
            Notification::create(ok ? fmt::format("Share package saved: exports/{}", dir.filename().string())
                                    : "Share package export failed",
                                 ok ? NotificationIcon::Success : NotificationIcon::Error, 2.2f)->show();
        }
        return ok;
    } catch (...) {
        if (notify) Notification::create("Share package export failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::exportBreakdown(bool notify) {
    try {
        std::string out;
        out += "Window Counter breakdown\n";
        out += fmt::format("Macro: {}\n", MacroPlayback::macroName().empty() ? "none" : MacroPlayback::macroName());
        out += fmt::format("Windows: {}\n", m_results.size());
        out += fmt::format("Summary: {}\n", resultsSummary());
        out += fmt::format("Accuracy: {}\n", accuracyMode());
        int cbfSteps = 100;
        try { cbfSteps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("cbf-steps")); } catch (...) {}
        out += fmt::format("CBF Polling: {} steps/tick = {} Hz\n", cbfSteps, cbfSteps * 240);
        if (wc_precision::hasData()) {
            out += "Precision:\n";
            for (int i = 0; i < wc_precision::kMetricCount; ++i) {
                out += fmt::format("  {}: {}\n", wc_precision::metricName(i),
                                   wc_precision::formatValue(i, wc_precision::finalValue(i)));
            }
        }
        out += "\nIndividual Frame Windows:\n";
        std::map<std::string, int> grouped;
        int idx = 1;
        for (auto const& r : m_results) {
            double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
            std::string win = fw > 0 ? fmt::format("{:.3f}", fw) : std::string("?");
            grouped[win]++;
            std::string extra;
            if (r.player2) extra += " P2";
            if (r.hold) extra += " hold";
            if (r.manual) extra += " manual";
            if (r.alignVariants > 0) {
                extra += fmt::format(" align:{:.2f}..{:.2f}{}", r.alignMin, r.alignMax, r.alignCut ? "~" : "");
            }
            if (r.alignIndependent && r.suggestedWindow > 0) {
                extra += fmt::format(" suggest:{:.2f}", r.suggestedWindow);
            }
            if (!r.comment.empty()) extra += " [" + r.comment + "]";
            out += fmt::format("#{} F{} press {}f release {}f{} \n", idx++, r.frame, win,
                               r.releaseWindow > 0 ? fmt::format("{:.3f}", r.releaseWindow) : "-", extra);
        }
        out += "\nGrouped Frame Windows:\n";
        for (auto const& [win, count] : grouped) {
            out += fmt::format("  {}f: {}\n", win, count);
        }
        out += "\nOther windows (wider than highest band):\n";
        double maxBand = static_cast<double>(windowMax());
        if (wc_rows::customEnabled() && !wc_rows::presets().empty()) {
            maxBand = 0.0;
            for (auto const& p : wc_rows::presets()) maxBand = std::max(maxBand, p.maxWindow);
        }
        int wider = 0;
        for (auto const& r : m_results) {
            double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
            if (fw > maxBand) ++wider;
        }
        out += fmt::format("  {} inputs wider than {}f\n", wider, maxBand);
        auto dir = saveDir();
        std::error_code ec;
        std::filesystem::create_directories(dir / "exports", ec);
        bool ok = writeText(dir / "window_counter_breakdown.txt", out);
        ok = writeText(dir / "exports" / "breakdown.txt", out) && ok;
        if (notify) {
            Notification::create(ok ? "Breakdown saved to window_counter_breakdown.txt" : "Breakdown export failed",
                                 ok ? NotificationIcon::Success : NotificationIcon::Error, 2.0f)->show();
        }
        return ok;
    } catch (...) {
        if (notify) Notification::create("Breakdown export failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::exportScbf(std::string const& filename, bool notify) {
    try {
        std::filesystem::path path(filename);
        if (!path.is_absolute()) path = saveDir() / path;
        wc_scbf::Replay rep;
        rep.tps = 240.0;
        struct Ev { double t; std::uint64_t raw; std::uint8_t type; bool down; bool p2; double win; };
        std::vector<Ev> evs;
        for (auto const& r : m_results) {
            if (r.pressWindow > 0) {
                evs.push_back({static_cast<double>(r.frame), static_cast<std::uint64_t>(std::llround(static_cast<double>(r.frame) * 1000000.0)),
                               1, true, r.player2, r.pressWindow});
            }
            if (r.releaseWindow > 0 && r.releaseFrame >= 0) {
                evs.push_back({static_cast<double>(r.releaseFrame), static_cast<std::uint64_t>(std::llround(static_cast<double>(r.releaseFrame) * 1000000.0)),
                               1, false, r.player2, r.releaseWindow});
            }
        }
        std::stable_sort(evs.begin(), evs.end(), [](Ev const& a, Ev const& b) {
            if (a.t != b.t) return a.t < b.t;
            return a.down && !b.down;
        });
        for (auto const& e : evs) {
            wc_scbf::Action a;
            a.timeRaw = e.raw;
            a.type = e.type;
            a.flag0 = e.down;
            a.flag1 = e.p2;
            a.f2 = e.win;
            rep.actions.push_back(a);
        }
        std::string err;
        bool ok = wc_scbf::writeFile(path, rep, &err);
        if (!ok && notify) Notification::create("SCBF export failed: " + err, NotificationIcon::Error, 2.2f)->show();
        else if (notify) Notification::create(fmt::format("Exported .scbf1 ({} actions)", rep.actions.size()), NotificationIcon::Success, 2.0f)->show();
        return ok;
    } catch (...) {
        if (notify) Notification::create("SCBF export failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::importScbf(std::string const& filename, bool notify) {
    try {
        std::filesystem::path path(filename);
        if (!path.is_absolute()) path = saveDir() / path;
        wc_scbf::Replay rep;
        std::string err;
        if (!wc_scbf::parseFile(path, rep, &err)) {
            if (notify) Notification::create("SCBF import failed: " + err, NotificationIcon::Error, 2.2f)->show();
            return false;
        }
        std::vector<WindowResult> loaded;
        int lastPress[2] = {-1, -1};
        for (auto const& a : rep.actions) {
            if (a.type < 1 || a.type > 3) continue;
            int p = a.flag1 ? 1 : 0;
            int frame = static_cast<int>(std::llround(static_cast<double>(a.timeRaw) / 1000000.0));
            if (a.flag0) {
                WindowResult r;
                r.frame = frame;
                r.pressWindow = a.f2;
                r.player2 = p != 0;
                r.manual = true;
                r.comment = "scbf";
                loaded.push_back(r);
                lastPress[p] = static_cast<int>(loaded.size()) - 1;
            } else if (lastPress[p] >= 0) {
                auto& r = loaded[static_cast<std::size_t>(lastPress[p])];
                r.releaseFrame = frame;
                r.releaseWindow = a.f2;
                lastPress[p] = -1;
            } else {
                WindowResult r;
                r.frame = frame;
                r.releaseFrame = frame;
                r.releaseWindow = a.f2;
                r.player2 = p != 0;
                r.manual = true;
                r.comment = "scbf";
                loaded.push_back(r);
            }
        }
        if (loaded.empty()) {
            if (notify) Notification::create(".scbf1 has no playable actions", NotificationIcon::Warning, 2.0f)->show();
            return false;
        }
        std::stable_sort(loaded.begin(), loaded.end(), [](WindowResult const& a, WindowResult const& b) {
            return a.frame < b.frame;
        });
        m_results = std::move(loaded);
        m_loadedSession = true;
        wc_precision::markDirty();
        rebuildRingsFromResults();
        if (notify) Notification::create(fmt::format("Imported .scbf1 ({} windows)", m_results.size()), NotificationIcon::Success, 2.0f)->show();
        return true;
    } catch (...) {
        if (notify) Notification::create("SCBF import failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::exportFwc(std::string const& filename, bool notify) {
    try {
        auto dir = saveDir();
        std::filesystem::path path(filename);
        if (!path.is_absolute()) path = dir / path;
        std::error_code ec;
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream f(path, std::ios::binary);
        if (!f) {
            if (notify) Notification::create("Cannot open .fwc for export", NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        f.write("FWC2", 4);
        double fps = 240.0;
        f.write(reinterpret_cast<const char*>(&fps), sizeof(double));
        std::vector<WindowResult> list;
        for (auto const& r : m_results) {
            if (r.pressWindow > 0 || r.releaseWindow > 0) list.push_back(r);
        }
        uint32_t count = static_cast<uint32_t>(list.size());
        f.write(reinterpret_cast<const char*>(&count), sizeof(uint32_t));
        for (auto const& r : list) {
            int32_t frame = static_cast<int32_t>(r.frame);
            double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
            uint8_t flags = 1u | (r.player2 ? 2u : 0u) | (r.hold ? 4u : 0u);
            int32_t ifCount = std::max(1, r.ifCount);
            f.write(reinterpret_cast<const char*>(&frame), sizeof(int32_t));
            f.write(reinterpret_cast<const char*>(&fw), sizeof(double));
            f.write(reinterpret_cast<const char*>(&flags), sizeof(uint8_t));
            f.write(reinterpret_cast<const char*>(&ifCount), sizeof(int32_t));
        }
        bool ok = f.good();
        if (notify) {
            Notification::create(ok ? fmt::format("Exported .fwc ({} windows)", list.size()) : ".fwc export failed",
                                 ok ? NotificationIcon::Success : NotificationIcon::Error, 2.0f)->show();
        }
        return ok;
    } catch (...) {
        if (notify) Notification::create(".fwc export failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

bool Controller::importFwc(std::string const& filename, bool notify) {
    try {
        std::filesystem::path path(filename);
        if (!path.is_absolute()) path = saveDir() / path;
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            if (notify) Notification::create("No .fwc file found", NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        char magic[5] = {0};
        f.read(magic, 4);
        std::string sig(magic);
        bool legacy = sig == "FWCB";
        bool modern = sig == "FWC2";
        if (!legacy && !modern) {
            if (notify) Notification::create("Invalid .fwc signature", NotificationIcon::Error, 2.0f)->show();
            return false;
        }
        double fps = 240.0;
        f.read(reinterpret_cast<char*>(&fps), sizeof(double));
        uint32_t count = 0;
        f.read(reinterpret_cast<char*>(&count), sizeof(uint32_t));
        std::vector<WindowResult> loaded;
        loaded.reserve(std::min<uint32_t>(count, 100000));
        for (uint32_t i = 0; i < count && f; ++i) {
            int32_t frame = 0;
            double fw = 1.0;
            uint8_t flags = 0;
            int32_t ifCount = 1;
            f.read(reinterpret_cast<char*>(&frame), sizeof(int32_t));
            if (legacy) {
                int32_t legacyWin = 1;
                f.read(reinterpret_cast<char*>(&legacyWin), sizeof(int32_t));
                fw = static_cast<double>(legacyWin);
            } else {
                f.read(reinterpret_cast<char*>(&fw), sizeof(double));
            }
            f.read(reinterpret_cast<char*>(&flags), sizeof(uint8_t));
            if (!legacy) {
                f.read(reinterpret_cast<char*>(&ifCount), sizeof(int32_t));
                if (ifCount < 1) ifCount = 1;
            }
            WindowResult r;
            r.frame = frame;
            r.pressWindow = fw;
            r.releaseWindow = 0.0;
            r.player2 = (flags & 2u) != 0;
            r.hold = (flags & 4u) != 0;
            r.ifCount = ifCount;
            r.manual = true;
            r.comment = "fwc";
            loaded.push_back(r);
        }
        if (loaded.empty()) {
            if (notify) Notification::create(".fwc has no windows", NotificationIcon::Warning, 2.0f)->show();
            return false;
        }
        std::sort(loaded.begin(), loaded.end(), [](WindowResult const& a, WindowResult const& b) {
            return a.frame < b.frame;
        });
        m_results = std::move(loaded);
        m_loadedSession = true;
        rebuildRingsFromResults();
        if (notify) {
            Notification::create(fmt::format("Imported .fwc ({} windows)", m_results.size()),
                                 NotificationIcon::Success, 2.0f)->show();
        }
        return true;
    } catch (...) {
        if (notify) Notification::create(".fwc import failed", NotificationIcon::Error, 2.0f)->show();
        return false;
    }
}

}
