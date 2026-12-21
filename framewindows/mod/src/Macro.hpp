#pragma once
#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <vector>

struct MacroInput {
    int frame = 0;
    int button = 1;
    bool down = false;
    bool player2 = false;
};

namespace MacroPlayback {
    bool loadFile(std::filesystem::path const& path, std::string* error = nullptr);
    bool loadLatest(std::string* error = nullptr);
    bool hasMacro();
    std::string macroName();
    std::size_t macroCount();
    bool playing();
    void start();
    void stop();
    void tick(GJBaseGameLayer* layer);
    bool normalizeWithResults(std::vector<struct WindowResult> const& results, std::string* error = nullptr);
    std::vector<std::filesystem::path> findMacroFiles();
}
