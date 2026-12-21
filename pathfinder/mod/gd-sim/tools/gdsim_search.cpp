#include <Level.hpp>
#include <Player.hpp>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

struct Level2 : public Level {
    bool press = false;
    float highestY = 0;
    Level2(std::string const& lvlString) : Level(lvlString) {
        for (auto& i : sections) for (auto& j : i) highestY = std::max(highestY, j->pos.y);
    }
};

static int tryInputs(Level2& lvl, std::set<uint16_t> inputs) {
    auto frame = lvl.currentFrame();
    auto press_before = lvl.press;
    while (!inputs.empty() && !lvl.gameStates.back().dead) {
        if (inputs.contains(lvl.currentFrame())) {
            lvl.press = !lvl.press;
            inputs.erase(lvl.currentFrame());
        }
        lvl.runFrame(lvl.press);
    }
    int final = lvl.currentFrame();
    float lastY = lvl.latestState().pos.y;
    lvl.rollback(frame);
    lvl.press = press_before;
    if (lastY > 1300 || lastY < 0) return 0;
    return final;
}

struct Result {
    bool success = false;
    std::vector<std::pair<int,bool>> events;
    double percent = 0.0;
    int frames = 0;
};

static Result search(std::string const& lvlString, double timeoutSec) {
    Level2 lvl(lvlString);
    std::mt19937 rng(12345);
    std::uniform_int_distribution<int> dist(0, 999);
    int trueBest = 0, fail = 1, numAway = 1000;
    Level2 lvlBest = lvl;
    auto t0 = std::chrono::steady_clock::now();
    while (lvl.gameStates.back().pos.x < lvl.length) {
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > timeoutSec) break;
        auto frame = lvl.currentFrame();
        std::set<uint16_t> bestInputs;
        int bestFrame = frame;
        constexpr int iterations = 300;
        for (int i = 0; i < iterations; i++) {
            std::set<uint16_t> inputs;
            for (int j = 0; j < 30; j++) inputs.insert(frame + dist(rng));
            int nf = tryInputs(lvl, inputs);
            if (nf > bestFrame) {
                bestFrame = nf; bestInputs = inputs;
                if (bestFrame - frame > 500 && fail < 1000) break;
            }
        }
        if (bestFrame == frame) {
            lvl.rollback(std::max(std::max(frame - fail, trueBest - numAway), 1));
            fail += 5;
            if (fail > numAway + 1000) {
                numAway += 1000; fail = 1;
                if (numAway > 10000) { numAway = 1000; trueBest = 0; lvl.rollback(1); }
            } else if (fail > 100) fail += 50;
        } else {
            for (int i = frame; i < bestFrame - (bestFrame - frame) / 1.5; ++i) {
                if (bestInputs.contains(i)) lvl.press = !lvl.press;
                lvl.runFrame(lvl.press);
            }
        }
        if (lvl.currentFrame() > trueBest) { trueBest = lvl.currentFrame(); fail = 0; numAway = 1000; }
        if (lvl.currentFrame() > lvlBest.currentFrame()) lvlBest = lvl;
    }
    Result res;
    res.percent = lvlBest.length > 0 ? std::min(100.0, (double)lvlBest.latestState().pos.x / lvlBest.length * 100.0) : 100.0;
    res.frames = lvlBest.currentFrame();
    res.success = lvlBest.latestState().pos.x >= lvlBest.length && !lvlBest.latestState().dead;
    bool last = false;
    for (auto& st : lvlBest.gameStates) {
        if (st.frame > 1 && st.button != st.prevPlayer().button) {
            res.events.push_back({(int)st.frame, st.button});
        }
    }
    return res;
}

static std::string readAll(std::string const& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "usage: gdsim-search <level.txt> [timeout_seconds]\n"; return 2; }
    double timeout = argc > 2 ? std::stod(argv[2]) : 10.0;
    std::string levelString = readAll(argv[1]);
    Result r = search(levelString, timeout);
    std::cout << "{\"ok\":true,\"success\":" << (r.success ? "true" : "false")
              << ",\"percent\":" << r.percent << ",\"frames\":" << r.frames << ",\"events\":[";
    for (size_t i = 0; i < r.events.size(); ++i) {
        if (i) std::cout << ",";
        std::cout << "[" << r.events[i].first << "," << (r.events[i].second ? "true" : "false") << "]";
    }
    std::cout << "]}\n";
    return 0;
}
