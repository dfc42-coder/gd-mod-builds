#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace wc_scbf {
struct Action {
    std::uint64_t timeRaw = 0;
    std::uint8_t type = 1;
    bool flag0 = false; // down / bit0
    bool flag1 = false; // player2 / bit1
    std::uint64_t payload = 0;
    double f1 = 240.0;
    double f2 = 0.0;
};

struct Replay {
    double tps = 240.0;
    std::uint16_t flags = 0;
    std::vector<Action> actions;
};

bool parseFile(std::filesystem::path const& path, Replay& out, std::string* error = nullptr);
bool writeFile(std::filesystem::path const& path, Replay const& replay, std::string* error = nullptr);
}
