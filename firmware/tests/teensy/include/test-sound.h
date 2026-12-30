// The sounds of the audio and sounds programs, and the tap that records what the amplifier gets.
// A test writes sounds whose samples it can compute, plays them, and compares the record with them.
#pragma once
#include <Arduino.h>
#include <AudioStream.h>
#include <stdio.h>
#include <string.h>
#include "drivers/audio.h"
#include "drivers/storage.h"
#include "test-harness.h"

namespace sound {

constexpr uint32_t N = SOUND_BLOCK_SAMPLES;
constexpr uint32_t RATE_HZ = 44100;   // audio model: f_s
// the master gain as the Audio library applies it: the sample times the gain in 16.16, cut down
constexpr int32_t MULTIPLIER = int32_t(AudioDriver::MASTER_GAIN * 65536.0f);
constexpr uint32_t RAMP_FIRST = 1000;   // the ramp's first sample, which stays nonzero at the tap
constexpr uint32_t RAMP_SAMPLES = 20000;   // one pass of the ramp, 0.45 s, after which it restarts
// a jump between neighbors larger than a glide's step from the loudest sample
constexpr int32_t JUMP_MAX = 200;

/// Gets a sound's sample from its number.
using SampleAt = int16_t (*)(uint32_t);

/// Gets the rising ramp's sample @p i, which starts over after RAMP_SAMPLES.
inline int16_t rampAt(uint32_t i) {
    return int16_t(RAMP_FIRST + i % RAMP_SAMPLES);
}

/// Gets the falling ramp's sample @p i, which starts over after RAMP_SAMPLES.
inline int16_t rampDownAt(uint32_t i) {
    return int16_t(-int32_t(RAMP_FIRST) - int32_t(i % RAMP_SAMPLES));
}

/// Gets a sample as the master gain leaves it.
inline int16_t gained(int32_t s) {
    return int16_t((s * MULTIPLIER) >> 16);
}

/// Gets sample @p i of the first block of a sound, which glides in from 0 at full volume, as the
/// channel computes it.
inline int16_t glidedIn(int16_t s, uint32_t i) {
    const float scaled = float(s) * float(i + 1) / float(N);
    return int16_t(scaled < 0 ? scaled - 0.5f : scaled + 0.5f);
}

/// Records the blocks bound for the amplifier into a ring, an update without a block as silence,
/// so the record keeps time. The tap stands behind the master gain.
class Tap : public AudioStream {
public:
    /// Creates a tap that records nothing before start().
    ///
    /// @param samples  Takes the record.
    /// @param count    How many samples the record holds, a power of two.
    Tap(int16_t* samples, uint32_t count)
        : AudioStream(1, inputs), samples(samples), mask(count - 1) {}

    void update() override {
        audio_block_t* b = receiveReadOnly(0);
        if (recording) {
            const uint32_t at = count;
            for (uint32_t i = 0; i < N; ++i) {
                samples[(at + i) & mask] = b != nullptr ? b->data[i] : 0;
            }
            count = at + N;
        }
        if (b != nullptr) {
            release(b);
        }
    }

    /// Starts the record from sample 0.
    void start() {
        recording = false;
        count = 0;
        recording = true;
    }

    void stop() { recording = false; }

    /// Gets the samples recorded since start().
    uint32_t recorded() const { return count; }

    /// Gets a recorded sample, valid until the ring has come round to it again.
    int16_t at(uint32_t i) const { return samples[i & mask]; }

    /// Gets the first recorded sample at or after @p from that is not 0, or the end of the record.
    uint32_t firstSound(uint32_t from) const {
        const uint32_t end = recorded();
        uint32_t i = from;
        while (i < end && at(i) == 0) {
            i = i + 1;
        }
        return i;
    }

    /// Gets the largest jump between neighbors in the record from @p from to @p to.
    int32_t largestJump(uint32_t from, uint32_t to) const {
        int32_t most = 0;
        for (uint32_t i = from + 1; i < to; ++i) {
            const int32_t d = int32_t(at(i)) - int32_t(at(i - 1));
            most = max(most, d < 0 ? -d : d);
        }
        return most;
    }

    /// Checks that the record holds a sound behind the master gain, and fails the test where it
    /// does not.
    ///
    /// The sound glides in across its first block and then follows @p sample.
    ///
    /// @param from    Where the sound starts in the record.
    /// @param length  How many samples to compare.
    /// @param first   The number of the sound's sample it starts at.
    /// @param what    Names the sound in the FAIL line.
    /// @return        False once a sample differs.
    bool follows(uint32_t from, uint32_t length, SampleAt sample, uint32_t first,
                 const char* what) const {
        for (uint32_t i = 0; i < length; ++i) {
            const int16_t s = sample(first + i);
            const int16_t want = gained(i < N ? glidedIn(s, i) : s);
            const int16_t got = at(from + i);
            if (got != want) {
                char seen[TEXT];
                char wanted[TEXT];
                snprintf(seen, sizeof seen, "%s: sample %lu is %d", what, i, got);
                snprintf(wanted, sizeof wanted, "%d", want);
                test::fail(seen, wanted);
                return false;
            }
        }
        return true;
    }

private:
    static constexpr size_t TEXT = 128;

    audio_block_t* inputs[1];
    int16_t* const samples;
    const uint32_t mask;
    volatile bool recording = false;
    volatile uint32_t count = 0;
};

inline void put16(uint8_t* p, uint16_t v) {
    p[0] = uint8_t(v & 0xFF);
    p[1] = uint8_t(v >> 8);
}

inline void put32(uint8_t* p, uint32_t v) {
    put16(p, uint16_t(v & 0xFFFF));
    put16(p + 2, uint16_t(v >> 16));
}

/// Writes a WAV file at 44.1 kHz with one channel of 16 bits, whole.
///
/// @param buffer  Takes the file before it goes to the card.
/// @param path    The file's full path.
/// @param count   How many samples the sound has.
/// @param extra   True puts a LIST and a JUNK chunk of 544 bytes together ahead of the data chunk.
/// @return        False where the write fails.
inline bool writeWav(uint8_t* buffer, const char* path, uint32_t count, SampleAt sample,
                     bool extra = false) {
    uint8_t* p = buffer;
    memcpy(p, "RIFF", 4);
    memcpy(p + 8, "WAVEfmt ", 8);
    put32(p + 16, 16);
    put16(p + 20, 1);
    put16(p + 22, 1);
    put32(p + 24, RATE_HZ);
    put32(p + 28, RATE_HZ * 2);
    put16(p + 32, 2);
    put16(p + 34, 16);
    p = p + 36;
    if (extra) {
        // The LIST chunk has an odd size and therefore a pad byte.
        memcpy(p, "LIST", 4);
        put32(p + 4, 27);
        memset(p + 8, 'x', 28);
        p = p + 36;
        memcpy(p, "JUNK", 4);
        put32(p + 4, 500);
        memset(p + 8, 0, 500);
        p = p + 508;
    }
    memcpy(p, "data", 4);
    put32(p + 4, count * 2);
    p = p + 8;
    for (uint32_t i = 0; i < count; ++i) {
        put16(p + 2 * i, uint16_t(sample(i)));
    }
    p = p + 2 * count;
    const uint32_t bytes = uint32_t(p - buffer);
    put32(buffer + 4, bytes - 8);
    FileRequest r;
    storage.openWriter(path).rewrite(buffer, bytes, r);
    return r.wait();
}

}   // namespace sound
