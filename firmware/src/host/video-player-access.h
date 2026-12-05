// Opens the functions of the video player that only the game host calls to the host. The video
// player keeps them private, so a game cannot call them through its Machine.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/video-player.h"

class VideoPlayerAccess {
public:
    /// Stops the video of the stopped game.
    ///
    /// @note  The host calls it when it switches games, before ScreenAccess::reset().
    static void reset(VideoPlayer& player) { player.reset(); }
};
