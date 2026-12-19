// The trace of the rules of the game the host runs, for the Arcade's Studio: each event the
// interpreter took, the handlers it ran with their places in the game's files and the points they
// scored, and the game as it stood afterwards. The browser reads the steps with ruleTrace() and
// starts the running game from a ball and values with ruleSituation().
#pragma once
#include <stdint.h>

class GameInterpreter;

/// Follows the interpreter that runs the host's game, and hands it the trace's watch where it runs
/// without it.
///
/// @param game   The interpreter, nullptr while no game runs.
/// @param nowUs  The pass's time, from which the steps of a game that starts now count.
/// @note         Every pass, before and after the host's update, so the watch sees a game's first
///               event. A game built anew drops its watch, and the trace starts again with it.
void traceFollow(GameInterpreter* game, uint32_t nowUs);
