#include <Level.hpp>
#include <Player.hpp>
#include <Vehicle.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

static std::string readAll(std::string const& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: gdsim-cli <level.txt> <inputs> [max_frames] [trace]\n";
        return 2;
    }
    std::string levelPath = argv[1];
    std::string inputsArg = argv[2];
    int maxFrames = argc > 3 ? std::stoi(argv[3]) : -1;
    bool trace = argc > 4 && std::string(argv[4]) == "trace";

    std::string levelString = (argv[1][0] == '@') ? readAll(levelPath.substr(1)) : readAll(levelPath);
    std::string inputs = (inputsArg.size() > 0 && inputsArg[0] == '@') ? readAll(inputsArg.substr(1)) : inputsArg;

    Level lvl(levelString);
    int frames = maxFrames > 0 ? std::min<int>(maxFrames, (int)inputs.size()) : (int)inputs.size();
    bool dead = false;
    int i = 0;
    for (; i < frames; ++i) {
        bool press = inputs[i] == '1';
        Player& p = lvl.runFrame(press);
        dead = p.dead;
        if (trace) {
            std::cout << "{\"frame\":" << (i+1) << ",\"press\":" << (press ? "true" : "false")
                      << ",\"x\":" << p.pos.x << ",\"y\":" << p.pos.y
                      << ",\"vy\":" << p.velocity << ",\"dead\":" << (p.dead ? "true" : "false") << "}\n";
        }
        if (dead) break;
    }
    Player const& p = lvl.latestState();
    std::cout << "{\"ok\":true,\"frames\":" << (dead ? i+1 : i) << ",\"dead\":" << (dead ? "true" : "false")
              << ",\"x\":" << p.pos.x << ",\"y\":" << p.pos.y << ",\"vy\":" << p.velocity
              << ",\"speed\":\"" << (p.vehicle.type == VehicleType::Cube ? "cube" :
                                      p.vehicle.type == VehicleType::Ship ? "ship" :
                                      p.vehicle.type == VehicleType::Ball ? "ball" :
                                      p.vehicle.type == VehicleType::Ufo ? "ufo" :
                                      p.vehicle.type == VehicleType::Wave ? "wave" : "other")
              << "\",\"speedIdx\":" << p.speed << ",\"levelLength\":" << lvl.length
              << ",\"objects\":" << lvl.objectCount << "}\n";
    return 0;
}
