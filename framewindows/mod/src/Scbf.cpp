#include "Scbf.hpp"
#include <fstream>
#include <cstring>
#include <cmath>
#include <algorithm>

namespace wc_scbf {
namespace {
constexpr std::uint64_t kFnvOffset = 0xCBF29CE484222325ULL;
constexpr std::uint64_t kFnvPrime = 0x100000001B3ULL;
constexpr double kSubtick = 1000000.0;

std::uint64_t fnv1a(void const* data, std::size_t size) {
    auto const* p = static_cast<std::uint8_t const*>(data);
    std::uint64_t h = kFnvOffset;
    for (std::size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= kFnvPrime;
    }
    return h;
}

template <typename T>
bool readAt(std::vector<std::uint8_t> const& buf, std::size_t& pos, T& out) {
    if (pos + sizeof(T) > buf.size()) return false;
    std::memcpy(&out, buf.data() + pos, sizeof(T));
    pos += sizeof(T);
    return true;
}

template <typename T>
void append(std::vector<std::uint8_t>& buf, T const& value) {
    auto const* p = reinterpret_cast<std::uint8_t const*>(&value);
    buf.insert(buf.end(), p, p + sizeof(T));
}
}

bool parseFile(std::filesystem::path const& path, Replay& out, std::string* error) {
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f) { if (error) *error = "Cannot open .scbf1"; return false; }
        f.seekg(0, std::ios::end);
        auto size = static_cast<std::size_t>(f.tellg());
        f.seekg(0, std::ios::beg);
        std::vector<std::uint8_t> buf(size);
        if (!f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size))) {
            if (error) *error = "Cannot read .scbf1"; return false;
        }
        if (buf.size() < 12 || std::memcmp(buf.data(), "SCBF", 4) != 0) {
            if (error) *error = "not an scbf file"; return false;
        }
        const std::size_t payloadEnd = buf.size() - 8;
        std::uint64_t storedHash = 0;
        std::memcpy(&storedHash, buf.data() + payloadEnd, 8);
        if (fnv1a(buf.data(), payloadEnd) != storedHash) {
            if (error) *error = "scbf hash mismatch"; return false;
        }
        std::size_t pos = 4;
        std::uint16_t version = 0, flags = 0;
        if (!readAt(buf, pos, version) || !readAt(buf, pos, flags)) {
            if (error) *error = "the scbf header is cut off"; return false;
        }
        if (version != 1) {
            if (error) *error = "scbf version isn't supported"; return false;
        }
        std::uint32_t unknown = 0;
        double tps = 240.0;
        std::uint64_t unknown2 = 0;
        std::uint32_t actionCount = 0, trailCount = 0;
        if (!readAt(buf, pos, unknown) || !readAt(buf, pos, tps) ||
            !readAt(buf, pos, unknown2) || !readAt(buf, pos, actionCount) ||
            !readAt(buf, pos, trailCount)) {
            if (error) *error = "the scbf header is cut off"; return false;
        }
        out.tps = (tps > 0.0 && std::isfinite(tps)) ? tps : 240.0;
        out.flags = flags;
        out.actions.clear();
        out.actions.reserve(std::min<std::uint32_t>(actionCount, 100000));
        std::uint64_t maxTime = 0;
        for (std::uint32_t i = 0; i < actionCount; ++i) {
            Action a;
            std::uint64_t raw = 0;
            if (!readAt(buf, pos, raw)) { if (error) *error = "the scbf action is cut off"; return false; }
            maxTime = std::max(maxTime, raw);
            a.timeRaw = maxTime;
            std::uint8_t type = 0, fl = 0;
            if (!readAt(buf, pos, type) || !readAt(buf, pos, fl)) {
                if (error) *error = "the scbf action is cut off"; return false;
            }
            a.type = type;
            a.flag0 = (fl & 1u) != 0;
            a.flag1 = (fl & 2u) != 0;
            a.f1 = 240.0;
            a.f2 = 0.0;
            if (type >= 1 && type <= 3) {
                if (!readAt(buf, pos, a.f2)) { if (error) *error = "the scbf action is cut off"; return false; }
            } else if (type >= 4 && type <= 6) {
                if (!readAt(buf, pos, a.payload)) { if (error) *error = "the scbf action is cut off"; return false; }
            } else if (type == 7) {
                if (!readAt(buf, pos, a.f1)) { if (error) *error = "the scbf action is cut off"; return false; }
            } else if (type == 8) {
                a.f1 = 240.0;
            } else {
                if (error) *error = "scbf action has unknown type"; return false;
            }
            out.actions.push_back(a);
        }
        // Trail records are 21 bytes each in v1.
        if (pos + static_cast<std::size_t>(trailCount) * 21u != payloadEnd) {
            if (error) *error = "the scbf trail doesn't match its count"; return false;
        }
        return true;
    } catch (std::exception const& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool writeFile(std::filesystem::path const& path, Replay const& replay, std::string* error) {
    try {
        std::vector<std::uint8_t> buf;
        buf.insert(buf.end(), {'S', 'C', 'B', 'F'});
        std::uint16_t version = 1, flags = 0;
        append(buf, version);
        append(buf, flags);
        std::uint32_t unknown = 0;
        append(buf, unknown);
        double tps = replay.tps > 0.0 ? replay.tps : 240.0;
        append(buf, tps);
        std::uint64_t unknown2 = 0;
        append(buf, unknown2);
        std::uint32_t count = static_cast<std::uint32_t>(replay.actions.size());
        append(buf, count);
        std::uint32_t trailCount = 0;
        append(buf, trailCount);
        std::uint64_t maxTime = 0;
        for (auto const& a : replay.actions) {
            maxTime = std::max(maxTime, a.timeRaw);
            append(buf, maxTime);
            std::uint8_t type = a.type;
            std::uint8_t fl = (a.flag0 ? 1u : 0u) | (a.flag1 ? 2u : 0u);
            append(buf, type);
            append(buf, fl);
            if (type >= 1 && type <= 3) {
                double f2 = a.f2;
                append(buf, f2);
            } else if (type >= 4 && type <= 6) {
                auto payload = a.payload;
                append(buf, payload);
            } else if (type == 7) {
                double f1 = a.f1;
                append(buf, f1);
            }
        }
        std::uint64_t hash = fnv1a(buf.data(), buf.size());
        append(buf, hash);
        std::error_code ec;
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream f(path, std::ios::binary);
        if (!f) { if (error) *error = "Cannot open .scbf1 for writing"; return false; }
        f.write(reinterpret_cast<char const*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        return f.good();
    } catch (std::exception const& e) {
        if (error) *error = e.what();
        return false;
    }
}

}
