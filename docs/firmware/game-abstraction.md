# Game abstraction layer

The games are kept apart from the machine they run on. A game holds the rules of play, such as what a lane is worth or how long the ball save lasts. It sees the playfield only through components, such as the lanes, the scoop and the drain. Between the games and the machine sits the host, which lets one firmware carry several games. It gives every game the same interface to the machine and runs each through the same lifecycle. The host also carries the menu, where the player picks a game. A new game therefore needs no change to a driver. Every game reuses the same components.

## A game

A game holds all the rules and conditions for the player to collect points.

A game is driven two ways. `event()` is the game's handler for every event of a game component, and for the events of a service such as the controls driver's `TOGGLE_SWITCHED`. `update()` runs once per pass of the main loop and gets the current time. Both return as soon as their work is done, since [nothing in the loop may block](general-design.md#execution-model).

A game may bring files on the SD card, under `/games/<id>`. A game described in the file `game.yml` there needs no code: classes of the firmware run it, as [`game-files.md`](game-files.md) sets out.

The game gets a `Machine` struct, through which it reaches the game components and the hardware devices.

## Host

The host runs the games and is responsible for switching and starting them. It hands every game the same `Machine`, passes it the components' events and the current time, and moves it through its [lifecycle](#game-lifecycle). The firmware carries a built-in game, which runs without a memory card. The [host's screens](host-screens.md) are what the host shows at start-up and after a game.

The host performs the same sequence at every start of a game, machine power-up included:

1. It stops the running game and runs a clean-up procedure.
2. It prepares the new game by initializing things such as audio, display or lighting.
3. It starts the new game once the screen has cleared the stopped game's objects and pictures.

A ball still on the playfield carries on in the new game.

