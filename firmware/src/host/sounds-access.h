// Opens the functions of the sounds that only the game host calls to the host. The sounds keep them
// private, so a game cannot call them through its Machine.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/sounds.h"
#include <stdint.h>

class SoundsAccess {
public:
    /// Silences every channel of the sounds, forgets every track and sets the volumes again.
    ///
    /// @note  The host calls it when it switches games.
    static void reset(Sounds& sounds) { sounds.reset(); }

    /// Plays a video's sound over every track of the game, which waits paused meanwhile.
    ///
    /// Once the video's sound has ended, the track on top goes on, or starts from its beginning
    /// when it has not played yet.
    ///
    /// @param name  The file's name in the game's audio directory.
    /// @param loop  Plays the sound over and over.
    static void videoSound(Sounds& sounds, const char* name, bool loop) {
        sounds.videoSound(name, loop);
    }

    /// Plays an effect of the machine from /audio/ on the card, while any game runs.
    ///
    /// @param name  The file's name in /audio/, such as "bumper.wav".
    static void machineEffect(Sounds& sounds, const char* name) { sounds.machineEffect(name); }

    /// Plays a track of the machine from /audio/ on the card, while any game runs.
    ///
    /// @param layer  The track's key and priority.
    /// @param name   The file's name in /audio/, such as "theme.wav".
    /// @param loop   Plays the track over and over.
    static void machineMusic(Sounds& sounds, Layer layer, const char* name, bool loop) {
        sounds.machineMusic(layer, name, loop);
    }

    /// Gets whether a video's sound plays, neither ended nor stopped.
    static bool videoSounding(const Sounds& sounds) { return sounds.videoSounding(); }

    /// Gets how many samples of the video's sound have played.
    ///
    /// @param samples  Receives the count, 0 before the sound has started.
    /// @return         False while no video's sound plays.
    static bool videoPlayed(const Sounds& sounds, uint32_t& samples) {
        return sounds.videoPlayed(samples);
    }
};
