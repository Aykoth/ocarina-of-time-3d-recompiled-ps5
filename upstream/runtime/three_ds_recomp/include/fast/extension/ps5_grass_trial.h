#pragma once
// PS5 measurement aid. TRIAEVUM_PS5_GRASS_TRIAL=<seconds> renders the saved
// grass, no grass and the High preset in turn, for that long each, without
// changing saved settings. With TRIAEVUM_GRASS_PROFILE=1 the frame statistics
// of each phase go to the log as PS5_GRASS lines.
#if defined(__PROSPERO__)
#include "fast/extension/grass_gpu_memory.h"
#include "fast/extension/grass_stage_profile.h"
#include "fast/extension/graphics_settings.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace Fast::Extension {

// Both products have no interactive grass on the PS5 (too slow): the start
// code sets this. Not rendered and not in the menus, whatever a preset
// or saved settings say.
inline bool Ps5GrassOffered() {
    static const bool offered = std::getenv("TRIAEVUM_PS5_NO_GRASS") == nullptr;
    return offered;
}

inline double Ps5GrassTrialSeconds() {
    static const double seconds = [] {
        const char* value = std::getenv("TRIAEVUM_PS5_GRASS_TRIAL");
        return value == nullptr ? 0.0 : std::max(0.0, std::strtod(value, nullptr));
    }();
    return seconds;
}

struct Ps5GrassPhase {
    uint64_t Index = 0;
    double Age = 0.0; // seconds since the phase began
};
inline Ps5GrassPhase Ps5GrassCurrentPhase() {
    static const auto start = std::chrono::steady_clock::now();
    const double length = Ps5GrassTrialSeconds();
    if (length <= 0.0) return {};
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const auto index = static_cast<uint64_t>(elapsed / length);
    return {index, elapsed - static_cast<double>(index) * length};
}

inline void ApplyPs5GrassTrial(GraphicsSettings& effective, uint64_t& revision) {
    if (!Ps5GrassOffered()) {
        effective.Grass.Quality = GrassQuality::Off;
        return;
    }
    if (Ps5GrassTrialSeconds() <= 0.0 || effective.Grass.Quality == GrassQuality::Off) return;
    const uint64_t kind = Ps5GrassCurrentPhase().Index % 3U;
    if (kind == 1U) effective.Grass.Quality = GrassQuality::Off;
    if (kind == 2U) ApplyGrassQualityPreset(effective.Grass, GrassQuality::High);
    revision += kind << 40U;
}

class Ps5GrassTrialLog {
  public:
    // gpuFrame and gpuGrass are of an earlier frame (two in flight); the first
    // five seconds of a phase are dropped, so they always belong to it.
    void Add(double gpuFrame, double gpuGrass, double gpuGrassShadows, const GrassStageFrame& stages) {
        const auto now = std::chrono::steady_clock::now();
        const double interval = std::chrono::duration<double, std::milli>(now - mLast).count();
        const bool first = mLast == std::chrono::steady_clock::time_point{};
        mLast = now;
        const auto phase = Ps5GrassCurrentPhase();
        if (phase.Index != mPhase) {
            Print();
            mPhase = phase.Index;
        }
        if (first || (Ps5GrassTrialSeconds() > 0.0 && phase.Age < 5.0)) return;
        mIntervals.push_back(interval);
        if (gpuFrame >= 0.0) mGpu.push_back(gpuFrame);
        if (gpuGrass >= 0.0) mGrass.push_back(gpuGrass);
        if (gpuGrassShadows >= 0.0) mShadows.push_back(gpuGrassShadows);
        for (size_t i = 0; i < kGrassStageCount; ++i) mStages[i] += stages.Ms[i];
        mVisible = std::max(mVisible, stages.SelectVisible);
        mPlacementMisses += stages.PlacementMiss;
        if (Ps5GrassTrialSeconds() <= 0.0 && mIntervals.size() >= 900U) Print();
    }

  private:
    struct Summary { double Mean = 0.0, P95 = 0.0, Max = 0.0; };
    static Summary Summarize(std::vector<double>& values) {
        if (values.empty()) return {};
        std::sort(values.begin(), values.end());
        double sum = 0.0;
        for (const double value : values) sum += value;
        return {sum / double(values.size()), values[(values.size() - 1U) * 95U / 100U], values.back()};
    }
    void Print() {
        if (!mIntervals.empty()) {
            const char* kind = Ps5GrassTrialSeconds() <= 0.0 ? "saved"
                               : mPhase % 3U == 0U ? "saved" : mPhase % 3U == 1U ? "off" : "high";
            const auto late = std::count_if(mIntervals.begin(), mIntervals.end(), [](double v) { return v > 25.0; });
            const size_t frames = mIntervals.size();
            const auto interval = Summarize(mIntervals), gpu = Summarize(mGpu), grass = Summarize(mGrass),
                       shadows = Summarize(mShadows);
            const auto memory = GrassGpuMemoryInUse();
            std::fprintf(stderr,
                "PS5_GRASS phase=%llu kind=%s frames=%zu late=%lld interval=%.2f/%.2f/%.2f gpu_frame=%.2f/%.2f/%.2f "
                "gpu_grass=%.2f/%.2f/%.2f gpu_grass_shadows=%.2f/%.2f/%.2f (mean/p95/max ms) visible=%llu "
                "placement_misses=%llu grass_gpu_mib=%llu grass_host_mib=%llu cpu_stage_ms=",
                (unsigned long long)mPhase, kind, frames, (long long)late, interval.Mean, interval.P95, interval.Max,
                gpu.Mean, gpu.P95, gpu.Max, grass.Mean, grass.P95, grass.Max, shadows.Mean, shadows.P95, shadows.Max,
                (unsigned long long)mVisible, (unsigned long long)mPlacementMisses,
                (unsigned long long)(memory.DeviceLocal >> 20U), (unsigned long long)(memory.HostVisible >> 20U));
            // In GrassStage order; stages nest, so they do not add up.
            for (const double total : mStages) std::fprintf(stderr, "%.3f,", total / double(frames));
            std::fputc('\n', stderr);
        }
        mIntervals.clear(); mGpu.clear(); mGrass.clear(); mShadows.clear();
        mStages = {}; mVisible = 0; mPlacementMisses = 0;
    }

    std::chrono::steady_clock::time_point mLast{};
    uint64_t mPhase = 0;
    std::vector<double> mIntervals, mGpu, mGrass, mShadows;
    std::array<double, kGrassStageCount> mStages{};
    uint64_t mVisible = 0, mPlacementMisses = 0;
};

} // namespace Fast::Extension
#endif
