// The video player in the Arcade's WebAssembly module: the firmware's video player, file system,
// storage service and sounds over a memory card that the browser fills with files. The browser
// hands each file over once, and the card reads from it frame by frame, so a long film stays in
// the browser's memory and not in the module's.
#pragma once
#include "components/file-system.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/event-queue.h"

/// Starts the storage, the file system, the audio driver, the sounds and the video player on
/// @p screen.
///
/// A second call does nothing.
///
/// @param events  The queue the audio driver publishes SOUND_ENDED into.
/// @note          The screen's begin() comes first.
void videoBegin(Screen& screen, EventQueue& events);

/// Serves the card's reads, plays the audio driver's blocks up to the clock and runs the video
/// player's update, as the storage task, the Audio library and the main loop do on the machine.
///
/// @param playerRuns  False while the game host runs the video player as one of its components, so
///                    the player's update runs once in a pass and its events reach the host.
/// @note              Every pass calls it, before the screen renders.
void videoPass(bool playerRuns);

/// Gets the file system the video player reads through.
FileSystem& videoFiles();

/// Gets the sounds the video player plays a video's sound through.
Sounds& videoSounds();

/// Gets the video player.
///
/// @return  Null before videoBegin().
VideoPlayer* videoPlayer();

/// Gets whether the browser has put a file of that path on the card, such as
/// "/games/star-hunt/game.yml".
bool videoCardHolds(const char* path);
