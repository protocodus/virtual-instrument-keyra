// Parity contract for Keyra's BiquadCascade2::ProcessBlock paths
// (trebleWood, capoWood, harpIn, addArrivals, and frameKnock) against the
// exact original scalar DF-II (b1*x - a1*y + z2) cascades across active
// impulses and multi-second audio.
#include "DSP/PianoModel.h"
#include "ProtocodusDSP/Filters/Biquad.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

namespace filters = protocodus::dsp::filters;
using filters::Biquad;
using filters::BiquadCascade2;
using filters::Shape;

struct ScalarBiquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    explicit ScalarBiquad(const Biquad& c) noexcept
        : b0(c.b0), b1(c.b1), b2(c.b2), a1(c.a1), a2(c.a2) {}
};

// Exact pre-9f7e94c scalar DF-II evaluation (PianoModel.cpp `runBiquad`).
inline double runScalarDf2(ScalarBiquad& f, double x) noexcept {
    const double y = f.b0 * x + f.z1;
    f.z1 = f.b1 * x - f.a1 * y + f.z2;
    f.z2 = f.b2 * x - f.a2 * y;
    return y;
}

inline std::uint64_t ulpDistance(double a, double b) noexcept {
    if (a == b) return 0;
    auto ordered = [](double v) noexcept -> std::int64_t {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        if (bits & (1ULL << 63))
            return -static_cast<std::int64_t>(bits & 0x7fffffffffffffffULL);
        return static_cast<std::int64_t>(bits);
    };
    const std::int64_t ia = ordered(a), ib = ordered(b);
    return static_cast<std::uint64_t>(ia > ib ? ia - ib : ib - ia);
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct PathSpec {
    const char* name;
    Biquad stage0;
    Biquad stage1;
    bool inPlace;
};

void verifyPathParity(const PathSpec& spec, double rate, bool multiSecondAudio) {
    constexpr int chunk = 32;
    const int totalSamples = static_cast<int>(std::lround((multiSecondAudio ? 3.0 : 2.0) * rate));
    std::vector<double> input(static_cast<std::size_t>(totalSamples), 0.0);

    if (!multiSecondAudio) {
        input[0] = 1.0;
        const int secondImpulse = std::min(totalSamples - 1, static_cast<int>(std::lround(0.35 * rate)));
        const int thirdImpulse = std::min(totalSamples - 1, static_cast<int>(std::lround(0.90 * rate)));
        input[static_cast<std::size_t>(secondImpulse)] = -0.75;
        input[static_cast<std::size_t>(thirdImpulse)] = 0.5;
    } else {
        constexpr double twoPi = 6.28318530717958647692;
        const int impulsePeriod = std::max(1, static_cast<int>(std::lround(0.25 * rate)));
        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / rate;
            const double env = 0.35 + 0.65 * std::exp(-0.5 * t);
            double x = env * (0.30 * std::sin(twoPi * 82.41 * t)
                            + 0.25 * std::sin(twoPi * 196.0 * t + 0.4)
                            + 0.20 * std::sin(twoPi * 440.0 * t + 1.1)
                            + 0.15 * std::sin(twoPi * 1244.5 * t + 2.0)
                            + 0.10 * std::sin(twoPi * 3520.0 * t + 0.7));
            if (i % impulsePeriod == 0)
                x += (i / impulsePeriod) % 2 == 0 ? 0.65 : -0.45;
            input[static_cast<std::size_t>(i)] = x;
        }
    }

    BiquadCascade2 simd;
    simd.Set(0, spec.stage0);
    simd.Set(1, spec.stage1);

    ScalarBiquad scalar0(spec.stage0);
    ScalarBiquad scalar1(spec.stage1);

    std::vector<double> simdOut(static_cast<std::size_t>(totalSamples), 0.0);
    std::vector<double> scalarOut(static_cast<std::size_t>(totalSamples), 0.0);

    // Exercise both full chunks and irregular partial chunks (as harpIn / tail chunks do).
    const std::array<int, 7> chunkPattern{ 32, 1, 7, 13, 31, 19, 32 };
    std::size_t patternIdx = 0;
    int pos = 0;
    while (pos < totalSamples) {
        const int n = std::min(chunkPattern[patternIdx % chunkPattern.size()],
                               std::min(chunk, totalSamples - pos));
        ++patternIdx;

        double inBuf[chunk]{};
        double outBuf[chunk]{};
        for (int s = 0; s < n; ++s) {
            const double x = input[static_cast<std::size_t>(pos + s)];
            inBuf[s] = x;
            scalarOut[static_cast<std::size_t>(pos + s)] = runScalarDf2(scalar1, runScalarDf2(scalar0, x));
        }

        if (spec.inPlace) {
            simd.ProcessBlock(inBuf, inBuf, static_cast<std::size_t>(n));
            for (int s = 0; s < n; ++s)
                simdOut[static_cast<std::size_t>(pos + s)] = inBuf[s];
        } else {
            simd.ProcessBlock(inBuf, outBuf, static_cast<std::size_t>(n));
            for (int s = 0; s < n; ++s)
                simdOut[static_cast<std::size_t>(pos + s)] = outBuf[s];
        }
        pos += n;
    }

    double sigEnergy = 0.0;
    double errEnergy = 0.0;
    double sigPeak = 0.0;
    double maxAbsErr = 0.0;
    for (int i = 0; i < totalSamples; ++i) {
        const double ref = scalarOut[static_cast<std::size_t>(i)];
        const double got = simdOut[static_cast<std::size_t>(i)];
        require(std::isfinite(ref) && std::isfinite(got), "non-finite sample in cascade parity check");
        const double diff = std::abs(got - ref);
        sigEnergy += ref * ref;
        errEnergy += diff * diff;
        sigPeak = std::max(sigPeak, std::abs(ref));
        maxAbsErr = std::max(maxAbsErr, diff);
    }

    require(sigPeak > 1.0e-3, "cascade parity probe did not produce active output");
    const double rmsSig = std::sqrt(sigEnergy / static_cast<double>(totalSamples));
    const double rmsErr = std::sqrt(errEnergy / static_cast<double>(totalSamples));
    const double errDb = 20.0 * std::log10((rmsErr + 1.0e-30) / (rmsSig + 1.0e-30));

    const double peakRelErr = maxAbsErr / std::max(sigPeak, 1.0e-30);
    const double peakUlps = peakRelErr / 2.2204460492503131e-16;
    const std::uint64_t sample0Ulp = (!multiSecondAudio && std::abs(scalarOut[0]) > 0.0)
        ? ulpDistance(simdOut[0], scalarOut[0]) : 0;

    if (errDb >= -130.0 || peakRelErr > 1.0e-10 || maxAbsErr > 1.0e-11 * std::max(1.0, sigPeak) || sample0Ulp > 4) {
        std::cerr << "FAIL " << spec.name << " (" << rate << " Hz, "
                  << (multiSecondAudio ? "audio" : "impulse")
                  << "): errDb=" << errDb << " maxAbsErr=" << maxAbsErr
                  << " sample0Ulp=" << sample0Ulp << " peakUlps=" << peakUlps << '\n';
        throw std::runtime_error("BiquadCascade2 parity threshold exceeded");
    }

    if (!multiSecondAudio) {
        std::cout << "PASS " << spec.name << " @ " << rate << " Hz (impulse): "
                  << "errDb=" << errDb << " dB, sample0Ulp=" << sample0Ulp
                  << ", peakUlps=" << peakUlps << '\n';
    } else {
        std::cout << "PASS " << spec.name << " @ " << rate << " Hz (3s audio): "
                  << "errDb=" << errDb << " dB, maxAbsErr=" << maxAbsErr
                  << ", peakUlps=" << peakUlps << '\n';
    }
}

