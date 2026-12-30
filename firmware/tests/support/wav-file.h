// Makes WAV files of 16-bit samples for the computer tests, and the samples to fill them with.
#pragma once
#include "bytes.h"
#include <cstddef>
#include <vector>

constexpr uint32_t WAV_RATE_HZ = 44100;   // the rate the audio driver plays

/// Gets a WAV file.
/// @param samples  The samples of the data chunk, channel after channel.
/// @param before   Chunks that stand before the data chunk.
/// @param behind   Bytes that stand behind the data chunk.
inline std::string wav(const std::vector<int16_t>& samples, const std::string& before = "",
                       const std::string& behind = "", uint16_t channels = 1,
                       uint32_t rateHz = WAV_RATE_HZ) {
    std::string body = "WAVEfmt ";
    put32(body, 16);
    put16(body, 1);
    put16(body, channels);
    put32(body, rateHz);
    put32(body, rateHz * 2 * channels);
    put16(body, uint16_t(2 * channels));
    put16(body, 16);
    body += before;
    body += "data";
    put32(body, uint32_t(samples.size() * 2));
    for (int16_t s : samples) {
        put16(body, uint16_t(s));
    }
    body += behind;
    std::string file = "RIFF";
    put32(file, uint32_t(body.size()));
    return file + body;
}

/// Gets samples that count up by one from a first one, so each sample tells its place.
inline std::vector<int16_t> ramp(size_t count, int16_t first = 1) {
    std::vector<int16_t> samples(count);
    for (size_t i = 0; i < count; ++i) {
        samples[i] = int16_t(first + int(i));
    }
    return samples;
}
