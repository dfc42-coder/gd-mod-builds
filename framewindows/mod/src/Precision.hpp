#pragma once
#include "Types.hpp"
#include <array>
#include <string>
#include <vector>

namespace frame_windows { struct WindowResult; }

namespace wc_precision {

constexpr int kMetricCount = 8;
inline const char* metricName(int idx) {
    switch (idx) {
        case 0: return "Base L*";
        case 1: return "Nerve L*";
        case 2: return "Fatigue L*";
        case 3: return "CPS L*";
        case 4: return "Nerve+Fatigue";
        case 5: return "Nerve+CPS";
        case 6: return "Fatigue+CPS";
        case 7: return "Nerve+Fatigue+CPS";
        default: return "L*";
    }
}

struct Params {
    double fps = 240.0;
    double respawnTime = 0.0;
    double targetTime = 86400.0;
    double kT = 0.0016520833717346;
    double kU = 0.0002727763242154;
    double kC = 0.2784421686721826;
    std::array<bool, kMetricCount> show = {true, false, false, false, false, false, false, false};
};

void load();
void save();
Params& params();
bool show(int metric);
void setShow(int metric, bool value);
void toggleShow(int metric);
void resetDefaults();

void markDirty();
void start(std::vector<frame_windows::WindowResult> const& results);
void cancel();
bool calculating();
float progress();
bool dirty();
bool hasData();
double finalValue(int metric);
std::array<bool, kMetricCount> valuesAtFrame(int frame, std::array<double, kMetricCount>& out);
std::string formatValue(int metric, double value);

}
