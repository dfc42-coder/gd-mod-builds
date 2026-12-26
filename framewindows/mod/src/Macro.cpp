#include "Macro.hpp"
#include "Controller.hpp"
#include <gdr/gdr.hpp>
#include <gdr_convert.hpp>
#include <slc/slc.hpp>
#include "Scbf.hpp"
#include <matjson.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/cocos/support/zip_support/ZipUtils.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <cmath>
#include <cctype>
#include <cstring>
#include <set>
#include <span>
#include <stdexcept>

using namespace geode::prelude;
using namespace cocos2d;

namespace {
struct MyReplay : gdr::Replay<MyReplay, gdr::Input<>> {
    MyReplay() : gdr::Replay<MyReplay, gdr::Input<>>("FrameWindows", 1) {}
};

struct PlaybackState {
    bool loaded = false;
    bool playing = false;
    bool attemptActive = false;
    std::vector<MacroFrameFix> frameFixes;
    std::size_t frameFixIndex = 0;
    int lateInputs = 0;
    int totalInputs = 0;
    bool tickLogged = false;
    bool blockedLogged = false;
    bool inputLogged = false;
    int autoOffset = 0;
    int autoTriedMask = 0;
    bool autoRetryPending = false;
    int autoFixTries = 0;
    int autoFixDelay = 0;
    bool autoFixPending = false;
    int currentOffset = 0;
    MacroPlayback::RunVerdict verdict = MacroPlayback::RunVerdict::None;
    int verdictFrameValue = -1;
    std::string name;
    std::string format;
    std::string levelHash;
    std::filesystem::path path;
    std::vector<MacroInput> inputs;
    std::size_t index = 0;
    int lastFrame = -1;
};
PlaybackState g_state;

int physicsFrame(PlayLayer* layer) {
    if (!layer) return 0;
    double t = std::max(0.0, static_cast<double>(layer->m_gameState.m_levelTime));
    // Match xdBot/Pathfinder frame numbering: processCommands runs before the
    // next physics step, so the effective frame is floor(levelTime*240) + 1.
    return static_cast<int>(std::floor(t * 240.0 + 1e-7)) + 1;
}

template <typename P>
std::filesystem::path toStdPath(P const& p) {
    return std::filesystem::path(p.string());
}

std::string lowerExt(std::filesystem::path const& path) {
    auto ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

void addScanDir(std::vector<std::filesystem::path>& out, std::filesystem::path const& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || ec) return;
    for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;
        if (entry.file_size(ec) == 0 || ec) continue;
        auto ext = lowerExt(entry.path());
        static const char* kMacroExts[] = {
            ".gdr2", ".gdr", ".txt", ".json", ".cml", ".slc", ".slc2", ".slc3",
            ".ttr", ".ttr2", ".ttr3", ".ttrl", ".echo", ".tcm",
            ".re", ".re1", ".re2", ".re3", ".re4", ".xd", ".scbf1", ".flp", ".ast",
            ".brrr", ".mhr", ".replay", ".macro", ".zbf", ".xbot", ".rsh", ".kd", ".ddhor", ".wav"
        };
        bool known = false;
        for (auto* e : kMacroExts) {
            if (ext == e) { known = true; break; }
        }
        auto fname = entry.path().filename().string();
        if (fname.rfind("window_counter_", 0) == 0) known = false;
        if (fname.rfind("share_", 0) == 0 || fname == "render.json" ||
            fname == "results.json" || fname == "nandl.json" ||
            fname == "settings.json" || fname == "breakdown.txt") known = false;
        if (known) out.push_back(entry.path());
    }
}