At start-up the host plays the machine's boot film once, before it launches the first game. The film is `/video/intro.rgb` with its sound `/audio/intro.wav`, both at the card's root and made as [`media.md`](../../assets/media.md#videos) gives. The host names the card's root to the [file system](components/file-system.md#paths) and plays the film through the [video player](components/video-player.md) on a slide that fills the screen. Once the film has ended, the host removes the slide. A card without the film ends it at once.

The coils the film fires pull on the machine as the screen shows them. The intro's script [`coils.py`](../../assets/videos/intro/blender/coils.py) writes their cues into [`boot-film-coils.h`](../../firmware/src/host/boot-film-coils.h).

The host does its start-up work while the film plays and shows its first screen only once the film has ended.

The bumpers fire only while a game is in its [Play](#game-lifecycle) phase. The host arms the contacts of the [solenoid driver](drivers/solenoid.md) when the phase begins and disarms them when it ends.

The host also carries the [screens](host-screens.md) on the touch display. There the player switches games or configures the machine.

The host can provide what all games share, such as settings the player changes in the menu. A game then needs no code for them.

The [operator test](operator-test.md#the-hosts-test-state) takes the machine from the host between games, while no game runs and the host's lights stay dark.

The host catches every [device fault](error-handling.md#device-faults), keeps the list of failed devices and handles them. Components and games see no fault. When the touch controller recovers, the host also calls `restart()` of the [display driver](drivers/display.md#device-faults), because the panel was reset with it.

## Game lifecycle

A game runs through phases. The host moves it from one phase to the next once the game signals that it is ready.

| Phase | What the game does | Begins with | Ends with |
|---|---|---|---|
| Stopped | gets no calls | boot, or `stop()` | `start()` |
| Intro | sets itself up afresh and runs its intro through `update()`, such as emptying the scoop and playing an intro sound | `start()`, which hands it the machine | `done()` returning true, such as once the intro sound has ended with the scoop empty. The host then calls `play()` |
| Play | plays through `event()` and `update()` | `play()` | `done()` returning true, for instance once its last ball drains. The host then calls `end()` |
| Post-game | shows its score | `end()` | `done()` returning true, with every name entry of the [high scores](#what-the-host-expects-of-a-game) done. The host then stops the game and shows its high scores |

## What the host expects of a game

Every game meets these requirements, whether it is written in C++ or in [`game.yml`](game-files.md):

- A game has at most four players. `players()` gives how many play, `currentPlayer()` whose turn it is and `score()` each player's score. The host reads the count and the scores after every pass while the game runs, for the [replay](replays.md), and once Play ends.
- A player joins during the first player's first ball, up to four. `joinable()` says when, and `addPlayer()` adds the player.
- A game shows its players where its slide puts the widget `players`, or not at all. [`game/players-strip.h`](../../firmware/src/game/players-strip.h) fills that widget from the game's players.
- A game keeps no high scores. The host keeps each game's list in `/games/<id>/highscores.yml`. After every game the host asks the players for their [names](../../firmware/src/host/views/post-game/choose-name-view.h), compares the scores with the list, writes it and shows it. Without a card, the built-in game's list lasts until power-off. The names the players entered stand in `/names.yml` at the card's root.
- The host also keeps the record of each champion category a game names, such as the most sea lion shots of one game.
- A game leaves the swipe from the right edge of the screen to the host. The swipe opens the host's [menu](../../firmware/src/host/views/in-game/edge-menu-view.h). A tap or a hold at the right edge reaches the game. The game draws up to the right edge.
- A game may bring a cover, a picture that the [game choice](../../firmware/src/host/views/games-view.h) shows for the game. The cover is `thumbnail.png` beside the game's `game.yml`. The host shows the `thumbnail.img` that `tools/picture.py` writes from it. Without a cover, the game choice shows the title alone.

## Modes

A game splits its rules into modes. A mode is a part of the rules that runs for a while, such as a skill shot after the launch, a ball save or a multiball. The game starts it. It ends when the game stops it or when it has done its part. A base mode runs at the lowest priority from the game's start to its stop. It holds the rules that last the whole game, such as the score and the next ball. The game plays its intro and end music through it.

The game keeps the modes that run in a mode stack. All modes in the stack run at the same time. Each mode has a priority, which sets its place in the stack. The place matters only where two modes want the same event: the higher one decides first whether it takes it. Between equal priorities the mode started later lies higher. The stack is a [priority list](general-design.md#priority-lists).

The mode stack gives each mode a key when it starts the mode. No two running modes share a key. A mode's key and priority form its layer, the type `Layer` of [`firmware/src/game/layer.h`](../../firmware/src/game/layer.h). A mode that lights [lamps](components/lamps.md#overlapping-effects), shows a [slide](components/screen.md#slides) or plays a [track](components/sounds.md#music) hands its layer to the component. The components know no modes. When the mode ends, each of those components removes what the mode's layer holds there. The mode's `stop()` ends whatever else it started.

The game hands every event to its modes from the highest priority down. A mode that takes an event returns true from `event()`, and the modes below it never see that event. The game's `update()` reaches every mode.

A mode ends itself by returning true from `done()`. The game stops it after the call in which it said so. No mode therefore leaves the stack while the game walks it. The game's `stop()` ends every mode.

The host sees no modes. It hands its events and the time to the game, and the game hands them to its stack.

## Playfield components

Every element of the playfield is a component. A game talks to the components and never to a hardware driver. A component can map multiple hardware elements together, such as one that combines an IR sensor, a light and a solenoid. An element with a single part is a component too, such as the drain's break beam. No event of a playfield driver therefore reaches a game. A service a game uses can be a component as well, such as the [file system](components/file-system.md) on the SD card or the game's [sounds](components/sounds.md).

A driver publishes a `DriverEvent`, and a game gets a `PinballEvent`. Both carry the moment of detection, a type, a source and a payload.

The host hands each driver event to the components' `translate()` one after the other, until one of them takes it. A component that takes a driver event need not make a pinball event of it. The host passes the game only the pinball events the components made.

A component may make several pinball events of one driver event.

A component with timed work, such as the [drain](components/drain.md)'s wait for a released ball, does it in `update()`. The host calls `update()` of every component once per pass of the main loop, before the game's `update()`, and in every phase of the game. The host passes the pinball events of both `translate()` and `update()` to the game. A component without timed work keeps the default `update()`, which makes no events.

[`game/pinball-event.h`](../../firmware/src/game/pinball-event.h) holds the pinball events and their types, and [`game/component.h`](../../firmware/src/game/component.h) holds `Component`. Components are described under [`components/`](components/).

## Saved data

A game's assets and other data lie in its directory on the SD card. Assets are files the [storage driver](drivers/storage.md) only reads. A game writes its other data into ordinary files of its directory, as [storage](drivers/storage.md#writing) describes. The host writes the game's high scores there as well, into `highscores.yml`. A file missing on the card is created by its first write.

A game writes to the card only outside Play. A game keeps what it saves in RAM during Play and writes it in `end()`.

## Interfaces

A game implements [`Game`](../../firmware/src/game/game.h), and `GAMES` there lists the games the firmware carries. The host hands every game the [`Machine`](../../firmware/src/game/machine.h). The host is [`GameHost`](../../firmware/src/host/game-host.h).

```cpp
// the three top roll-over lanes, each with its IR channel
class TopLanes : public Component {
public:
    // an IR event of a lane's channel becomes LanePassed, with the lane as its source
    bool     translate(const DriverEvent& in, PinballEvents& out) override;
    uint32_t passedAt(uint8_t lane) const;       // gets when a ball last rolled through a lane
};

// a part of a game's rules that runs for a while; the game runs it
class Mode {
public:
    virtual ~Mode() = default;

    virtual uint8_t priority() const = 0;           // its place in the stack
    uint8_t key() const;                            // the key the mode stack gave it at its start; no other running mode has it
    Layer layer() const;                            // its key and priority, which the lamps, the screen and the sounds take

    virtual void start(Machine& machine) = 0;       // sets the mode up
    virtual void stop() {}                          // ends what the mode started beyond its lamps, slide and track
    virtual bool event(const PinballEvent& e) = 0;  // handles an event; true takes it, and the modes below never see it
    virtual void update(uint32_t now) {}            // once per pass of the loop
    virtual bool done() const { return false; }     // true once the mode has ended itself
};

// the modes of a game that run, ordered by priority
class ModeStack {
public:
    void start(Mode& mode, Machine& machine);   // starts a mode and puts it at its priority; nothing when it already runs
    void stop(Mode& mode);                      // ends a mode, then has the lamps, the screen and the sounds remove what it holds
    void stopAll();                             // ends every mode, the game's stop() calls it
    void stopAllBut(Mode& kept);                // ends every mode but kept, such as the base mode at the end of Play
    bool running(const Mode& mode) const;       // gets whether a mode runs

    void event(const PinballEvent& e);          // hands an event down from the highest priority until a mode takes it, then stops those whose done() is true
    void update(uint32_t now);                  // runs every mode, then stops those whose done() is true
};
```

## An example game

[`firmware/gist/game-abstraction.cpp`](../../firmware/gist/game-abstraction.cpp) holds an example game: three balls, 100 points a lane, a base mode that runs the whole game and a ball save after each launch.
