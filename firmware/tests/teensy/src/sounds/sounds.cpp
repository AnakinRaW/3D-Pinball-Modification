// The sounds program of docs/firmware/testing.md. It runs the sounds component on the real audio
// driver with sounds it writes to the card in the Teensy's socket, in the directory of a test game.
// A tap behind the master gain records every sample bound for the amplifier.
//
//   handover  a video's sound covers a mode's track, which goes on from the sample where it was
//             paused, the track glides out without a jump and each sound glides in
//   resume    the same with music, by ear (asks at the bench)
//
// Wiring: the DFR0954 on I²S2 with the speaker, as docs/parts/audio/design.md draws it, for
// resume. handover runs without it, since the tap records inside the Teensy. The tests leave their
// files in /games/tests/audio/ on the card.

#include <Arduino.h>
#include <math.h>
#include <string.h>
#include "components/file-system.h"
#include "components/sounds.h"
#include "core/event-queue.h"
#include "drivers/audio.h"
#include "drivers/storage.h"
#include "host/file-system-access.h"
#include "host/sounds-access.h"
#include "test-drivers.h"
#include "test-harness.h"
#include "test-sound.h"

using namespace sound;

constexpr uint32_t LIMIT_S = 30;
constexpr uint32_t BENCH_LIMIT_S = 300;
constexpr uint32_t ASK_MS = 240000;
constexpr size_t TEXT = 128;
constexpr uint32_t EVENTS = 16;

// the sounds of handover: a rising ramp as the track, a falling one as the video's sound
constexpr uint32_t TRACK_SAMPLES = RATE_HZ * 2;
constexpr uint32_t VIDEO_SAMPLES = RATE_HZ / 4;
constexpr uint32_t TRACK_MS = 300;   // how long the track plays before the video's sound
constexpr uint32_t AFTER_MS = 600;   // longer than the video's sound and the track's return

// the sounds of resume: a melody as the track, a tone as the video's sound, at half scale
constexpr uint32_t MELODY_SAMPLES = RATE_HZ * 8;
constexpr uint32_t NOTE_SAMPLES = RATE_HZ / 4;
constexpr uint32_t TONE_SAMPLES = RATE_HZ * 3 / 2;
constexpr uint32_t FADE_SAMPLES = RATE_HZ / 200;   // 5 ms at either end of a note
constexpr float HALF_SCALE = 0.5f * 32767;
constexpr float TONE_HZ = 880.0f;
constexpr uint32_t MELODY_MS = 2500;   // how long the melody plays before the tone
constexpr uint32_t REST_MS = 4000;     // the tone and the melody's return

// the tap's record: 2^18 samples, 5.9 s
constexpr uint32_t RECORD = 1u << 18;

constexpr uint32_t SETTLE_MS = 30;   // longer than the card's first read and a few blocks

constexpr char GAME[] = "tests";
constexpr char TRACK[] = "track.wav";
constexpr char VIDEO[] = "video.wav";
constexpr char MELODY[] = "melody.wav";
constexpr char TONE[] = "tone.wav";
constexpr char DIRECTORY[] = "/games/tests/audio/";
constexpr Layer BASE = {0, 1};   // the mode whose track plays

constexpr uint32_t FILE_BYTES = MELODY_SAMPLES * 2 + 64;

// the programs' shared PSRAM
static_assert(RECORD * sizeof(int16_t) + FILE_BYTES <= test::SCRATCH_BYTES, "the buffers fit");
static int16_t* const samples = reinterpret_cast<int16_t*>(test::scratch());
static uint8_t* const fileBuffer = test::scratch() + RECORD * sizeof(int16_t);

using test::audio;
using test::files;
using test::sounds;
static Tap* tap = nullptr;
static bool written = false;
static uint32_t musicEnded = 0;   // the MUSIC_ENDED events pump() saw
static char seen[TEXT];
static char wanted[TEXT];

// Gets a note of a fixed length with fades at either end.
static int16_t note(float hz, uint32_t i, uint32_t length) {
    const uint32_t edge = min(i, length - 1 - i);
    const float fade = edge < FADE_SAMPLES ? float(edge) / float(FADE_SAMPLES) : 1.0f;
    return int16_t(HALF_SCALE * fade * sinf(2.0f * float(M_PI) * hz * float(i) / RATE_HZ));
}

// the melody of resume: C major up and down, a quarter second a note
static int16_t melodyAt(uint32_t i) {
    static const float HZ[] = {261.63f, 293.66f, 329.63f, 349.23f,
                               392.00f, 440.00f, 493.88f, 523.25f};
    constexpr uint32_t NOTES = sizeof HZ / sizeof HZ[0];
    const uint32_t k = (i / NOTE_SAMPLES) % (2 * NOTES - 2);
    const uint32_t step = k < NOTES ? k : 2 * NOTES - 2 - k;
    return note(HZ[step], i % NOTE_SAMPLES, NOTE_SAMPLES);
}

static int16_t toneAt(uint32_t i) {
    return note(TONE_HZ, i, TONE_SAMPLES);
}

