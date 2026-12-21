#include "Precision.hpp"
#include <Geode/Geode.hpp>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>
#include <algorithm>
#include <limits>

using namespace geode::prelude;

namespace wc_precision {

namespace {
constexpr int kErfcLutSize = 100000;
constexpr double kErfcLutMax = 6.0;
constexpr double kMinLeft = 0.001;
constexpr double kMaxRight = 1e15;
constexpr int kMaxIterSecant = 10;
constexpr int kMaxIterBisect = 60;

std::array<double, kErfcLutSize + 1> g_erfcLut{};
std::once_flag g_erfcOnce;
void initErfc() {
    std::call_once(g_erfcOnce, [] {
        for (int i = 0; i <= kErfcLutSize; ++i) {
            double x = static_cast<double>(i) / kErfcLutSize * kErfcLutMax;
            g_erfcLut[i] = std::erfc(x);
        }
    });
}
double fastErfc(double x) {
    if (std::isnan(x)) return 1.0;
    if (x >= kErfcLutMax) return 0.0;
    if (x <= 0.0) return 1.0;
    double scaled = x * (kErfcLutSize / kErfcLutMax);
    int idx = static_cast<int>(scaled);
    if (idx >= kErfcLutSize) return 0.0;
    if (idx < 0) return 1.0;
    double frac = scaled - idx;
    return g_erfcLut[idx] + frac * (g_erfcLut[idx + 1] - g_erfcLut[idx]);
}

Params g_params;
std::atomic<int> g_calcId{0};
std::atomic<bool> g_calculating{false};
std::atomic<float> g_progress{0.f};
std::atomic<bool> g_dirty{false};
std::mutex g_dataMutex;
std::vector<double> g_times;
std::array<std::vector<double>, kMetricCount> g_curves;
bool g_hasData = false;
bool g_loaded = false;

void loadLocked() {
    if (g_loaded) return;
    g_loaded = true;
    auto* mod = Mod::get();
    g_params.fps = mod->getSavedValue<double>("prec-fps", 240.0);
    g_params.respawnTime = mod->getSavedValue<double>("prec-respawn", 0.0);
    g_params.targetTime = mod->getSavedValue<double>("prec-target", 86400.0);
    g_params.kT = mod->getSavedValue<double>("prec-kt", g_params.kT);
    g_params.kU = mod->getSavedValue<double>("prec-ku", g_params.kU);
    g_params.kC = mod->getSavedValue<double>("prec-kc", g_params.kC);
    for (int i = 0; i < kMetricCount; ++i) {
        g_params.show[i] = mod->getSavedValue<bool>(fmt::format("prec-show-{}", i), i == 0);
    }
}
}

void load() {
    loadLocked();
}

Params& params() { loadLocked(); return g_params; }

void save() {
    loadLocked();
    auto* mod = Mod::get();
    mod->setSavedValue("prec-fps", g_params.fps);
    mod->setSavedValue("prec-respawn", g_params.respawnTime);
    mod->setSavedValue("prec-target", g_params.targetTime);
    mod->setSavedValue("prec-kt", g_params.kT);
    mod->setSavedValue("prec-ku", g_params.kU);
    mod->setSavedValue("prec-kc", g_params.kC);
    for (int i = 0; i < kMetricCount; ++i) {
        mod->setSavedValue(fmt::format("prec-show-{}", i), g_params.show[i]);
    }
}

bool show(int metric) {
    if (metric < 0 || metric >= kMetricCount) return false;
    loadLocked();
    return g_params.show[metric];
}
void setShow(int metric, bool value) {
    if (metric < 0 || metric >= kMetricCount) return;
    loadLocked();
    g_params.show[metric] = value;
    save();
    markDirty();
}
void toggleShow(int metric) {
    if (metric < 0 || metric >= kMetricCount) return;
    setShow(metric, !show(metric));
}
void resetDefaults() {
    loadLocked();
    Params p;
    p.show = g_params.show;
    g_params = p;
    save();
    markDirty();
}

void markDirty() { g_dirty.store(true); }
void cancel() {
    g_calcId.fetch_add(1);
    g_calculating.store(false);
}
bool calculating() { return g_calculating.load(); }
float progress() { return g_progress.load(); }
bool dirty() { return g_dirty.load(); }
bool hasData() {
    std::lock_guard lock(g_dataMutex);
    return g_hasData;
}

double finalValue(int metric) {
    std::lock_guard lock(g_dataMutex);
    if (!g_hasData || metric < 0 || metric >= kMetricCount || g_curves[metric].empty()) return 0.0;
    return g_curves[metric].back();
}

std::array<bool, kMetricCount> valuesAtFrame(int frame, std::array<double, kMetricCount>& out) {
    std::array<bool, kMetricCount> ok{};
    std::lock_guard lock(g_dataMutex);
    if (!g_hasData || g_times.empty()) return ok;
    auto it = std::upper_bound(g_times.begin(), g_times.end(), static_cast<double>(frame));
    if (it == g_times.begin()) return ok;
    std::size_t idx = static_cast<std::size_t>((it - g_times.begin()) - 1);
    for (int m = 0; m < kMetricCount; ++m) {
        if (idx < g_curves[m].size()) {
            out[m] = g_curves[m][idx];
            ok[m] = true;
        }
    }
    return ok;
}

std::string formatValue(int metric, double value) {
    (void)metric;
    if (value <= 0.0 || std::isnan(value) || std::isinf(value)) return "--";
    if (value >= 100.0) return fmt::format("{:.1f}", value);
    if (value >= 1.0) return fmt::format("{:.2f}", value);
    return fmt::format("{:.4f}", value);
}

void start(std::vector<frame_windows::WindowResult> const& results) {
    loadLocked();
    initErfc();
    cancel();
    g_dirty.store(false);
    g_progress.store(0.f);

    struct FlatInput { double time; int64_t input; double window; };
    std::vector<FlatInput> flat;
    flat.reserve(results.size() * 2);
    int64_t inputNo = 1;
    double fps = g_params.fps > 0.0 ? g_params.fps : 240.0;
    for (auto const& r : results) {
        auto add = [&](double framePos, double fw, int k) {
            if (fw <= 0.0) return;
            k = std::max(1, k);
            if (k <= 1) {
                flat.push_back({g_params.respawnTime + framePos / fps, inputNo++, fw});
                return;
            }
            double wMain = std::max(fw - (k - 1.0) / k, 1.0 / k);
            double wSub = 1.0 / k;
            flat.push_back({g_params.respawnTime + framePos / fps, inputNo++, wMain});
            for (int s = 1; s < k; ++s) {
                flat.push_back({g_params.respawnTime + (framePos + static_cast<double>(s) / k) / fps, inputNo++, wSub});
            }
        };
        add(static_cast<double>(r.frame), r.pressWindow, r.ifCount);
        if (r.releaseWindow > 0.0 && r.releaseFrame >= 0) {
            add(static_cast<double>(r.releaseFrame), r.releaseWindow, 1);
        }
    }
    if (flat.empty()) {
        std::lock_guard lock(g_dataMutex);
        g_times.clear();
        for (auto& c : g_curves) c.clear();
        g_hasData = false;
        return;
    }
    std::stable_sort(flat.begin(), flat.end(), [](FlatInput const& a, FlatInput const& b) {
        if (a.time != b.time) return a.time < b.time;
        return a.input < b.input;
    });

    const int currentId = g_calcId.load();
    g_calculating.store(true);
    auto p = g_params;
    const double targetTime = p.targetTime > 0.0 ? p.targetTime : 86400.0;
    const double kT = p.kT, kU = p.kU, kC = p.kC;

    std::thread([currentId, flat = std::move(flat), p, targetTime, kT, kU, kC]() mutable {
        try {
            const std::size_t M = flat.size();
            std::array<std::vector<double>, kMetricCount> W;
            for (auto& w : W) w.assign(M, 0.0);
            std::vector<double> T(M, 0.0);
            constexpr double kMagicMult = 0.5 * 0.7071067811865475;
            double prevTime = 0.0;
            int64_t prevInput = 0;

            for (std::size_t m = 0; m < M; ++m) {
                double t = flat[m].time;
                T[m] = t;
                double wm = flat[m].window / (p.fps > 0.0 ? p.fps : 240.0);
                double nMult = std::exp(-kT * t);
                double fMult = std::exp(-kU * static_cast<double>(flat[m].input));
                if (std::isnan(fMult) || std::isinf(fMult)) fMult = 0.0;
                double deltaTime = 1.0;
                if (flat[m].input - prevInput != 0) {
                    double dt = (t - prevTime) / static_cast<double>(flat[m].input - prevInput);
                    deltaTime = (dt <= 0.0 || std::isnan(dt)) ? 1.0 : dt;
                }
                double maxVal = std::max(1.0, 2.0 / deltaTime);
                double cMult = std::pow(4.0 / maxVal, kC);
                if (std::isnan(cMult) || std::isinf(cMult) || cMult < 0.0) cMult = 1.0;
                auto sanitize = [](double v) {
                    if (std::isnan(v) || std::isinf(v) || v < 0.0) return 0.0;
                    return v;
                };
                double base = sanitize(wm * kMagicMult);
                W[0][m] = base;
                W[1][m] = sanitize(base * nMult);
                W[2][m] = sanitize(base * fMult);
                W[3][m] = sanitize(base * cMult);
                W[4][m] = sanitize(base * nMult * fMult);
                W[5][m] = sanitize(base * nMult * cMult);
                W[6][m] = sanitize(base * fMult * cMult);
                W[7][m] = sanitize(base * nMult * fMult * cMult);
                prevTime = t;
                prevInput = flat[m].input;
            }

            auto evalTc = [&](std::size_t maxIndex, std::size_t startIdx,
                              std::vector<double> const& Wp, double L) {
                if (std::isnan(L) || L <= 0.0) return 1e100;
                double r = 1.0;
                double fails = 0.0;
                double tn = T[maxIndex];
                for (std::size_t j = startIdx; j <= maxIndex; ++j) {
                    double x = Wp[j] * L;
                    if (std::isnan(x) || x > 6.0) continue;
                    double q = fastErfc(x);
                    double pi = 1.0 - q;
                    if (pi < 1e-15) pi = 1e-15;
                    fails += T[j] * r * q;
                    r *= pi;
                    if (r < 1e-200) { r = 0.0; break; }
                }
                if (r <= 0.0 || std::isnan(r) || std::isnan(fails)) return 1e100;
                double ta = tn * r + fails;
                double res = ta / r;
                return (std::isnan(res) || std::isinf(res)) ? 1e100 : res;
            };

            auto solve = [&](std::size_t maxIndex, std::size_t& startIdx,
                             std::vector<double> const& Wp, double prevL) {
                if (std::isnan(prevL) || prevL < kMinLeft) prevL = kMinLeft;
                while (startIdx < maxIndex && Wp[startIdx] * prevL > 6.5) ++startIdx;
                double L0 = prevL;
                double f0 = evalTc(maxIndex, startIdx, Wp, L0) - targetTime;
                double L1 = L0 * 1.001 + 0.001;
                double f1 = evalTc(maxIndex, startIdx, Wp, L1) - targetTime;
                double Lnext = L1;
                bool converged = false;
                if (std::abs(f0) < 1e90 && std::abs(f1) < 1e90) {
                    for (int iter = 0; iter < kMaxIterSecant; ++iter) {
                        double denom = f1 - f0;
                        if (std::abs(denom) < 1e-9 || std::isnan(denom) || std::isinf(denom)) break;
                        double delta = f1 * (L1 - L0) / denom;
                        if (std::isnan(delta) || std::isinf(delta)) break;
                        Lnext = L1 - delta;
                        if (std::isnan(Lnext) || std::isinf(Lnext)) break;
                        Lnext = std::clamp(Lnext, kMinLeft, kMaxRight);
                        double fnext = evalTc(maxIndex, startIdx, Wp, Lnext) - targetTime;
                        if (std::isnan(fnext)) break;
                        if (std::abs(fnext) < 1e-4) { converged = true; break; }
                        L0 = L1; f0 = f1;
                        L1 = Lnext; f1 = fnext;
                    }
                }
                if (!converged) {
                    double left = std::max(kMinLeft, prevL);
                    double right = prevL + 10.0;
                    int expCount = 0;
                    while (evalTc(maxIndex, startIdx, Wp, right) > targetTime && expCount < 64) {
                        right *= 2.0;
                        ++expCount;
                        if (right > kMaxRight) { right = kMaxRight; break; }
                    }
                    for (int iter = 0; iter < kMaxIterBisect; ++iter) {
                        double mid = (left + right) * 0.5;
                        double val = evalTc(maxIndex, startIdx, Wp, mid);
                        if (val > targetTime) left = mid; else right = mid;
                        if ((right - left < 1e-5) || ((right - left) / (mid > 0 ? mid : 1.0) < 1e-5)) break;
                    }
                    Lnext = (left + right) * 0.5;
                }
                if (std::isnan(Lnext) || std::isinf(Lnext)) return (double)kMinLeft;
                return std::clamp(Lnext, kMinLeft, kMaxRight);
            };

            std::array<std::vector<double>, kMetricCount> curves;
            for (auto& c : curves) c.assign(M, 0.0);
            std::vector<double> times = T;
            std::atomic<int> done{0};
            const int total = static_cast<int>(M * kMetricCount);
            std::vector<std::thread> workers;
            workers.reserve(kMetricCount);
            for (int metric = 0; metric < kMetricCount; ++metric) {
                workers.emplace_back([&, metric] {
                    double prev = kMinLeft;
                    std::size_t startIdx = 0;
                    for (std::size_t i = 0; i < M; ++i) {
                        if (g_calcId.load() != currentId) return;
                        double v = solve(i, startIdx, W[metric], prev);
                        curves[metric][i] = v;
                        prev = v;
                        int c = ++done;
                        if (c % 64 == 0 || c == total) {
                            g_progress.store(static_cast<float>(c) / total * 100.f, std::memory_order_relaxed);
                        }
                    }
                });
            }
            for (auto& t : workers) t.join();
            if (g_calcId.load() != currentId) return;

            geode::Loader::get()->queueInMainThread([currentId, times = std::move(times), curves = std::move(curves)]() mutable {
                if (g_calcId.load() != currentId) return;
                {
                    std::lock_guard lock(g_dataMutex);
                    g_times = std::move(times);
                    g_curves = std::move(curves);
                    g_hasData = true;
                }
                g_calculating.store(false);
                g_dirty.store(false);
                g_progress.store(100.f);
            });
        } catch (...) {
            geode::Loader::get()->queueInMainThread([currentId] {
                if (g_calcId.load() == currentId) {
                    g_calculating.store(false);
                    g_dirty.store(false);
                }
            });
        }
    }).detach();
}

}
