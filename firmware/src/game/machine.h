// What a game may use of the machine: the components and the services, one field each. The host
// hands the same Machine to every game in start(). A new component becomes a further field here.
//
// Design: docs/firmware/game-abstraction.md, A game.
#pragma once

class Bumpers;
class FileSystem;
class GameDrain;
class GameJournal;
class GameLights;
class GameScoop;
class Lamps;
class RotatingSeaLion;
class Screen;
class SlideFiles;
class Sounds;
class VideoPlayer;

struct Machine {
    Screen& screen;                 // the slides, the overlay and the background on the display
    Sounds& sounds;                 // the music and the effects
    Lamps& lamps;                   // the playfield's and the cabinet's lights
    VideoPlayer& videoPlayer;       // the videos in a viewport on the screen
    FileSystem& files;              // the files in the game's directory on the card
    RotatingSeaLion& seaLion;       // the sea lion's shots and turns
    SlideFiles& slides;             // the slides the firmware carries, by their files' names
    GameLights* lights = nullptr;   // the light shows of the modes, nullptr where none plays
    GameDrain* drain = nullptr;     // the drain and its store of balls, nullptr where none is built
    GameScoop* scoop = nullptr;     // the scoop, nullptr where none is built
    GameJournal* journal = nullptr;   // takes the balls and the modes, nullptr for none
    Bumpers* bumpers = nullptr;   // the top bumpers and their lamps, nullptr where none is built
};