void normalizeInputs(std::vector<MacroInput>& inputs) {
    std::stable_sort(inputs.begin(), inputs.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    // Ensure every press has a matching release so imported formats that store
    // only click edges remain playable (best-effort, 1-frame tap).
    std::vector<MacroInput> out;
    out.reserve(inputs.size() + 8);
    bool held[2][4] = {};
    for (auto const& in : inputs) {
        if (in.frame < 0) continue;
        int p = in.player2 ? 1 : 0;
        int b = std::clamp(in.button <= 0 ? 1 : in.button, 1, 3);
        if (in.down) {
            if (held[p][b]) continue;
            held[p][b] = true;
            out.push_back(in);
        } else {
            if (!held[p][b]) continue;
            held[p][b] = false;
            out.push_back(in);
        }
    }
    for (int p = 0; p < 2; ++p) {
        for (int b = 1; b <= 3; ++b) {
            if (!held[p][b]) continue;
            int lastFrame = 0;
            for (auto const& x : out) {
                if ((x.player2 ? 1 : 0) == p && std::clamp(x.button <= 0 ? 1 : x.button, 1, 3) == b) {
                    lastFrame = std::max(lastFrame, x.frame);
                }
            }
            MacroInput rel;
            rel.frame = lastFrame + 1;
            rel.button = b;
            rel.down = false;
            rel.player2 = p != 0;
            out.push_back(rel);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    inputs = std::move(out);
}

void addScaled(std::vector<MacroInput>& out, int frame, bool down, bool player2, int button, double fps) {
    if (fps <= 0.0) fps = 240.0;
    const double scale = 240.0 / fps;
    MacroInput in;
    in.frame = std::max(0, static_cast<int>(std::llround(static_cast<double>(frame) * scale)));
    in.down = down;
    in.player2 = player2;
    in.button = button > 0 ? button : 1;
    out.push_back(in);
}

bool parseText(std::filesystem::path const& path, std::vector<MacroInput>& out) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    int lineNo = 0;
    while (std::getline(f, line)) {
        ++lineNo;
        std::string trimmed = line;
        while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t' || trimmed.front() == '\r')) trimmed.erase(trimmed.begin());
        if (trimmed.empty() || trimmed[0] == '#') continue;
        bool hasAlpha = false;
        for (unsigned char c : trimmed) {
            if (std::isalpha(c) || c == '=' || c == ':' || c == '[' || c == '{') { hasAlpha = true; break; }
        }
        if (hasAlpha) continue;
        std::replace(trimmed.begin(), trimmed.end(), ',', ' ');
        std::replace(trimmed.begin(), trimmed.end(), ';', ' ');
        std::istringstream ss(trimmed);
        std::vector<int> nums;
        int v = 0;
        while (ss >> v) nums.push_back(v);
        if (nums.size() == 1) continue; // header/tick-rate line
        if (nums.size() < 2) continue;
        MacroInput in;
        in.frame = std::max(0, nums[0]);
        in.button = 1;
        in.player2 = false;
        if (nums.size() >= 4) {
            in.button = nums[1] > 0 ? nums[1] : 1;
            in.down = nums[2] != 0;
            in.player2 = nums[3] != 0;
        } else if (nums.size() == 3) {
            in.down = nums[1] != 0;
            in.player2 = nums[2] != 0;
        } else {
            in.down = nums[1] != 0;
        }
        out.push_back(in);
    }
    normalizeInputs(out);
    return !out.empty();
}

bool parseWav(std::filesystem::path const& path, std::vector<MacroInput>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    auto size = static_cast<std::size_t>(f.tellg());
    f.seekg(0, std::ios::beg);
    if (size < 44) return false;
    std::vector<uint8_t> buf(size);
    if (!f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size))) return false;
    if (std::memcmp(buf.data(), "RIFF", 4) != 0 || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) return false;
    uint16_t format = 1, channels = 1, bits = 16;
    uint32_t sampleRate = 44100;
    const uint8_t* dataPtr = nullptr;
    size_t dataSize = 0;
    size_t pos = 12;
    auto readU16 = [&](size_t off) -> uint16_t {
        if (off + 2 > buf.size()) return 0;
        return static_cast<uint16_t>(buf[off] | (buf[off + 1] << 8));
    };
    auto readU32 = [&](size_t off) -> uint32_t {
        if (off + 4 > buf.size()) return 0;
        return static_cast<uint32_t>(buf[off]) | (static_cast<uint32_t>(buf[off + 1]) << 8) |
               (static_cast<uint32_t>(buf[off + 2]) << 16) | (static_cast<uint32_t>(buf[off + 3]) << 24);
    };
    while (pos + 8 <= buf.size()) {
        std::string id(reinterpret_cast<char*>(buf.data() + pos), 4);
        uint32_t chunkSize = readU32(pos + 4);
        size_t dataStart = pos + 8;
        if (id == "fmt " && dataStart + 16 <= buf.size()) {
            format = readU16(dataStart);
            channels = std::max<uint16_t>(1, readU16(dataStart + 2));
            sampleRate = std::max<uint32_t>(1, readU32(dataStart + 4));
            bits = readU16(dataStart + 14);
        } else if (id == "data") {
            dataPtr = buf.data() + dataStart;
            dataSize = std::min<size_t>(chunkSize, buf.size() - dataStart);
            break;
        }
        pos = dataStart + chunkSize + (chunkSize & 1u);
    }
    if (!dataPtr || dataSize == 0 || (bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
        (format != 1 && format != 3)) return false;
    const size_t bytesPerSample = bits / 8;
    const size_t frameStride = bytesPerSample * channels;
    if (frameStride == 0) return false;
    const size_t sampleFrames = dataSize / frameStride;
    auto sampleAt = [&](size_t frameIdx) -> double {
        size_t off = frameIdx * frameStride;
        if (off + bytesPerSample > dataSize) return 0.0;
        if (bits == 8) return (static_cast<int>(dataPtr[off]) - 128) / 128.0;
        int32_t acc = 0;
        for (size_t c = 0; c < channels; ++c) {
            size_t o = off + c * bytesPerSample;
            int32_t v = 0;
            if (bytesPerSample == 2) {
                v = static_cast<int16_t>(dataPtr[o] | (dataPtr[o + 1] << 8));
            } else if (bytesPerSample == 3) {
                v = dataPtr[o] | (dataPtr[o + 1] << 8) | (dataPtr[o + 2] << 16);
                if (v & 0x800000) v |= ~0xFFFFFF;
            } else {
                v = static_cast<int32_t>(static_cast<uint32_t>(dataPtr[o]) |
                    (static_cast<uint32_t>(dataPtr[o + 1]) << 8) |
                    (static_cast<uint32_t>(dataPtr[o + 2]) << 16) |
                    (static_cast<uint32_t>(dataPtr[o + 3]) << 24));
            }
            acc += v;
        }
        double denom = bytesPerSample == 2 ? 32768.0 : (bytesPerSample == 3 ? 8388608.0 : (bytesPerSample == 4 ? 2147483648.0 : 128.0));
        return (acc / static_cast<double>(channels)) / denom;
    };
    double peak = 0.0;
    for (size_t i = 0; i < sampleFrames; ++i) peak = std::max(peak, std::abs(sampleAt(i)));
    if (peak < 0.02) return false;
    double threshold = peak * 0.20;
    double minGapSec = 0.045;
    double lastClickSec = -1.0;
    for (size_t i = 0; i < sampleFrames; ++i) {
        if (std::abs(sampleAt(i)) < threshold) continue;
        double t = static_cast<double>(i) / static_cast<double>(sampleRate);
        if (lastClickSec >= 0.0 && t - lastClickSec < minGapSec) continue;
        lastClickSec = t;
        int frame = std::max(0, static_cast<int>(std::llround(t * 240.0)));
        MacroInput press;
        press.frame = frame;
        press.button = 1;
        press.down = true;
        press.player2 = false;
        out.push_back(press);
        MacroInput release = press;
        release.frame = frame + 1;
        release.down = false;
        out.push_back(release);
    }
    normalizeInputs(out);
    return !out.empty();
}

// ---------------------------------------------------------------------------
// Self-contained CML reader (adapted from framecounter/IO/CmlParser).
// ---------------------------------------------------------------------------
struct CmlAction {
    int frame = 0;
    bool player2 = false;
    bool down = false;
};

static bool decompressGzip(const uint8_t* compressedData, size_t compressedSize,
                           std::vector<uint8_t>& outBuffer) {
    unsigned char* decompressedBuf = nullptr;
    auto len = cocos2d::ZipUtils::ccInflateMemory(
        const_cast<unsigned char*>(compressedData),
        static_cast<unsigned int>(compressedSize), &decompressedBuf);
    if (len <= 0 || !decompressedBuf) {
        if (decompressedBuf) free(decompressedBuf);
        return false;
    }
    outBuffer.assign(decompressedBuf, decompressedBuf + len);
    free(decompressedBuf);
    return true;
}

class CmlReader {
public:
    const uint8_t* data;
    size_t size;
    size_t pos;
    bool encodedStrings;
    CmlReader(const uint8_t* d, size_t s, bool enc, size_t p = 0)
        : data(d), size(s), pos(p), encodedStrings(enc) {}

    uint8_t readU8() {
        if (pos >= size) throw std::runtime_error("Unexpected EOF reading CML byte");
        return data[pos++];
    }
    bool readBool() { return readU8() != 0; }
    float readF32() {
        if (pos + 4 > size) throw std::runtime_error("Unexpected EOF reading CML f32");
        uint32_t val = static_cast<uint32_t>(data[pos]) |
            (static_cast<uint32_t>(data[pos + 1]) << 8) |
            (static_cast<uint32_t>(data[pos + 2]) << 16) |
            (static_cast<uint32_t>(data[pos + 3]) << 24);
        pos += 4;
        float f = 0.f;
        std::memcpy(&f, &val, sizeof(float));
        return f;
    }
    uint64_t readVarU64() {
        uint64_t value = 0;
        uint32_t shift = 0;
        while (true) {
            if (shift > 63) throw std::runtime_error("CML varint is too long");
            uint8_t byte = readU8();
            value |= static_cast<uint64_t>(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) return value;
            shift += 7;
        }
    }
    int64_t readVarI64() {
        uint64_t value = readVarU64();
        return static_cast<int64_t>((value >> 1) ^ (-(static_cast<int64_t>(value & 1))));
    }
    static uint8_t stringKey(size_t index) {
        uint64_t i = static_cast<uint64_t>(index);
        return static_cast<uint8_t>((i * 0x3d + 0xa7 + ((i >> 1) * 0x11)) & 0xff);
    }
    std::string readString() {
        size_t len = static_cast<size_t>(readVarU64());
        if (pos + len > size) throw std::runtime_error("Unexpected EOF reading CML string");
        std::string s;
        s.resize(len);
        for (size_t i = 0; i < len; ++i) {
            uint8_t b = data[pos + i];
            if (encodedStrings) b ^= stringKey(i);
            s[i] = static_cast<char>(b);
        }
        pos += len;
        return s;
    }
};

class CmlBitReader {
public:
    const uint8_t* data;
    size_t size;
    size_t pos;
    uint8_t buf;
    uint32_t bitsLeft;
    bool encodedStrings;
    CmlBitReader(const uint8_t* d, size_t s, bool enc)
        : data(d), size(s), pos(0), buf(0), bitsLeft(0), encodedStrings(enc) {}

    bool readBit() {
        if (bitsLeft == 0) {
            if (pos >= size) throw std::runtime_error("Unexpected EOF reading CML v7 bit");
            buf = data[pos++];
            bitsLeft = 8;
        }
        bitsLeft--;
        return ((buf >> bitsLeft) & 1) == 1;
    }
    uint64_t readBits(uint32_t count) {
        uint64_t value = 0;
        for (uint32_t i = 0; i < count; ++i) value = (value << 1) | (readBit() ? 1ULL : 0ULL);
        return value;
    }
    uint8_t readByte() { return static_cast<uint8_t>(readBits(8)); }
    float readF32() {
        uint32_t bits = static_cast<uint32_t>(readBits(32));
        float f = 0.f;
        std::memcpy(&f, &bits, sizeof(float));
        return f;
    }
    uint64_t readVarU64() {
        uint64_t value = 0;
        uint32_t shift = 0;
        while (true) {
            bool cont = readBit();
            uint64_t chunk = readBits(7);
            value |= chunk << shift;
            shift += 7;
            if (!cont) return value;
            if (shift >= 64) throw std::runtime_error("CML v7 varint is too long");
        }
    }
    int64_t readVarI64() {
        uint64_t value = readVarU64();
        return static_cast<int64_t>((value >> 1) ^ (-(static_cast<int64_t>(value & 1))));
    }
    static uint8_t stringKey(size_t index) {
        uint64_t i = static_cast<uint64_t>(index);
        return static_cast<uint8_t>((i * 0x3d + 0xa7 + ((i >> 1) * 0x11)) & 0xff);
    }
    std::string readString() {
        size_t len = static_cast<size_t>(readVarU64());
        std::string s;
        s.reserve(len);
        for (size_t i = 0; i < len; ++i) {
            uint8_t byte = readByte();
            if (encodedStrings) byte ^= stringKey(i);
            s.push_back(static_cast<char>(byte));
        }
        return s;
    }
};

static void parseCmlV1toV6(CmlReader& cml, uint64_t version,
                           std::vector<CmlAction>& actions, double& fps, bool& hasFps) {
    (void)cml.readString(); // author
    (void)cml.readString(); // description
    (void)cml.readF32(); // accuracy
    (void)cml.readF32(); // duration
    (void)cml.readF32(); // speedhack
    float f = cml.readF32();
    if (f > 0.f) { fps = f; hasFps = true; }
    (void)cml.readVarI64();
    (void)cml.readVarI64();
    (void)cml.readBool();
    (void)cml.readVarI64();
    (void)cml.readString();
    (void)cml.readString();
    (void)cml.readVarU64();
    (void)cml.readString();
    size_t inputCount = static_cast<size_t>(cml.readVarU64());
    actions.reserve(actions.size() + inputCount);
    int64_t frame = 0;
    for (size_t i = 0; i < inputCount; ++i) {
        frame += cml.readVarI64();
        if (frame < 0) throw std::runtime_error("CML input frame became negative");
        uint8_t flags = cml.readU8();
        bool isHold = (flags & 0x01) != 0;
        bool isPlayer2 = (flags & 0x02) != 0;
        int32_t actual = (version >= 5 && version <= 6)
            ? static_cast<int32_t>(frame / 1000000)
            : static_cast<int32_t>(frame);
        actions.push_back({actual, isPlayer2, isHold});
    }
}

static void parseCmlV7(const std::vector<uint8_t>& data, bool encoded,
                       std::vector<CmlAction>& actions, double& fps, bool& hasFps) {
    constexpr int64_t kSubtickScale = 1000000;
    CmlBitReader bits(data.data(), data.size(), encoded);
    (void)bits.readString();
    (void)bits.readString();
    (void)bits.readF32();
    (void)bits.readF32();
    (void)bits.readF32();
    float f = bits.readF32();
    if (f > 0.f) { fps = f; hasFps = true; }
    (void)bits.readVarI64();
    (void)bits.readVarI64();
    (void)bits.readBit();
    (void)bits.readVarI64();
    (void)bits.readString();
    (void)bits.readString();
    (void)bits.readVarU64();
    (void)bits.readString();
    size_t inputCount = static_cast<size_t>(bits.readVarU64());
    actions.reserve(actions.size() + inputCount);
    int64_t subtick = 0;
    for (size_t i = 0; i < inputCount; ++i) {
        int64_t delta = bits.readBit() ? kSubtickScale : bits.readVarI64();
        subtick = static_cast<int64_t>(static_cast<uint64_t>(subtick) + static_cast<uint64_t>(delta));
        int64_t s = std::max<int64_t>(0, subtick);
        int32_t frame = static_cast<int32_t>(s / kSubtickScale);
        uint8_t flags = bits.readByte();
        actions.push_back({frame, (flags & 0x02) != 0, (flags & 0x01) != 0});
    }
}

bool parseCml(std::filesystem::path const& path, std::vector<MacroInput>& out, double& fps) {
    std::ifstream file(path.string(), std::ios::binary);
    if (!file) return false;
    file.seekg(0, std::ios::end);
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    if (size <= 0) return false;
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(data.data()), size)) return false;
    if (data.size() < 4) return false;
    bool encoded = false;
    if (data[0] == 0xd7 && data[1] == 0x8a && data[2] == 0x3e && data[3] == 0x91) encoded = true;
    else if (!(data[0] == 'C' && data[1] == 'M' && data[2] == 'L' && data[3] == '\0')) return false;

    CmlReader reader(data.data(), data.size(), encoded, 4);
    uint64_t version = reader.readVarU64();
    if (!((version >= 1 && version <= 3) || (version >= 5 && version <= 7))) return false;
    std::vector<CmlAction> actions;
    double parsedFps = 240.0;
    bool hasFps = false;
    if (version >= 5 && version <= 7) {
        (void)reader.readVarU64(); // decompressed size
        if (reader.pos > data.size()) return false;
        std::vector<uint8_t> decompressed;
        if (!decompressGzip(data.data() + reader.pos, data.size() - reader.pos, decompressed)) return false;
        if (version == 7) {
            parseCmlV7(decompressed, encoded, actions, parsedFps, hasFps);
        } else {
            CmlReader dr(decompressed.data(), decompressed.size(), encoded, 0);
            parseCmlV1toV6(dr, version, actions, parsedFps, hasFps);
        }
    } else {
        parseCmlV1toV6(reader, version, actions, parsedFps, hasFps);
    }
    fps = hasFps ? parsedFps : 240.0;
    for (auto const& a : actions) addScaled(out, a.frame, a.down, a.player2, 1, fps);
    normalizeInputs(out);
    return !out.empty();
}
}

