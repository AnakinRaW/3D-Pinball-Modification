// The firmware's game host in the Arcade's WebAssembly module. The host and its screens run the
// built-in game on the simulated screen, with the config, the sounds and the video player of the
// browser's card, as main.cpp starts them on the machine.
#pragma once
#include "components/screen.h"
#include "core/event-queue.h"
#include "drivers/touch.h"

/// Starts the config from the card, the host's high scores and names, the host and its screens.
///
/// A second call does nothing.
///
/// @note  After videoBegin(), which starts the card, the sounds and the video player.
void hostBegin(Screen& screen, Touch& touch);

/// Hands a driver event to the host, which offers it to the screen and the sounds.
///
/// @note  Before hostBegin() it does nothing.
void hostDispatch(const DriverEvent& e);

/// Starts a game the firmware carries from the game choice, as Play on its card does.
///
/// @param id  The game's id, such as "free-play".
/// @return    False for an id the firmware carries no game of. A game starts only while the game
///            choice shows, so a running game goes on and a single game starts by itself.
bool hostPlay(const char* id);

/// Runs the host's and its screens' part of a pass, as the main loop does after the events.
///
/// @note  Before hostBegin() it does nothing.
void hostPass();
