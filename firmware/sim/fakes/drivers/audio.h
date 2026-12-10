// The audio driver for the simulator, with the interface of firmware/src/drivers/audio.h. Its four
// channels are the driver's real channels, which read their files from the card and play a block
// for every 128 samples of the simulator's clock. A sound therefore lasts as long as its file, and
// its end reaches the firmware as SOUND_ENDED. Each start, stop, end and change of volume is also
// kept as a command, which the browser takes to play the same file from its copy of the card.
#pragma once
#include <memory>
#include <stdint.h>
#include <string.h>
#include <string>
#include <utility>
#include <vector>
#include "core/clock.h"
#include "core/event-queue.h"
#include "drivers/sound-channel.h"

/// What the browser does on a channel of the audio driver.
struct SoundCommand {
    enum class Kind : uint8_t {
        PLAY,     // starts path at fromSamples, in place of the channel's sound
        STOP,     // ends the channel's sound
        END,      // the sound of that number has ended in the firmware
        VOLUME,   // sets the channel's volume to level
    };

    Kind kind;
    uint8_t channel;
    uint32_t number;        // the sound's number, 0 for STOP and VOLUME
    std::string path;       // the file on the card, for PLAY
    bool loop;              // starts the sound over at its end, for PLAY
    uint32_t fromSamples;   // the samples of the sound that have played already, for PLAY
    float level;            // the channel's volume, 0 to 1
    uint32_t us;            // the simulator's clock at the call, nowUs()
};

class AudioDriver {
public:
    static constexpr uint8_t CHANNELS = 4;
    static constexpr uint32_t RATE_HZ = 44100;   // audio.md: the files' sample rate
    static constexpr size_t COMMANDS_KEPT = 1024;   // the commands kept for the browser at most

    /// A sound and where it stands, which play() can go on from.
    class Position {
    public:
        /// Creates an empty position, which plays nothing.
        Position() = default;

        /// Gets whether no sound stands at the position.
        bool empty() const { return sound.empty(); }

        /// Gets how many samples of the sound have played, as SoundPosition::played() counts them.
        uint32_t played() const { return sound.played(); }

    private:
        friend class AudioDriver;

        SoundPosition sound;
        char path[FILE_PATH_BYTES] = {};   // the sound's file, for the browser
        bool loop = false;
    };

    AudioDriver() {
        for (uint8_t c = 0; c < CHANNELS; ++c) {
            channels[c] = std::make_unique<SoundChannel>(rings[c]);
        }
    }

    /// Attaches SOUND_ENDED to @p queue and starts the clock the blocks follow.
    ///
    /// A second call returns what the first returned.
    ///
    /// @return  False when the queue takes no further queue.
    bool begin(EventQueue& queue) {
        if (!begun) {
            begun = true;
            begunOk = queue.attach(storage, QUEUE_DEPTH, out);
            lastUs = nowUs();
        }
        return begunOk;
    }

    uint32_t play(uint8_t channel, const FileReader& file, bool loop = false) {
        Position from;
        from.sound = SoundPosition(file, loop);
        strncpy(from.path, file.name(), sizeof from.path - 1);
        from.loop = loop;
        return start(channel, from);
    }

    uint32_t play(uint8_t channel, const Position& from) {
        return from.empty() ? 0 : start(channel, from);
    }

    void stop(uint8_t channel) {
        if (!begunOk || channel >= CHANNELS) {
            return;
        }
        channels[channel]->request(SoundPosition{}, 0);
        current[channel] = Position{};
        command({SoundCommand::Kind::STOP, channel, 0, "", false, 0, levels[channel], nowUs()});
    }

    void volume(uint8_t channel, float level) {
        if (channel >= CHANNELS) {
            return;
        }
        levels[channel] = level < 0 ? 0 : level > 1 ? 1 : level;
        channels[channel]->volume(level);
        command({SoundCommand::Kind::VOLUME, channel, 0, "", false, 0, levels[channel], nowUs()});
    }

    Position position(uint8_t channel) const {
        if (!begunOk || channel >= CHANNELS) {
            return {};
        }
        Position at = current[channel];
        at.sound = channels[channel]->position();
        return at;
    }

    bool playing(uint8_t channel) const {
        return begunOk && channel < CHANNELS && channels[channel]->requested();
    }

    /// Plays one block on every channel once the clock has reached it.
    ///
    /// A channel whose sound ends in the block publishes SOUND_ENDED with the channel as its source
    /// and keeps an END command.
    ///
    /// @param now  The simulator's clock, nowUs().
    /// @return     Whether a block played, so a caller serves the card's reads and calls again until
    ///             the clock's blocks have played.
    bool step(uint32_t now) {
        if (!begunOk) {
            return false;
        }
        // The clock's span in samples, times a million, so no fraction of a sample is lost.
        owed += uint64_t(now - lastUs) * RATE_HZ;
        lastUs = now;
        if (owed < BLOCK_US_SAMPLES) {
            return false;
        }
        owed -= BLOCK_US_SAMPLES;
        for (uint8_t c = 0; c < CHANNELS; ++c) {
            int16_t samples[SOUND_BLOCK_SAMPLES];
            SoundEnd end{};
            channels[c]->play(samples, end);
            if (end.number != 0) {
                out->publish<DriverEventType::SOUND_ENDED>(now, c, end);
                command({SoundCommand::Kind::END, c, end.number, "", false, 0, levels[c], now});
            }
        }
        return true;
    }

    /// Takes the commands kept since the last call, oldest first.
    ///
    /// Past COMMANDS_KEPT the oldest commands are dropped.
    std::vector<SoundCommand> takeCommands() {
        std::vector<SoundCommand> taken;
        taken.swap(commands);
        return taken;
    }

private:
    static constexpr uint32_t QUEUE_DEPTH = 8;   // the SOUND_ENDED events the queue holds
    static constexpr uint64_t US_PER_S = 1000000;
    static constexpr uint64_t BLOCK_US_SAMPLES = uint64_t(SOUND_BLOCK_SAMPLES) * US_PER_S;
    static constexpr size_t RING_ALIGN = 32;   // sound-channel.h: a ring starts on 32 bytes

    uint32_t start(uint8_t channel, const Position& from) {
        if (!begunOk || channel >= CHANNELS) {
            return 0;
        }
        // The number fits the 24 bits of SOUND_ENDED's payload, and 0 names no sound.
        count = count + 1 == SoundEnd::NUMBERS ? 1 : count + 1;
        channels[channel]->request(from.sound, count);
        current[channel] = from;
        command({SoundCommand::Kind::PLAY, channel, count, from.path, from.loop, from.played(),
                 levels[channel], nowUs()});
        return count;
    }

    void command(SoundCommand c) {
        if (commands.size() >= COMMANDS_KEPT) {
            commands.erase(commands.begin());
        }
        commands.push_back(std::move(c));
    }

    alignas(RING_ALIGN) uint8_t rings[CHANNELS][SoundChannel::RING_BYTES] = {};
    std::unique_ptr<SoundChannel> channels[CHANNELS];
    Position current[CHANNELS];              // the sound each channel was handed last
    float levels[CHANNELS] = {1, 1, 1, 1};   // the volume each channel was set to last
    std::vector<SoundCommand> commands;
    EventQueue::Producer* out = nullptr;
    DriverEvent storage[QUEUE_DEPTH] = {};
    uint32_t count = 0;    // the numbers play() has given
    uint32_t lastUs = 0;   // the clock at the last step()
    uint64_t owed = 0;     // the clock's samples, times a million, not played yet
    bool begun = false;
    bool begunOk = false;
};
