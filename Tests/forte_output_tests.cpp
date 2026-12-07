// Compare Keyra's ForteOutput (shifted kVuGuard + kTruePeakLimiter) against
// the approved half-drive VU guard reference and verify zero ULP ceiling
// overshoots, inter-sample true-peak protection, latency, stereo image, and reset.
#include "DSP/ForteOutput.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using Frame = keyra::ForteOutput::Frame;
using Stage = keyra::ForteOutput::Stage;

static void require(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

static double peak(const Frame& frame) {
    return std::max(std::abs(frame[0]), std::abs(frame[1]));
}

static void verify(double rate) {
    keyra::ForteOutput piano;
    piano.Prepare(rate);
    // Audition reference: half-drive kVuGuard compressor with limiting disabled
    // so peak(reference) retains the uncompressed forte peaks that OutputStage<2>'s
    // kTruePeakLimiter must contain to [-kCeiling, kCeiling].
    Stage audition;
    audition.Prepare(rate, protocodus::kVuGuard, {1.0e9f, 0.08, 0.0, false});
    const int latency = Stage::DelayFor(rate);
    const int window = std::max(1, latency / 8);
    require(piano.DelaySamples() == latency && keyra::ForteOutput::DelayFor(rate) == latency,
            "reported delay disagrees with OutputStage::DelayFor");

    for (int i = 0; i <= latency; ++i) {
        const Frame frame = piano.Process(i == 0 ? .125 : 0., 0.);
        require(frame[0] == (i == latency ? .125f : 0.f) && frame[1] == 0.f,
                "quiet impulse did not emerge unchanged at the declared frame");
    }
    piano.Reset();

    const int total = static_cast<int>(rate * 2.2);
    const int holdSamples = static_cast<int>(std::ceil(protocodus::kTruePeakLimiter.holdSeconds * rate));
    // kTruePeakLimiter decays exponentially with tau = 0.06 s from up to ~0.75
    // reduction; wait 15 * tau (0.90 s) for limiter gain to settle back to 1.
    const int releaseWindow = holdSamples + static_cast<int>(std::ceil(0.90 * rate));
    std::vector<Frame> target(total), actual(total);
    int lastHot = -releaseWindow;
    for (int i = 0; i < total; ++i) {
        const double t = i / rate;
        // Quiet intro (> half of probe), isolated peaks on either side of block
        // boundaries, a bass onset with distinct stereo phases, and a quiet tail after release.
        double left = .08 * std::sin(2. * 3.141592653589793 * 220. * t);
        double right = -.6 * left;
        if (i % (7 * window) == window - 1 && t >= 1.12 && t < 1.16) left += 2.1;
        if (i % (11 * window) == 0 && t >= 1.12 && t < 1.16) right -= 2.8;
        if (t >= 1.14 && t < 1.22) {
            left += 2. * std::sin(2. * 3.141592653589793 * 27.5 * t);
            right += 1.8 * std::cos(2. * 3.141592653589793 * 55. * t);
        }
        actual[i] = piano.Process(left, right);
        Frame reference{static_cast<float>(.5 * left), static_cast<float>(.5 * right)};
        audition.Process(reference);
        for (auto& sample : reference) sample *= 2.f;
        target[i] = reference;
        if (peak(reference) > Stage::kCeiling * 0.4) lastHot = i;
    }

    int over = 0, exact = 0, postRelease = 0;
    for (int i = 0; i < total; ++i) {
        const auto& out = actual[i];
        const auto& reference = target[i];
        require(std::isfinite(out[0]) && std::isfinite(out[1]) && peak(out) <= Stage::kCeiling,
                "nonfinite sample or breached stereo ceiling");
        // Before kTruePeakLimiter engages (below firSkipThreshold), ForteOutput
        // matches the compressor-only half-drive reference bit-for-bit (> half of probe).
        if (i < static_cast<int>(1.12 * rate)) {
            require(out == reference, "quiet audio before peaks was altered");
            ++exact;
        }
        if (peak(reference) > Stage::kCeiling) ++over;
        // Replacing the 2-block crest guard with kTruePeakLimiter removes extra
        // latency and enforces true-peak limiting across all peaks > -1.5 dBFS;
        // 1e-6f allows float32 power-averaging/log10 rounding between 0.5x
        // input vs +6.0206 dB threshold shift in OutputStage::Compress.
        require(peak(out) <= peak(reference) + 1e-6f, "output stage exceeded compressor reference");
        if (i > lastHot + releaseWindow) {
            require(std::abs(out[0] - reference[0]) <= 1e-6f && std::abs(out[1] - reference[1]) <= 1e-6f,
                    "post-release compressor gain diverged from half-drive kVuGuard reference");
            ++postRelease;
        }
        const double stereoError = double(out[0]) * reference[1] - double(out[1]) * reference[0];
        require(std::abs(stereoError) < 2.e-7, "limiter changed the stereo image");
    }
    require(over > 0 && exact > total / 2 && postRelease > latency,
            "probe did not exercise protection, clear audio, and post-release recovery");

    // True-peak check: adjacent samples at 0.80f (< kCeiling) have inter-sample peak > kCeiling.
    piano.Reset();
    double maxAfterSettle = 0.0;
    for (int i = 0; i < latency + static_cast<int>(rate * 0.05); ++i) {
        const double phase = (i % 4);
        const double val = (phase == 1 || phase == 2) ? 0.80 : -0.80;
        const Frame out = piano.Process(val, val);
        require(peak(out) <= Stage::kCeiling, "true-peak probe exceeded sample ceiling");
        if (i > latency + 10)
            maxAfterSettle = std::max(maxAfterSettle, peak(out));
    }
    require(maxAfterSettle < 0.78, "kTruePeakLimiter did not attenuate >kCeiling inter-sample crest");

    piano.Process(3., -2.);
    piano.Reset();
    for (int i = 0; i < latency + 32; ++i)
        require(piano.Process(0., 0.) == Frame{}, "reset retained previous audio");

    // Single-channel NaN must map to zero cleanly without poisoning the other channel or subsequent frames.
    const double nanVal = std::numeric_limits<double>::quiet_NaN();
    for (int i = 0; i <= latency; ++i) {
        const Frame frame = (i == 0) ? piano.Process(nanVal, 0.125)
                          : (i == 1) ? piano.Process(0.25, -nanVal)
                                     : piano.Process(0., 0.);
        require(std::isfinite(frame[0]) && std::isfinite(frame[1]),
                "NaN input poisoned ForteOutput state");
        if (i == latency)
            require(frame[0] == 0.f && frame[1] == 0.125f,
                    "single-channel NaN did not map to zero while preserving the finite channel");
    }
    const Frame next = piano.Process(0., 0.);
    require(next[0] == 0.25f && next[1] == 0.f,
            "finite frame after single-channel NaN altered");
}

int main() {
    try {
        for (double r : {8000., 22050., 44100., 48000., 88200., 96000., 192000.}) verify(r);
        std::cout << "Shifted kVuGuard + kTruePeakLimiter passed at seven rates\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
