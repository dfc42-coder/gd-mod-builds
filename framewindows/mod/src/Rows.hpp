#pragma once
#include <Geode/Geode.hpp>
#include <string>
#include <vector>

struct CounterRowPreset {
    int id = 0;
    std::string label;
    double minWindow = 1.0;
    double maxWindow = 1.0;
    cocos2d::ccColor3B color{255, 255, 255};
    int shape = 0;
    std::string audioPath;
    bool showInHud = true;
};

namespace wc_rows {
    void load();
    void save();
    bool customEnabled();
    void setCustomEnabled(bool enabled);
    std::vector<CounterRowPreset>& presets();
    void resetDefaults();
    void addPreset(double minW = 1.0, double maxW = 1.0);
    void removePreset(std::size_t index);
    bool colorFor(double windowFrames, cocos2d::ccColor3B& out);
    std::string audioFor(double windowFrames);
    int shapeFor(double windowFrames);
    std::string shapeName(int shape);
    std::string resolveAudioPath(std::string const& path);
}