// Writes a sound into the test game's audio directory. Returns false where the write fails.
static bool writeSound(const char* name, uint32_t count, SampleAt sample) {
    char path[FILE_PATH_BYTES];
    snprintf(path, sizeof path, "%s%s", DIRECTORY, name);
    return writeWav(fileBuffer, path, count, sample);
}

// Begins the drivers and the sounds, writes the sounds once, and skips the test without a card.
static bool ready() {
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return false;
    }
    if (!audio.begin()) {
        test::fail("the audio driver's begin() false", "true");
        return false;
    }
    if (tap == nullptr) {
        // Made after the driver's stages, the tap is updated behind the master gain and gets each
        // block in the update that computed it.
        static Tap made(samples, RECORD);
        static AudioConnection wire(audio.output(), 0, made, 0);
        tap = &made;
    }
    if (!written) {
        written = writeSound(TRACK, TRACK_SAMPLES, rampAt) &&
                  writeSound(VIDEO, VIDEO_SAMPLES, rampDownAt) &&
                  writeSound(MELODY, MELODY_SAMPLES, melodyAt) &&
                  writeSound(TONE, TONE_SAMPLES, toneAt);
        if (!written) {
            test::fail("writing the sounds failed", "they reach the card");
            return false;
        }
    }
    FileSystemAccess::use(files, GAME);
    Sounds::Settings settings;
    settings.musicVolume = 1;
    settings.effectsVolume = 0;
    sounds.configure(settings);
    sounds.begin();
    SoundsAccess::reset(sounds);
    delay(SETTLE_MS);
    DriverEvent drop[EVENTS];
    while (events.read(drop, EVENTS) > 0) {
    }
    musicEnded = 0;
    return true;
}

// Hands the driver's events to the sounds for a while, as the host would.
static void pump(uint32_t ms) {
    const uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        DriverEvent e[EVENTS];
        const uint32_t n = events.read(e, EVENTS);
        for (uint32_t i = 0; i < n; ++i) {
            PinballEvents out;
            sounds.translate(e[i], out);
            for (uint8_t k = 0; k < out.count; ++k) {
                musicEnded = musicEnded + (out.events[k].type == EventType::MUSIC_ENDED ? 1 : 0);
            }
        }
        delay(1);
    }
}

static void testHandover() {
    if (!ready()) {
        return;
    }
    tap->start();
    sounds.music(BASE, TRACK);
    pump(TRACK_MS);
    // The sounds pause the track where the driver's position stands right before the video's
    // sound.
    const uint32_t paused = audio.position(Sounds::MUSIC).played();
    SoundsAccess::videoSound(sounds, VIDEO, false);
    pump(AFTER_MS);
    tap->stop();
    const bool sounding = SoundsAccess::videoSounding(sounds);
    const bool ended = sounds.musicEnded(BASE);
    SoundsAccess::reset(sounds);
    if (sounding) {
        test::fail("the video's sound still plays", "its end handed to the sounds");
        return;
    }
    if (musicEnded != 0 || ended) {
        test::fail("the track ended", "the track playing on, and no MUSIC_ENDED");
        return;
    }
    const uint32_t trackAt = tap->firstSound(0);
    if (!tap->follows(trackAt, paused, rampAt, 0, "the track")) {
        return;
    }
    // The video's sound starts at the first negative sample.
    uint32_t videoAt = trackAt;
    while (videoAt < tap->recorded() && tap->at(videoAt) >= 0) {
        videoAt = videoAt + 1;
    }
    if (!tap->follows(videoAt, VIDEO_SAMPLES, rampDownAt, 0, "the video's sound")) {
        return;
    }
    // The track goes on at the first positive sample behind the video's sound.
    uint32_t backAt = videoAt + VIDEO_SAMPLES;
    while (backAt < tap->recorded() && tap->at(backAt) <= 0) {
        backAt = backAt + 1;
    }
    Serial.printf("paused at track sample %lu\n", paused);
    if (!tap->follows(backAt, 4 * N, rampAt, paused, "the track going on")) {
        return;
    }
    // follows() has checked every glide in sample by sample, so the glide out of the track is left,
    // up to the video's first block. The video's sound ends at the last sample of its file.
    const int32_t jump = tap->largestJump(trackAt + paused - 1, videoAt + N);
    if (jump > JUMP_MAX) {
        snprintf(seen, sizeof seen, "a jump of %ld between neighbors", jump);
        snprintf(wanted, sizeof wanted, "at most %ld", JUMP_MAX);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

static void testResume() {
    if (!ready()) {
        return;
    }
    sounds.music(BASE, MELODY);
    pump(MELODY_MS);
    SoundsAccess::videoSound(sounds, TONE, false);
    pump(REST_MS);
    SoundsAccess::reset(sounds);
    test::askVerdict(
        "did the melody stop for the high tone and go on from the note where it stopped, without "
        "a click?",
        ASK_MS, "the melody going on cleanly");
}

static const Test TESTS[] = {
    {"sounds.handover", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testHandover, nullptr},
    {"sounds.resume", RunsOn::BENCH, BENCH_LIMIT_S, BENCH_LIMIT_S, testResume, nullptr},
};

extern const Program SOUNDS = {TESTS, sizeof TESTS / sizeof TESTS[0]};