namespace MacroPlayback {

std::string currentLevelHash() {
    auto* pl = PlayLayer::get();
    if (!pl || !pl->m_level || pl->m_level->m_levelString.empty()) return "";
    std::string const& raw = pl->m_level->m_levelString;
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : raw) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return fmt::format("{:016x}", h);
}

static bool levelHashMatchesCurrent(std::string const& hash) {
    if (hash.empty()) return true;
    auto cur = currentLevelHash();
    return cur.empty() || cur == hash;
}

std::vector<std::filesystem::path> findMacroFiles() {
    std::vector<std::filesystem::path> out;
    auto addModDir = [&](char const* id, char const* sub = nullptr) {
        if (!Loader::get()->isModLoaded(id)) return;
        auto* mod = Loader::get()->getLoadedMod(id);
        if (!mod) return;
        std::filesystem::path dir = toStdPath(mod->getSaveDir());
        if (sub) dir /= sub;
        addScanDir(out, dir);
    };
    addScanDir(out, toStdPath(Mod::get()->getSaveDir()) / "imports");
    addScanDir(out, toStdPath(Mod::get()->getSaveDir()));
    addModDir("camila314.pathfinder");
    addModDir("camila314.pathfinder", "replays");
    addModDir("window.counter");
    addModDir("zilko.xdbot");
    addModDir("zilko.xdbot", "macros");
    addModDir("eclipse.eclipse-menu", "replays");
    addScanDir(out, "/storage/emulated/0/Geometry Dash Pathfinder Files");
    addScanDir(out, "/storage/emulated/0/Android/media/com.geode.launcher/game/macros");
    addScanDir(out, "/storage/emulated/0/Download");
    addScanDir(out, "/storage/emulated/0/Documents");
    std::error_code ec;
    std::sort(out.begin(), out.end(), [&](auto const& a, auto const& b) {
        auto ta = std::filesystem::last_write_time(a, ec);
        auto tb = std::filesystem::last_write_time(b, ec);
        if (ta != tb) return ta > tb;
        return a.filename().string() < b.filename().string();
    });
    std::set<std::string> seen;
    std::vector<std::filesystem::path> unique;
    for (auto const& p : out) {
        auto key = p.string();
        if (seen.insert(key).second) unique.push_back(p);
    }
    return unique;
}

