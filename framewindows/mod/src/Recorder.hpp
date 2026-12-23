#pragma once
#include "Macro.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace MacroRecorder {
    void reset();
    void start();
    void stop();
    void onReset();
    void onPracticeReset(int frame);
    void onFullRestart();
    bool recording();
    bool hasRecording();
    void record(int frame, bool down, int button, bool player2);
    void recordFrameFix(int frame, PlayerObject* p1, PlayerObject* p2);
    std::vector<MacroFrameFix> const& fixes();
    void setFixes(std::vector<MacroFrameFix> const& fixes);
    std::size_t count();
    std::vector<MacroInput> const& inputs();
    bool save(std::filesystem::path const& path, std::string* error = nullptr);
    bool saveDefault(std::string* error = nullptr);
    std::string defaultPath();
}