void verifyFullEngineIntegration() {
    using keyra::model::Body;
    using keyra::model::Controls;
    using keyra::model::Piano;

    auto renderRun = []() {
        Piano piano;
        piano.prepare(48000.0);
        Controls c;
        c.body = Body::concertGrand;
        c.sympathetic = 1.0f;
        c.duplex = 0.5f;
        c.room = 0.0f;
        c.roomHeard = false;
        piano.setControls(c);
        piano.reset();

        // Exercise bass (addArrivals LF), treble (trebleWood + capoWood), and sympathetic harpIn.
        piano.holdDamper(28 - 21, true);
        piano.holdDamper(60 - 21, true);
        piano.holdDamper(88 - 21, true);
        piano.holdDamper(100 - 21, true);
        piano.strike(28 - 21, 0.85f);
        piano.strike(88 - 21, 0.90f);
        piano.strike(100 - 21, 0.90f);

        constexpr int total = 48000;
        std::vector<float> left(total, 0.0f), right(total, 0.0f);
        for (int pos = 0; pos < total; pos += 32)
            piano.process(left.data() + pos, right.data() + pos, std::min(32, total - pos));
        return std::pair<std::vector<float>, std::vector<float>>(std::move(left), std::move(right));
    };

    const auto a = renderRun();
    const auto b = renderRun();
    double energy = 0.0;
    for (std::size_t i = 0; i < a.first.size(); ++i) {
        require(std::isfinite(a.first[i]) && std::isfinite(a.second[i]),
                "non-finite sample in full Piano render");
        require(a.first[i] == b.first[i] && a.second[i] == b.second[i],
                "full Piano render is not deterministic");
        energy += static_cast<double>(a.first[i]) * a.first[i]
                + static_cast<double>(a.second[i]) * a.second[i];
    }
    require(energy > 1.0e-4, "full Piano render produced silent output");
    std::cout << "PASS full Piano active trebleWood/capoWood/harpIn/addArrivals integration\n";
}

} // namespace

int main() {
    try {
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
            const std::array<PathSpec, 6> paths{ {
                { "trebleWood",
                  filters::Design(Shape::HighPass, 65.0, 0.7071067811865476, 0.0, rate),
                  filters::Design(Shape::LowPass, 320.0, 0.7071067811865476, 0.0, rate),
                  true },
                { "capoWood",
                  filters::Design(Shape::HighPass, 280.0, 0.7071067811865476, 0.0, rate),
                  filters::Design(Shape::LowPass, 900.0, 0.7071067811865476, 0.0, rate),
                  true },
                { "harpIn",
                  filters::Design(Shape::HighPass, 165.0, 0.7071067811865476, 0.0, rate),
                  filters::Design(Shape::LowPass, std::min(5000.0, 0.45 * rate), 0.7071067811865476, 0.0, rate),
                  true },
                { "addArrivals(64Hz-122Hz)",
                  filters::Design(Shape::HighPass, 64.0, 0.70710678, 0.0, rate),
                  filters::Design(Shape::LowPass, 122.0, 0.70710678, 0.0, rate),
                  true },
                { "addArrivals(90Hz-122Hz)",
                  filters::Design(Shape::HighPass, 90.0, 0.70710678, 0.0, rate),
                  filters::Design(Shape::LowPass, 122.0, 0.70710678, 0.0, rate),
                  true },
                { "frameKnock",
                  filters::Design(Shape::HighPass, 180.0, 0.5412, 0.0, rate),
                  filters::Design(Shape::HighPass, 180.0, 1.3066, 0.0, rate),
                  false },
            } };
            for (const auto& path : paths) {
                verifyPathParity(path, rate, false);
                verifyPathParity(path, rate, true);
            }
        }
        verifyFullEngineIntegration();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