bool loadFile(std::filesystem::path const& path, std::string* error) {
    auto oldFixes = g_state.frameFixes;
    try {
        g_state.frameFixes.clear();
        auto fail = [&](char const* msg) {
            g_state.frameFixes = std::move(oldFixes);
            if (error) *error = msg;
            return false;
        };
        g_state.frameFixIndex = 0;
        std::vector<MacroInput> inputs;
        std::string parsedLevelHash;
        auto ext = lowerExt(path);
        std::string format = ext;

        if (ext == ".txt") {
            if (!parseText(path, inputs)) {
                g_state.frameFixes = oldFixes; if (error) *error = "No valid inputs in txt";
                return false;
            }
        } else if (ext == ".json") {
            std::ifstream f(path);
            if (!f) { g_state.frameFixes = oldFixes; if (error) *error = "Cannot open json"; return false; }
            std::stringstream buf; buf << f.rdbuf();
            auto parsed = matjson::parse(buf.str());
            if (parsed.isErr()) { g_state.frameFixes = oldFixes; if (error) *error = "Invalid json"; return false; }
            auto root = parsed.unwrap();
            if (root.isObject() && root.contains("levelHash") && root["levelHash"].isString()) {
                parsedLevelHash = root["levelHash"].asString().unwrapOr("");
            }
            double fps = 240.0;
            if (root.contains("settings") && root["settings"].isObject()) {
                try {
                    auto s = root["settings"];
                    if (s.contains("gameFps")) fps = s["gameFps"].asDouble().unwrapOr(240.0);
                    else if (s.contains("fps")) fps = s["fps"].asDouble().unwrapOr(240.0);
                } catch (...) {}
            }
            if (root.contains("framerate")) fps = root["framerate"].asDouble().unwrapOr(fps);
            auto parseEventList = [&](matjson::Value const& arr, bool nanDL) {
                for (auto const& item : arr.asArray().unwrap()) {
                    if (!item.isObject()) continue;
                    MacroInput mi;
                    double frameVal = 0.0;
                    if (item.contains("frame")) frameVal = item["frame"].asDouble().unwrapOr(0.0);
                    else if (item.contains("f")) frameVal = item["f"].asDouble().unwrapOr(0.0);
                    else if (item.contains("timePosition")) frameVal = item["timePosition"].asDouble().unwrapOr(0.0);
                    else continue;
                    if (nanDL) {
                        double fw = item.contains("frameWindow") ? item["frameWindow"].asDouble().unwrapOr(1.0) : 1.0;
                        bool p2 = item.contains("isPlayer2") ? item["isPlayer2"].asBool().unwrapOr(false) : false;
                        bool hold = item.contains("isHold") ? item["isHold"].asBool().unwrapOr(false) : false;
                        double span = hold ? std::max(1.0, fw) : 1.0;
                        addScaled(inputs, static_cast<int>(std::llround(frameVal)), true, p2, 1, fps);
                        addScaled(inputs, static_cast<int>(std::llround(frameVal + span)), false, p2, 1, fps);
                        continue;
                    }
                    addScaled(inputs, static_cast<int>(std::llround(frameVal)), false, false, 1, fps);
                    auto& miRef = inputs.back();
                    if (item.contains("down")) miRef.down = item["down"].asBool().unwrapOr(false);
                    else if (item.contains("hold")) miRef.down = item["hold"].asBool().unwrapOr(false);
                    else if (item.contains("isHold")) miRef.down = item["isHold"].asBool().unwrapOr(false);
                    else if (item.contains("press")) miRef.down = item["press"].asBool().unwrapOr(true);
                    else miRef.down = true;
                    miRef.button = item.contains("button") ? item["button"].asInt().unwrapOr(1) : 1;
                    if (item.contains("player2")) miRef.player2 = item["player2"].asBool().unwrapOr(false);
                    else if (item.contains("p2")) miRef.player2 = item["p2"].asBool().unwrapOr(false);
                    else if (item.contains("isPlayer2")) miRef.player2 = item["isPlayer2"].asBool().unwrapOr(false);
                }
            };
            bool parsedAny = false;
            if (root.isArray()) {
                parseEventList(root, false);
                parsedAny = true;
            } else if (root.contains("inputs") && root["inputs"].isArray()) {
                parseEventList(root["inputs"], false);
                parsedAny = true;
            } else if (root.contains("events") && root["events"].isArray()) {
                parseEventList(root["events"], false);
                parsedAny = true;
            } else if (root.contains("actions") && root["actions"].isArray()) {
                parseEventList(root["actions"], false);
                parsedAny = true;
            } else if (root.contains("frameWindows") && root["frameWindows"].isArray()) {
                parseEventList(root["frameWindows"], true);
                parsedAny = true;
                format = "nandl-json";
            }
            if (!parsedAny) { g_state.frameFixes = oldFixes; if (error) *error = "JSON has no inputs/frameWindows array"; return false; }
            if (root.isObject() && root.contains("frameFixes") && root["frameFixes"].isArray()) {
                for (auto const& item : root["frameFixes"].asArray().unwrap()) {
                    if (!item.isObject()) continue;
                    MacroFrameFix fx;
                    fx.frame = item.contains("frame") ? item["frame"].asInt().unwrapOr(0) : 0;
                    fx.p1x = item.contains("p1x") ? static_cast<float>(item["p1x"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p1y = item.contains("p1y") ? static_cast<float>(item["p1y"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p1vy = item.contains("p1vy") ? static_cast<float>(item["p1vy"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p1r = item.contains("p1r") ? static_cast<float>(item["p1r"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p2x = item.contains("p2x") ? static_cast<float>(item["p2x"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p2y = item.contains("p2y") ? static_cast<float>(item["p2y"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p2vy = item.contains("p2vy") ? static_cast<float>(item["p2vy"].asDouble().unwrapOr(0.0)) : 0.f;
                    fx.p2r = item.contains("p2r") ? static_cast<float>(item["p2r"].asDouble().unwrapOr(0.0)) : 0.f;
                    g_state.frameFixes.push_back(fx);
                }
            }
            normalizeInputs(inputs);
        } else if (ext == ".cml") {
            double fps = 240.0;
            if (!parseCml(path, inputs, fps)) {
                g_state.frameFixes = oldFixes; if (error) *error = "Failed to parse .cml";
                return false;
            }
        } else if (ext == ".slc" || ext == ".slc2" || ext == ".slc3") {
            std::ifstream file(path.string(), std::ios::binary);
            if (!file) { g_state.frameFixes = oldFixes; if (error) *error = "Cannot open .slc"; return false; }
            auto readRes = slc::Replay<>::read(file);
            if (!readRes) { g_state.frameFixes = oldFixes; if (error) *error = "Failed to parse .slc"; return false; }
            auto replay = readRes.value();
            double fps = replay.m_meta.m_tps > 0 ? static_cast<double>(replay.m_meta.m_tps) : 240.0;
            for (const auto& atomVariant : replay.m_atoms.m_atoms) {
                if (const auto* actionAtom = std::get_if<slc::ActionAtom>(&atomVariant)) {
                    for (const auto& action : actionAtom->m_actions) {
                        if (!action.isPlayer()) continue;
                        addScaled(inputs, static_cast<int>(action.m_frame), action.m_holding,
                                  action.m_player2, 1, fps);
                    }
                }
            }
            normalizeInputs(inputs);
        } else if (ext == ".gdr2") {
            auto res = MyReplay::importData(path.string());
            if (res.isErr()) { g_state.frameFixes = oldFixes; if (error) *error = "Failed to parse gdr2"; return false; }
            auto& rep = res.unwrap();
            double fps = rep.framerate > 0.f ? rep.framerate : 240.0;
            for (auto const& in : rep.inputs) {
                addScaled(inputs, static_cast<int>(in.frame), in.down, in.player2, in.button, fps);
            }
            normalizeInputs(inputs);
        } else if (ext == ".scbf1") {
            wc_scbf::Replay rep;
            if (!wc_scbf::parseFile(path, rep, error)) {
                if (error && error->empty()) *error = "Failed to parse .scbf1";
                return false;
            }
            for (auto const& a : rep.actions) {
                if (a.type < 1 || a.type > 3) continue;
                int frame = static_cast<int>(std::llround(static_cast<double>(a.timeRaw) / 1000000.0));
                addScaled(inputs, frame, a.flag0, a.flag1, a.type, rep.tps);
            }
            normalizeInputs(inputs);
        } else if (ext == ".gdr") {
            std::ifstream f(path.string(), std::ios::binary);
            if (!f) { g_state.frameFixes = oldFixes; if (error) *error = "Cannot open .gdr"; return false; }
            f.seekg(0, std::ios::end);
            size_t size = static_cast<size_t>(f.tellg());
            f.seekg(0, std::ios::beg);
            std::vector<uint8_t> data(size);
            f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
            auto convertRes = gdr::convert<MyReplay, gdr::Input<>>(std::span<uint8_t>(data));
            if (convertRes.isErr()) { g_state.frameFixes = oldFixes; if (error) *error = "Failed to convert legacy .gdr"; return false; }
            auto rep = convertRes.unwrap();
            double fps = rep.framerate > 0.f ? rep.framerate : 240.0;
            for (auto const& in : rep.inputs) {
                addScaled(inputs, static_cast<int>(in.frame), in.down, in.player2, in.button, fps);
            }
            normalizeInputs(inputs);
        } else if (ext == ".wav") {
            if (!parseWav(path, inputs)) {
                g_state.frameFixes = oldFixes; if (error) *error = "No clicks found in wav";
                return false;
            }
        } else {
            // Best-effort sniff for other text/JSON macro formats supported by
            // other counters (.ttr/.ttr2/.ttr3/.echo/.xd/.scbf1/.flt/.ast...).
            std::ifstream bf(path, std::ios::binary);
            if (!bf) { g_state.frameFixes = oldFixes; if (error) *error = "Cannot open macro"; return false; }
            std::stringstream buf; buf << bf.rdbuf();
            std::string content = buf.str();
            if (content.empty()) { g_state.frameFixes = oldFixes; if (error) *error = "Macro is empty"; return false; }
            bool looksJson = false;
            for (unsigned char c : content) {
                if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
                looksJson = (c == '{' || c == '[');
                break;
            }
            if (looksJson) {
                auto parsed = matjson::parse(content);
                if (parsed.isOk()) {
                    auto root = parsed.unwrap();
                    bool handled = false;
                    auto parseArr = [&](matjson::Value const& arr) {
                        for (auto const& item : arr.asArray().unwrap()) {
                            if (!item.isObject()) continue;
                            int frame = 0;
                            if (item.contains("frame")) frame = item["frame"].asInt().unwrapOr(0);
                            else if (item.contains("f")) frame = item["f"].asInt().unwrapOr(0);
                            else if (item.contains("timePosition")) frame = static_cast<int>(std::llround(item["timePosition"].asDouble().unwrapOr(0.0)));
                            else continue;
                            bool down = true;
                            if (item.contains("down")) down = item["down"].asBool().unwrapOr(false);
                            else if (item.contains("hold")) down = item["hold"].asBool().unwrapOr(false);
                            else if (item.contains("isHold")) down = item["isHold"].asBool().unwrapOr(false);
                            else if (item.contains("pressed")) down = item["pressed"].asBool().unwrapOr(false);
                            bool p2 = item.contains("player2") ? item["player2"].asBool().unwrapOr(false)
                                : (item.contains("isPlayer2") ? item["isPlayer2"].asBool().unwrapOr(false) : false);
                            addScaled(inputs, frame, down, p2, 1, 240.0);
                        }
                    };
                    if (root.isArray()) { parseArr(root); handled = true; }
                    else if (root.isObject()) {
                        for (char const* key : {"inputs", "events", "actions", "inputsList", "frames", "keys", "clicks", "macro", "replay"}) {
                            if (root.contains(key) && root[key].isArray()) { parseArr(root[key]); handled = true; break; }
                        }
                        if (!handled && root.contains("data") && root["data"].isArray()) {
                            parseArr(root["data"]); handled = true;
                        }
                    }
                    if (handled) normalizeInputs(inputs);
                }
            }
            if (inputs.empty()) {
                if (!parseText(path, inputs)) {
                    g_state.frameFixes = oldFixes; if (error) *error = "Unsupported macro format"; return false;
                }
            }
            format = ext.empty() ? "text" : ext.substr(1);
        }

        if (inputs.empty()) {
            g_state.frameFixes = oldFixes; if (error) *error = "Macro is empty";
            return false;
        }
        g_state.inputs = std::move(inputs);
        g_state.frameFixIndex = 0;
        g_state.levelHash = std::move(parsedLevelHash);
        g_state.name = path.filename().string();
        g_state.format = format;
        g_state.path = path;
        g_state.loaded = true;
        g_state.playing = false;
        g_state.index = 0;
        g_state.lastFrame = -1;
        Notification::create(
            fmt::format("Macro loaded: {} ({} inputs, {})", g_state.name, g_state.inputs.size(), g_state.format),
            NotificationIcon::Success, 2.0f)->show();
        return true;
    } catch (std::exception const& e) {
        g_state.frameFixes = oldFixes; if (error) *error = e.what();
        return false;
    }
}


static bool gdr2LevelMatches(std::filesystem::path const& p, GJGameLevel* lvl, bool allowUnknown = false) {
    if (!lvl) return true;
    try {
        auto res = MyReplay::importData(p.string());
        if (res.isErr()) return false;
        auto& rep = res.unwrap();
        const bool hasMeta = !rep.levelInfo.name.empty() || rep.levelInfo.id != 0;
        if (!hasMeta) return allowUnknown;
        const std::string wantName = lvl->m_levelName;
        if (!wantName.empty() && !rep.levelInfo.name.empty() && rep.levelInfo.name == wantName) return true;
        if (lvl->m_levelID != 0 && rep.levelInfo.id != 0 && lvl->m_levelID == static_cast<int>(rep.levelInfo.id)) return true;
        return false;
    } catch (...) {
        return false;
    }
}

bool loadLatest(std::string* error) {
    auto files = findMacroFiles();
    if (files.empty()) {
        if (error) *error = "No macros found";
        return false;
    }
    GJGameLevel* curLevel = nullptr;
    if (auto* pl = PlayLayer::get()) curLevel = pl->m_level;
    auto lowExt2 = [](std::filesystem::path const& p) {
        auto e = p.extension().string();
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return e;
    };
    auto lowStr = [](std::string x) {
        std::transform(x.begin(), x.end(), x.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return x;
    };
    auto isPathfinderLatest = [&](std::filesystem::path const& p) {
        if (p.filename().string() != "latest.gdr2") return false;
        auto ps = lowStr(p.string());
        return ps.find("pathfinder") != std::string::npos || ps.find("camila314") != std::string::npos;
    };
    std::string wantName = curLevel ? curLevel->m_levelName : std::string();
    auto stemMatchesLevel = [&](std::filesystem::path const& p) {
        if (wantName.empty()) return true;
        auto stem = lowStr(p.stem().string());
        auto want = lowStr(wantName);
        return stem.find(want) != std::string::npos || want.find(stem) != std::string::npos;
    };
    auto acceptLoaded = [&](std::filesystem::path const& p) {
        if (!loadFile(p, error)) return false;
        if (levelHashMatchesCurrent(g_state.levelHash)) return true;
        if (error) *error = "Macro is from an older version of this level";
        return false;
    };
    // 1) Pathfinder latest.gdr2 with exact level metadata match.
    for (auto const& p : files) {
        if (!isPathfinderLatest(p)) continue;
        if (curLevel == nullptr || gdr2LevelMatches(p, curLevel, false)) {
            if (acceptLoaded(p)) return true;
        }
    }
    // 2) Any other gdr2 with exact level metadata match (game/macros, Eclipse, imports).
    for (auto const& p : files) {
        if (lowExt2(p) != ".gdr2" || p.filename().string() == "latest.gdr2") continue;
        bool ok = curLevel == nullptr || gdr2LevelMatches(p, curLevel, false) || stemMatchesLevel(p);
        if (ok && loadFile(p, error)) return true;
    }
    // 3) Our recorder/import macros. Prefer imports JSON whose saved level matches;
    // metadata-less imports allowed; never auto-pick normalized/derived files.
    for (auto const& p : files) {
        auto ps = p.string();
        if (lowExt2(p) != ".json" || ps.find("imports") == std::string::npos) continue;
        if (p.filename().string() == "normalized_macro.json") continue;
        bool levelOk = wantName.empty();
        if (!wantName.empty()) {
            try {
                std::ifstream f(p);
                std::stringstream buf; buf << f.rdbuf();
                auto parsed = matjson::parse(buf.str());
                if (parsed.isOk()) {
                    auto root = parsed.unwrap();
                    if (root.isObject()) {
                        if (root.contains("level") && root["level"].isString()) {
                            auto lv = root["level"].asString().unwrapOr("");
                            if (lv == wantName) levelOk = true;
                        }
                        if (!levelOk && curLevel && root.contains("levelId") && root["levelId"].isNumber()) {
                            auto lid = root["levelId"].asInt().unwrapOr(0);
                            if (lid != 0 && lid == curLevel->m_levelID) levelOk = true;
                        }
                    }
                }
            } catch (...) {}
        }
        if (!levelOk) continue;
        if (acceptLoaded(p)) return true;
    }
    // 4) Pathfinder latest.gdr2 without level metadata: only use fresh files so a
    // stale macro from another level is not auto-played on the wrong level.
    for (auto const& p : files) {
        if (!isPathfinderLatest(p)) continue;
        std::error_code ec;
        auto ft = std::filesystem::last_write_time(p, ec);
        if (ec) continue;
        auto now = std::filesystem::file_time_type::clock::now();
        auto age = std::chrono::duration_cast<std::chrono::seconds>(now - ft).count();
        if (age > 600) continue;
        if (acceptLoaded(p)) return true;
    }
    // 5) Other formats only when filename names current level.
    for (auto const& p : files) {
        auto e = lowExt2(p);
        if (e == ".gdr2" || e == ".json") continue;
        if (!stemMatchesLevel(p)) continue;
        if (e == ".gdr" || e == ".slc" || e == ".slc2" || e == ".slc3" || e == ".cml" || e == ".txt" || e == ".scbf1") {
            if (acceptLoaded(p)) return true;
        }
    }
    if (error) *error = "No macro matches this level";
    return false;
}

static int alignMatchWindow() {
    try { return std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-conv-window")), 1, 8); }
    catch (...) { return 3; }
}

static int autoAlignMaxTries() {
    try {
        int depth = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-seq-depth"));
        int convCap = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-conv-cap"));
        return std::clamp(std::max(depth, convCap), 1, 8);
    } catch (...) { return 3; }
}

static bool isAutoMacroFile() {
    return g_state.path.filename().string() == "auto_macro.json";
}

void resetAutoAlignment() {
    g_state.autoOffset = 0;
    g_state.autoTriedMask = 0;
    g_state.autoFixTries = 0;
    g_state.autoFixPending = false;
    g_state.autoFixDelay = 0;
}

bool shouldAutoAlign() {
    if (!g_state.loaded || !isAutoMacroFile()) return false;
    if (!g_state.attemptActive && !g_state.playing && !g_state.autoFixPending) return false;
    try { return Mod::get()->getSettingValue<bool>("auto-align-macro"); } catch (...) { return true; }
}

bool hasMacro() { return g_state.loaded; }
RunVerdict runVerdict() { return g_state.verdict; }
int verdictFrame() { return g_state.verdictFrameValue; }
std::string macroName() { return g_state.name; }
std::filesystem::path macroPath() { return g_state.path; }
std::vector<MacroInput> inputsSnapshot() { return g_state.inputs; }
std::vector<MacroFrameFix> frameFixesSnapshot() { return g_state.frameFixes; }
std::size_t macroCount() { return g_state.inputs.size(); }
bool playing() { return g_state.playing; }
bool activeAttempt() { return g_state.loaded && (g_state.playing || g_state.attemptActive); }

void stop() {
    g_state.attemptActive = false;
    if (g_state.verdict == RunVerdict::Running) g_state.verdict = RunVerdict::None;
    if (!g_state.playing) return;
    g_state.playing = false;
    g_state.index = 0;
    g_state.lastFrame = -1;
    g_state.lateInputs = 0;
    if (auto* pl = PlayLayer::get()) {
        if (pl->m_player1) pl->m_player1->releaseAllButtons();
        if (pl->m_player2) pl->m_player2->releaseAllButtons();
    }
    Notification::create("Macro playback stopped", NotificationIcon::Info, 1.2f)->show();
}

void start() {
    if (!g_state.loaded) {
        Notification::create("Load a macro first (Load button)", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    auto* pl = PlayLayer::get();
    if (!pl) {
        Notification::create("Enter a level first", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    if (!levelHashMatchesCurrent(g_state.levelHash)) {
        Notification::create("Macro is for an older version of this level", NotificationIcon::Warning, 2.2f)->show();
        return;
    }
    g_state.index = 0;
    g_state.lastFrame = -1;
    g_state.lateInputs = 0;
    g_state.totalInputs = static_cast<int>(g_state.inputs.size());
    g_state.frameFixIndex = 0;
    g_state.tickLogged = false;
    g_state.blockedLogged = false;
    g_state.inputLogged = false;
    g_state.currentOffset = 0;
    if (!g_state.autoRetryPending) {
        g_state.autoTriedMask = 0;
        g_state.autoOffset = isAutoMacroFile() ? Mod::get()->getSavedValue<int>("auto-macro-offset", 0) : 0;
        g_state.autoOffset = std::clamp(g_state.autoOffset, -1, 1);
    }
    g_state.autoRetryPending = false;
    g_state.autoFixPending = false;
    g_state.autoFixDelay = 0;
    g_state.playing = false;
    g_state.attemptActive = false;
    // Prepare controller state before marking playing, so clearing a stale
    // controller/layer cannot call MacroPlayback::stop() and cancel this start.
    frame_windows::Controller::get().prepareMacroPlayback(pl);
    g_state.playing = true;
    g_state.attemptActive = true;
    g_state.verdict = RunVerdict::Running;
    g_state.verdictFrameValue = -1;

    auto* scene = CCDirector::get()->getRunningScene();
    if (scene) {
        if (auto* pause = scene->getChildByType<PauseLayer>(0)) {
            pause->onResume(nullptr);
        }
    }
    pl->resetLevelFromStart();
    if (pl->m_isPaused) pl->resume();
    Notification::create(fmt::format("Playing macro: {} ({} inputs)", g_state.name, g_state.inputs.size()), NotificationIcon::Info, 2.0f)->show();
}

void retryWithOffset(int offset) {
    if (!g_state.loaded || !PlayLayer::get()) return;
    g_state.autoOffset = std::clamp(offset, -1, 1);
    g_state.autoRetryPending = true;
    start();
}

void tick(GJBaseGameLayer* base) {
    if (!g_state.loaded || !(g_state.playing || g_state.attemptActive)) return;
    auto* pl = typeinfo_cast<PlayLayer*>(base);
    auto& controller = frame_windows::Controller::get();
    if (!pl || pl != PlayLayer::get()) {
        g_state.playing = false;
        g_state.attemptActive = false;
        g_state.index = 0;
        g_state.lastFrame = -1;
        return;
    }
    if (pl->m_levelEndAnimationStarted || (pl->m_player1 && pl->m_player1->m_isDead)) {
        const bool died = pl->m_player1 && pl->m_player1->m_isDead;
        const int processed = static_cast<int>(g_state.index);
        const int total = g_state.totalInputs > 0 ? g_state.totalInputs : static_cast<int>(g_state.inputs.size());
        const bool incomplete = processed < total;
        g_state.playing = false;
        g_state.attemptActive = false;
        g_state.index = 0;
        g_state.lastFrame = -1;
        if (pl->m_player1) pl->m_player1->releaseAllButtons();
        if (pl->m_player2) pl->m_player2->releaseAllButtons();
        if (controller.previewMode()) controller.stopPreview();
        // Auto-frame alignment for generated macros: if playback dies very early,
        // automatically retry the other -1/0/+1 frame offsets before giving up.
        bool autoAlign = true;
        try { autoAlign = Mod::get()->getSettingValue<bool>("auto-align-macro"); } catch (...) {}
        if (died && autoAlign && isAutoMacroFile() && g_state.lateInputs == 0 && processed <= 12) {
            auto bit = [](int off) { return 1 << (off + 1); };
            g_state.autoTriedMask |= bit(g_state.autoOffset);
            int nextOff = 99;
            for (int candidate : {-1, 0, 1}) {
                if (candidate == g_state.autoOffset) continue;
                if (g_state.autoTriedMask & bit(candidate)) continue;
                nextOff = candidate;
                break;
            }
            if (nextOff <= 1) {
                const int retryOffset = nextOff;
                geode::queueInMainThread([retryOffset] {
                    Notification::create(fmt::format("Auto-aligning macro: retry frame offset {:+d}", retryOffset),
                                         NotificationIcon::Info, 1.8f)->show();
                    MacroPlayback::retryWithOffset(retryOffset);
                });
                return;
            }
        }
        if (died && isAutoMacroFile() && g_state.autoFixTries < autoAlignMaxTries()) {
            g_state.autoFixPending = true;
            g_state.autoFixDelay = 5;
        }
        const int frameNow = physicsFrame(pl);
        if (died) {
            g_state.verdict = RunVerdict::DiedAtFrame;
            g_state.verdictFrameValue = frameNow;
            Notification::create(fmt::format("Playback verdict: DIED_AT_FRAME_{} ({}/{} inputs, {} late)", frameNow, processed, total, g_state.lateInputs),
                                 NotificationIcon::Warning, 2.8f)->show();
        } else if (incomplete) {
            g_state.verdict = RunVerdict::NeverReachedEnd;
            g_state.verdictFrameValue = frameNow;
            Notification::create(fmt::format("Playback verdict: NEVER_REACHED_END ({}/{} inputs)", processed, total),
                                 NotificationIcon::Warning, 2.8f)->show();
        } else {
            g_state.verdict = RunVerdict::OK;
            g_state.verdictFrameValue = frameNow;
            Notification::create(fmt::format("Playback verdict: OK ({}/{} inputs)", processed, total),
                                 NotificationIcon::Success, 2.5f)->show();
        }
        return;
    }
    if (!g_state.playing) return;
    if (!controller.allowMacroPlayback(pl)) {
        if (!g_state.blockedLogged) {
            g_state.blockedLogged = true;
            Notification::create("Playback blocked: " + controller.macroPlaybackBlockReason(pl),
                                 NotificationIcon::Warning, 2.5f)->show();
        }
        return;
    }
    int cur = physicsFrame(pl);
    if (!g_state.tickLogged) {
        g_state.tickLogged = true;
        Notification::create(fmt::format("Playback active at frame {} ({} inputs)", cur, g_state.inputs.size()),
                             NotificationIcon::Info, 1.2f)->show();
    }
    if (cur < g_state.lastFrame) {
        g_state.index = 0;
        g_state.lateInputs = 0;
        g_state.frameFixIndex = 0;
    }
    g_state.lastFrame = cur;
    bool useVelFix = false;
    try { useVelFix = Mod::get()->getSettingValue<bool>("frame-fix-velocity"); } catch (...) {}
    while (g_state.frameFixIndex < g_state.frameFixes.size() &&
           g_state.frameFixes[g_state.frameFixIndex].frame <= cur) {
        auto const& fx = g_state.frameFixes[g_state.frameFixIndex++];
        if (pl->m_player1) {
            pl->m_player1->setPosition({fx.p1x, fx.p1y});
            if (fx.p1r != 0.f) pl->m_player1->setRotation(fx.p1r);
            if (useVelFix) pl->m_player1->m_yVelocity = fx.p1vy;
        }
        if (pl->m_player2) {
            pl->m_player2->setPosition({fx.p2x, fx.p2y});
            if (fx.p2r != 0.f) pl->m_player2->setRotation(fx.p2r);
            if (useVelFix) pl->m_player2->m_yVelocity = fx.p2vy;
        }
    }
    int frameOffset = 0;
    try {
        frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset"));
    } catch (...) { frameOffset = 0; }
    frameOffset = std::clamp(frameOffset, -1, 1);
    if (isAutoMacroFile()) frameOffset += g_state.autoOffset;
    int beganOff = 0, endedOff = 0;
    try {
        beganOff = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-input-began"));
        endedOff = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-input-ended"));
    } catch (...) {}
    beganOff = std::clamp(beganOff, -5, 5);
    endedOff = std::clamp(endedOff, -5, 5);
    g_state.currentOffset = frameOffset;
    while (g_state.index < g_state.inputs.size() &&
           g_state.inputs[g_state.index].frame + frameOffset + (g_state.inputs[g_state.index].down ? beganOff : endedOff) <= cur) {
        const int scheduled = g_state.inputs[g_state.index].frame + frameOffset + (g_state.inputs[g_state.index].down ? beganOff : endedOff);
        if (cur - scheduled > 3) ++g_state.lateInputs;
        auto const& in = g_state.inputs[g_state.index++];
        // GJBaseGameLayer::handleButton already applies game variable "0010";
        // pass isPlayer1 = !gdrPlayer2 without pre-flipping.
        controller.setMacroPlayingInput(true);
        pl->handleButton(in.down, in.button, !in.player2);
        controller.setMacroPlayingInput(false);
        if (!g_state.inputLogged) {
            g_state.inputLogged = true;
            Notification::create(fmt::format("Playback input {}: {} btn {} {} at frame {}",
                                 g_state.index, in.down ? "down" : "up", in.button,
                                 in.player2 ? "P2" : "P1", cur),
                                 NotificationIcon::Info, 1.5f)->show();
        }
    }
    if (g_state.index >= g_state.inputs.size()) {
        g_state.playing = false;
        g_state.attemptActive = true;
        if (isAutoMacroFile() && g_state.autoFixTries < autoAlignMaxTries()) {
            g_state.autoFixPending = true;
            g_state.autoFixDelay = 120;
        }
        if (g_state.lateInputs > 0) {
            Notification::create(fmt::format("Playback finished: {}/{} inputs ({} late — possible lag)", g_state.index, g_state.inputs.size(), g_state.lateInputs),
                                 NotificationIcon::Warning, 2.5f)->show();
        } else {
            if (isAutoMacroFile()) {
                Mod::get()->setSavedValue<int>("auto-macro-offset", g_state.autoOffset);
            }
            // Verdict remains RUNNING until the real level-end animation/complete fires.
            Notification::create(fmt::format("Playback inputs finished: {}/{} on time (align {:+d}); awaiting level end verdict...",
                                 g_state.index, g_state.inputs.size(), g_state.autoOffset),
                                 NotificationIcon::Info, 2.2f)->show();
        }
    }
}

bool saveGdr2(std::vector<MacroInput> const& inputs, std::filesystem::path const& path, std::string* error) {
    try {
        MyReplay rep;
        rep.framerate = 240.f;
        if (auto* pl = PlayLayer::get(); pl && pl->m_level) {
            rep.levelInfo.name = pl->m_level->m_levelName;
            rep.levelInfo.id = static_cast<std::uint32_t>(std::max(0, static_cast<int>(pl->m_level->m_levelID)));
        }
        rep.inputs.reserve(inputs.size());
        for (auto const& in : inputs) {
            rep.inputs.emplace_back(
                static_cast<std::uint64_t>(std::max(0, in.frame)),
                static_cast<std::uint8_t>(std::clamp(in.button <= 0 ? 1 : in.button, 1, 3)),
                in.player2,
                in.down
            );
        }
        auto res = rep.exportData(path);
        if (res.isErr()) {
            if (error) *error = res.unwrapErr();
            return false;
        }
        return true;
    } catch (std::exception const& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool applyInputs(std::vector<MacroInput> const& newInputs, std::string* error) {
    if (newInputs.empty()) {
        if (error) *error = "Macro is empty";
        return false;
    }
    auto inputs = newInputs;
    normalizeInputs(inputs);
    std::string levelName;
    int levelId = 0;
    if (auto* pl = PlayLayer::get(); pl && pl->m_level) {
        levelName = pl->m_level->m_levelName;
        levelId = pl->m_level->m_levelID;
    }
    auto arr = matjson::Value::array();
    for (auto const& in : inputs) {
        arr.push(matjson::makeObject({
            {"frame", in.frame}, {"down", in.down}, {"button", in.button}, {"player2", in.player2},
        }));
    }
    auto fixesArr = matjson::Value::array();
    for (auto const& fx : g_state.frameFixes) {
        fixesArr.push(matjson::makeObject({
            {"frame", fx.frame},
            {"p1x", fx.p1x}, {"p1y", fx.p1y}, {"p1vy", fx.p1vy}, {"p1r", fx.p1r},
            {"p2x", fx.p2x}, {"p2y", fx.p2y}, {"p2vy", fx.p2vy}, {"p2r", fx.p2r},
        }));
    }
    auto root = matjson::makeObject({
        {"format", "window-counter-macro"},
        {"version", 1},
        {"level", levelName},
        {"levelId", levelId},
        {"levelHash", currentLevelHash()},
        {"count", static_cast<int>(inputs.size())},
        {"inputs", arr},
        {"frameFixes", fixesArr},
    });
    auto saveDir = toStdPath(Mod::get()->getSaveDir());
    auto dir = saveDir / "imports";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    auto target = dir / "current_macro.json";
    std::ofstream f(target, std::ios::binary);
    if (!f) { if (error) *error = "Cannot write macro file"; return false; }
    f << root.dump(2);
    f.close();
    std::string err;
    if (!loadFile(target, &err)) {
        if (error) *error = err;
        return false;
    }
    Notification::create(fmt::format("Macro updated: {} actions ({})", inputs.size(), target.filename().string()),
                         NotificationIcon::Success, 2.0f)->show();
    return true;
}

bool mergeFileInto(std::vector<MacroInput>& base, std::filesystem::path const& path, std::string* error) {
    auto saved = g_state;
    std::string err;
    if (!loadFile(path, &err)) {
        g_state = saved;
        if (error) *error = err;
        return false;
    }
    auto other = g_state.inputs;
    g_state = saved;
    auto merged = base;
    merged.insert(merged.end(), other.begin(), other.end());
    std::stable_sort(merged.begin(), merged.end(), [](MacroInput const& a, MacroInput const& b) {
        return a.frame < b.frame;
    });
    base = std::move(merged);
    return true;
}

bool normalizeWithResults(std::vector<frame_windows::WindowResult> const& results, std::string* error) {
    if (!g_state.loaded || g_state.inputs.empty()) {
        if (error) *error = "No macro loaded";
        return false;
    }
    auto inputs = g_state.inputs;
    std::vector<bool> used(inputs.size(), false);
    std::vector<bool> matchedPress(inputs.size(), false);
    int shifted = 0;
    int frameOffset = 0;
    try { frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
    frameOffset = std::clamp(frameOffset, -1, 1);
    for (auto const& r : results) {
        // Move press toward the centre of its valid window when we have the
        // earlier/later split from the scanner (macro frames are 1-indexed).
        if (r.pressWindow > 0.0 && (r.earlierWindow > 0.0 || r.laterWindow > 0.0)) {
            int bestIdx = -1;
            int bestDist = 1000000;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (used[i] || !inputs[i].down || inputs[i].player2 != r.player2) continue;
                int d = std::abs(inputs[i].frame - (static_cast<int>(r.frame) + 1 - frameOffset));
                if (d < bestDist && d <= 2) {
                    bestDist = d;
                    bestIdx = static_cast<int>(i);
                }
            }
            if (bestIdx >= 0) {
                int delta = static_cast<int>(std::llround((r.laterWindow - r.earlierWindow) * 0.5));
                used[static_cast<std::size_t>(bestIdx)] = true;
                matchedPress[static_cast<std::size_t>(bestIdx)] = true;
                if (delta != 0) {
                    inputs[static_cast<std::size_t>(bestIdx)].frame =
                        std::max(0, inputs[static_cast<std::size_t>(bestIdx)].frame + delta);
                    ++shifted;
                }
            }
        }
        if (r.releaseWindow > 0.0 && r.releaseFrame >= 0 &&
            (r.releaseEarlier > 0.0 || r.releaseLater > 0.0)) {
            int bestIdx = -1;
            int bestDist = 1000000;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (used[i] || inputs[i].down || inputs[i].player2 != r.player2) continue;
                int d = std::abs(inputs[i].frame - (static_cast<int>(r.releaseFrame) + 1 - frameOffset));
                if (d < bestDist && d <= 2) {
                    bestDist = d;
                    bestIdx = static_cast<int>(i);
                }
            }
            if (bestIdx >= 0) {
                int delta = static_cast<int>(std::llround((r.releaseLater - r.releaseEarlier) * 0.5));
                used[static_cast<std::size_t>(bestIdx)] = true;
                if (delta != 0) {
                    inputs[static_cast<std::size_t>(bestIdx)].frame =
                        std::max(0, inputs[static_cast<std::size_t>(bestIdx)].frame + delta);
                    ++shifted;
                }
            }
        }
    }
    int prunedClicks = 0;
    if (g_state.verdict == RunVerdict::OK && !results.empty()) {
        // Remove unmatched press+release click sets only, never lone holds/releases.
        for (int i = static_cast<int>(inputs.size()) - 1; i >= 0; --i) {
            if (i >= static_cast<int>(matchedPress.size()) || !inputs[static_cast<std::size_t>(i)].down) continue;
            if (matchedPress[static_cast<std::size_t>(i)]) continue;
            auto const press = inputs[static_cast<std::size_t>(i)];
            int relIdx = -1;
            for (int j = i + 1; j < static_cast<int>(inputs.size()); ++j) {
                auto const& x = inputs[static_cast<std::size_t>(j)];
                if (!x.down && x.button == press.button && x.player2 == press.player2) { relIdx = j; break; }
            }
            if (relIdx < 0) continue; // don't remove a lone hold
            inputs.erase(inputs.begin() + relIdx);
            inputs.erase(inputs.begin() + i);
            ++prunedClicks;
        }
    }
    normalizeInputs(inputs);
    auto dir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    auto path = dir / "normalized_macro.json";
    auto arr = matjson::Value::array();
    for (auto const& in : inputs) {
        arr.push(matjson::makeObject({
            {"frame", in.frame},
            {"down", in.down},
            {"button", in.button},
            {"player2", in.player2},
        }));
    }
    auto root = matjson::makeObject({
        {"format", "window-counter-macro"},
        {"version", 1},
        {"level", [](){ auto* pl=PlayLayer::get(); return (pl && pl->m_level) ? pl->m_level->m_levelName : std::string(); }()},
        {"levelId", [](){ auto* pl=PlayLayer::get(); return (pl && pl->m_level) ? static_cast<int>(pl->m_level->m_levelID) : 0; }()},
        {"levelHash", currentLevelHash()},
        {"count", static_cast<int>(inputs.size())},
        {"inputs", arr},
    });
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        if (error) *error = "Cannot write normalized macro";
        return false;
    }
    f << root.dump(2);
    f.close();
    std::string err;
    if (!loadFile(path, &err)) {
        if (error) *error = err;
        return false;
    }
    Notification::create(fmt::format("Normalized macro ({} events shifted, {} useless click sets removed)", shifted, prunedClicks), NotificationIcon::Success, 2.2f)->show();
    return true;
}


void maybeAutoNormalize(std::vector<frame_windows::WindowResult> const& results) {
    if (!g_state.autoFixPending || !g_state.loaded || !isAutoMacroFile()) return;
    if (auto* pl = PlayLayer::get(); pl && pl->m_levelEndAnimationStarted) {
        g_state.autoFixPending = false;
        return;
    }
    bool enabled = true;
    try { enabled = Mod::get()->getSettingValue<bool>("auto-align-macro"); } catch (...) {}
    if (!enabled) { g_state.autoFixPending = false; return; }
    if (g_state.autoFixDelay > 0) { --g_state.autoFixDelay; return; }
    g_state.autoFixPending = false;
    if (g_state.autoFixTries >= autoAlignMaxTries() || results.empty()) return;

    auto inputs = g_state.inputs;
    std::vector<bool> used(inputs.size(), false);
    int shifted = 0;
    int frameOffset = 0;
    try { frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
    frameOffset = std::clamp(frameOffset, -1, 1) + g_state.autoOffset;
    // First apply alignment-scan findings: when nudging the previous click by
    // +/-1 opened/improved this click's window, shift that previous click.
    for (auto const& r : results) {
        if (r.alignPrevPress < 0 || r.alignBestDelta == 0) continue;
        if (r.alignBestWindow <= r.pressWindow + 1e-6) continue;
        int alignRadius = 3;
        try { alignRadius = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("alignment-scan-radius")), 1, 10); } catch (...) {}
        int delta = std::clamp(r.alignBestDelta, -alignRadius, alignRadius);
        int wantPress = static_cast<int>(r.alignPrevPress) + 1 - frameOffset;
        int bestIdx = -1;
        int bestDist = alignMatchWindow();
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            if (!inputs[i].down || inputs[i].player2 != r.player2) continue;
            int d = std::abs(inputs[i].frame - wantPress);
            if (d < bestDist) { bestDist = d; bestIdx = static_cast<int>(i); }
        }
        if (bestIdx >= 0) {
            inputs[static_cast<std::size_t>(bestIdx)].frame =
                std::max(0, inputs[static_cast<std::size_t>(bestIdx)].frame + delta);
            ++shifted;
        }
        if (r.alignPrevRelease >= 0) {
            int wantRel = static_cast<int>(r.alignPrevRelease) + 1 - frameOffset;
            int relIdx = -1;
            bestDist = alignMatchWindow();
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (inputs[i].down || inputs[i].player2 != r.player2) continue;
                int d = std::abs(inputs[i].frame - wantRel);
                if (d < bestDist) { bestDist = d; relIdx = static_cast<int>(i); }
            }
            if (relIdx >= 0) {
                inputs[static_cast<std::size_t>(relIdx)].frame =
                    std::max(0, inputs[static_cast<std::size_t>(relIdx)].frame + delta);
                ++shifted;
            }
        }
    }
    for (auto const& r : results) {
        if (r.pressWindow > 0.0 && (r.earlierWindow > 0.0 || r.laterWindow > 0.0)) {
            int bestIdx = -1;
            int bestDist = 1000000;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (used[i] || !inputs[i].down || inputs[i].player2 != r.player2) continue;
                int d = std::abs(inputs[i].frame - (static_cast<int>(r.frame) + 1 - frameOffset));
                if (d < bestDist && d <= 2) { bestDist = d; bestIdx = static_cast<int>(i); }
            }
            if (bestIdx >= 0) {
                double diff = (r.laterWindow - r.earlierWindow) * 0.5;
                int delta = 0;
                if (diff >= 0.25) delta = 1;
                else if (diff <= -0.25) delta = -1;
                used[static_cast<std::size_t>(bestIdx)] = true;
                if (delta != 0) {
                    inputs[static_cast<std::size_t>(bestIdx)].frame =
                        std::max(0, inputs[static_cast<std::size_t>(bestIdx)].frame + delta);
                    ++shifted;
                }
            }
        }
        if (r.releaseWindow > 0.0 && r.releaseFrame >= 0 &&
            (r.releaseEarlier > 0.0 || r.releaseLater > 0.0)) {
            int bestIdx = -1;
            int bestDist = 1000000;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                if (used[i] || inputs[i].down || inputs[i].player2 != r.player2) continue;
                int d = std::abs(inputs[i].frame - (static_cast<int>(r.releaseFrame) + 1 - frameOffset));
                if (d < bestDist && d <= 2) { bestDist = d; bestIdx = static_cast<int>(i); }
            }
            if (bestIdx >= 0) {
                double diff = (r.releaseLater - r.releaseEarlier) * 0.5;
                int delta = 0;
                if (diff >= 0.25) delta = 1;
                else if (diff <= -0.25) delta = -1;
                used[static_cast<std::size_t>(bestIdx)] = true;
                if (delta != 0) {
                    inputs[static_cast<std::size_t>(bestIdx)].frame =
                        std::max(0, inputs[static_cast<std::size_t>(bestIdx)].frame + delta);
                    ++shifted;
                }
            }
        }
    }
    if (shifted == 0) return;
    normalizeInputs(inputs);
    std::string levelName;
    int levelId = 0;
    if (auto* pl = PlayLayer::get(); pl && pl->m_level) {
        levelName = pl->m_level->m_levelName;
        levelId = pl->m_level->m_levelID;
    }
    auto arr = matjson::Value::array();
    for (auto const& in : inputs) {
        arr.push(matjson::makeObject({
            {"frame", in.frame}, {"down", in.down}, {"button", in.button}, {"player2", in.player2},
        }));
    }
    auto root = matjson::makeObject({
        {"format", "window-counter-macro"},
        {"version", 1},
        {"level", levelName},
        {"levelId", levelId},
        {"count", static_cast<int>(inputs.size())},
        {"inputs", arr},
    });
    auto path = g_state.path;
    std::ofstream f(path, std::ios::binary);
    if (!f) return;
    f << root.dump(2);
    f.close();
    std::string err;
    const int nextTry = g_state.autoFixTries + 1;
    if (!loadFile(path, &err)) {
        Notification::create("Auto-align save/load failed: " + err, NotificationIcon::Warning, 2.5f)->show();
        return;
    }
    Notification::create(fmt::format("Auto-aligning clicks: shifted {} timing(s), retry {}/{}", shifted, nextTry, autoAlignMaxTries()),
                         NotificationIcon::Info, 2.2f)->show();
    geode::queueInMainThread([nextTry] {
        g_state.autoFixTries = nextTry;
        g_state.autoRetryPending = true;
        start();
    });
}

}
