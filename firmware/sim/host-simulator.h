// The firmware's game host in the Arcade's WebAssembly module. The host and its screens run the
// built-in game and the games the browser put into /games on the card, on the simulated screen.
// They take the machine config, the lamps, the sounds and the video player of the browser's card,
// as main.cpp starts them on the machine. A stand-in for the solenoid driver records the coils the
// host and the bumpers' contacts pull.
#pragma once
#include "components/screen.h"
#include "core/event-queue.h"
#include "drivers/touch.h"

class GameInterpreter;

/// Starts the host's high scores and names, the host and its screens, as main.cpp does. The boot
/// film plays first where the config's host.boot_film says so.
///
/// A second call does nothing. A fresh instance of the module starts the machine anew.
///
/// @param screen  The screen the host's screens draw on.
/// @param touch   The touch driver the host's screens calibrate.
/// @param events  The queue the stand-in for the solenoid driver publishes SOLENOID_HIT to.
/// @note          After videoBegin(), which starts the card, the sounds and the video player, and
///                after setUp(), which reads the machine config and starts the lamps.
void hostBegin(Screen& screen, Touch& touch, EventQueue& events);

/// Hands a driver event to the host, which offers it to the screen, the sounds and the sea lion,
/// and notes it in the run's log, which the browser reads with dispatched().
///
/// @note  Before hostBegin() it does nothing.
void hostDispatch(const DriverEvent& e);

/// Publishes the fed events whose time the pass has reached, each stamped with its fed time, as the
/// driver that detected it would have stamped it.
///
/// @note  A pass calls it before it reads the drivers' queues. Before hostBegin() it does nothing.
void hostFeed();

/// Starts a game from the game choice, as Play on its card does.
///
/// @param id  The game's id, such as "free-play" for the firmware's game or "star-hunt" for the
///            game the browser put into /games/star-hunt on the card.
/// @return    False for an id neither the firmware nor the card holds a game of. A game starts
///            only while the game choice shows, so a running game goes on and a single game starts
///            by itself. A game of the card that the host found broken does not start.
bool hostPlay(const char* id);

/// Runs the host's and its screens' part of a pass, as the main loop does after the events.
///
/// @note  Before hostBegin() it does nothing.
void hostPass();

/// Gets the interpreter that runs the host's game, nullptr while no game runs.
GameInterpreter* hostInterpreter();
