#pragma once
#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <vector>

namespace frame_windows { struct WindowResult; }

struct MacroFrameFix {
    int frame = 0;
    float p1x = 0.f, p1y = 0.f, p1vy = 0.f, p1r = 0.f;
    float p2x = 0.f, p2y = 0.f, p2vy = 0.f, p2r = 0.f;
};

struct MacroInput {
    int frame = 0;
    int button = 1;
    bool down = false;
    bool player2 = false;
};

namespace MacroPlayback {
    enum class RunVerdict { None, Running, OK, DiedAtFrame, NeverReachedEnd };
    std::string currentLevelHash();
    bool loadFile(std::filesystem::path const& path, std::string* error = nullptr);
    bool loadLatest(std::string* error = nullptr);
    bool hasMacro();
    std::string macroName();
    std::filesystem::path macroPath();
    std::size_t macroCount();
    bool playing();
    bool activeAttempt();
    void start();
    void stop();
    void tick(GJBaseGameLayer* layer);
    bool normalizeWithResults(std::vector<frame_windows::WindowResult> const& results, std::string* error = nullptr);
    void maybeAutoNormalize(std::vector<frame_windows::WindowResult> const& results);
    void resetAutoAlignment();
    bool shouldAutoAlign();
    RunVerdict runVerdict();
    int verdictFrame();
    bool applyInputs(std::vector<MacroInput> const& inputs, std::string* error = nullptr);
    bool saveGdr2(std::vector<MacroInput> const& inputs, std::filesystem::path const& path, std::string* error = nullptr);
    bool mergeFileInto(std::vector<MacroInput>& base, std::filesystem::path const& path, std::string* error = nullptr);
    std::vector<std::filesystem::path> findMacroFiles();
    std::vector<MacroInput> inputsSnapshot();
    std::vector<MacroFrameFix> frameFixesSnapshot();
}
