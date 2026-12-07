#pragma once

#include "OutputStage.h"
#include "ProtocodusDSP/Math/Builtins.h"

#include <array>

namespace keyra {

// Shifted VU guard compressor (equivalent to driving kVuGuard at half level
// with 2x output restoration: +20*log10(2) dB threshold shift at unity gain)
// paired with the shared true-peak output limiter.
class ForteOutput {
public:
    using Frame = std::array<float, 2>;
    using Stage = protocodus::OutputStage<2>;
    static constexpr int maxDelay = Stage::kMaximumDelay;

    static constexpr protocodus::CompressorSettings kCompressor {
        protocodus::kVuGuard.thresholdDb + 6.0205999132796239042,
        protocodus::kVuGuard.kneeDb,
        protocodus::kVuGuard.ratio,
        protocodus::kVuGuard.averageSeconds,
        protocodus::kVuGuard.attackSeconds,
        protocodus::kVuGuard.releaseSeconds
    };

    static int DelayFor(double sampleRate) noexcept {
        return Stage::DelayFor(sampleRate);
    }

    void Prepare(double sampleRate) noexcept {
        stage_.Prepare(sampleRate, kCompressor, protocodus::kTruePeakLimiter);
    }

    int DelaySamples() const noexcept { return stage_.DelaySamples(); }

    void Reset() noexcept { stage_.Reset(); }

    Frame Process(double left, double right) noexcept {
        // The historical +/-4 emergency bound at half level corresponds to +/-8 at unity.
        Frame frame{input(left), input(right)};
        stage_.Process(frame);
        return frame;
    }

private:
    static float input(double value) noexcept {
        if (!(value == value)) return 0.f;
        return static_cast<float>(protocodus::dsp::math::Clamp(value, -8.0, 8.0));
    }

    Stage stage_;
};

} // namespace keyra
