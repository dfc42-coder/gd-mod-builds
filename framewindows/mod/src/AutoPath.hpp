#pragma once
#include <Geode/Geode.hpp>

namespace AutoPath {
    void start(GJGameLevel* level, bool autoPlayAfter = false);
    void stop();
    bool running();
}
