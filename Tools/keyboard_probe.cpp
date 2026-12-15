// Offline probe for audit_keyboard.py. Write a stereo float32 second for
// each MIDI key in order, preserving the output stage and its 2 ms latency.
// Reset before every note so all keys see the same first touch variation.
#include "DSP/KeyraPresets.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
int number(const char* text) {
    int value = 0;
    const auto end = text + std::strlen(text);
    const auto result = std::from_chars(text, end, value);
    return result.ec == std::errc{} && result.ptr == end ? value : -1;
}
}

int main(int argc, char** argv) {
    const bool factory = argc == 4 && std::strcmp(argv[3], "--factory") == 0;
    const bool validArgs = argc == 3 || factory;
    const int body = validArgs ? number(argv[1]) : -1;
    const int velocity = validArgs ? number(argv[2]) : -1;
    if (body < 0 || body >= keyra::model::bodyCount || velocity < 1 || velocity > 127) {
        std::fprintf(stderr, "Usage: KeyraKeyboardProbe BODY_INDEX VELOCITY [--factory] > strikes.f32\n");
        return 2;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 3;
#endif
    constexpr int rate = 48000, hold = 28800, block = 64;
    static_assert(rate % block == 0 && hold % block == 0 && sizeof(float) == 4);
    keyra::Engine engine(rate);
    keyra::Parameters parameters;
    parameters.body = static_cast<keyra::model::Body>(body);
    if (factory) {
        // The first preset for each body is its named piano. Program
        // order differs from the Body IDs stored in sessions.
        const auto& bank = keyra::factoryPresets;
        const auto it = std::find_if(bank.begin(), bank.end(), [&](const auto& preset) {
            return preset.body == parameters.body;
        });
        if (it == bank.end()) {
            std::fprintf(stderr, "No factory preset for piano %d\n", body);
            return 2;
        }
        parameters = keyra::withPreset(parameters, *it);
    }
    engine.setParameters(parameters);
    if (engine.outputLatencySamples() != 96) {
        std::fprintf(stderr, "Check the output latency used by audit_keyboard.py\n");
        return 3;
    }
    float left[block], right[block], frame[2*block];
    for (int key = 21; key <= 108; ++key) {
        engine.reset();
        engine.noteOn(key, velocity / 127.f);
        for (int pos = 0; pos < rate; pos += block) {
            if (pos == hold) engine.noteOff(key);
            engine.process(left, right, block);
            for (int i = 0; i < block; ++i) {
                frame[2*i] = left[i];
                frame[2*i+1] = right[i];
            }
            if (std::fwrite(frame, sizeof(float), 2*block, stdout) != 2*block) return 4;
        }
    }
    return std::fflush(stdout) == 0 ? 0 : 4;
}
