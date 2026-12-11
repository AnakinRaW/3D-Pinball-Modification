// Names the screen that leads the player between the games, from the boot film to the high scores.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include <stdint.h>

/// Which screen leads the player.
enum class HostStage : uint8_t {
    WAITING,            // the boot film plays
    LISTING,            // the card's games are being read
    NO_CARD,            // the notice that the card is missing
    CHOICE,             // the game choice
    CLOSING,            // the curtain closes before a game's start
    LAUNCHING,          // the launch card stands over the starting game
    PLAYING,            // a game runs
    ENDING,             // the question before the game ends
    RETURNING,          // the curtain closes before the game choice
    SETTINGS,           // the menu, reached from the game choice's gear
    LEVELS,             // Sound or Lights, reached from Settings or from the menu during a game
    MACHINE_SETTINGS,   // Machine settings, reached from the menu
    SERVICE,            // Service, reached from Settings
    CALIBRATING,        // the touch calibration, reached from Service
    RESTARTED,          // the notice that the machine restarted itself after a fault
    OUT_OF_MEMORY,      // the notice that a screen lacked memory and closed
    REPORT,             // the start report of the devices that failed at the start
    STATUS,             // the warning lights, reached from Settings, the menu or the start report
    WARNINGS,           // the warnings since the start, reached from the warning lights
    GAME_OVER,          // the players' scores once a game has ended
    CHOOSING,           // the known names for a player
    NAMING,             // the keyboard for a player's new name
    SAVING,             // every player has a name, and the game finishes its post-game phase
    HIGH_SCORES,        // the game's high scores with the countdown to Play again
    TEST_MENU,          // the operator test's menu, reached from Service
    TEST_STATION,       // a device's station of the operator test, reached from its menu or a tile
    GAME_LIST,          // the games of Game settings, reached from the menu
    GAME_SETTINGS,      // a game's settings and stats, reached from the games of Game settings
    RULES,              // a game's rule card, reached from the game choice or the menu
};
