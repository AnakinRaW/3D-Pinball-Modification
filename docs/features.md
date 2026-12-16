# Features

The modification keeps every feature of the stock machine and builds on it.

*Bold text marks something that is new to the machine or changes it markedly.*

## Games

| Feature | Stock machine | Modification |
|---|---|---|
| **Multiball** | None. | **Two balls may be in play at the same time.** Sensors in the drain see each ball in the store. A **seesaw separates the two balls** and releases one at a time into the plunger lane. [Drain](firmware/components/drain.md) |
| **Modes** | None. | A game splits its rules into **modes**, such as **a skill shot**, **the ball save** or the multiball. The ball save returns **a ball that drains soon after its launch** into the plunger lane. **Several modes run at the same time**. Each mode can set lights, the screen and music. [Modes](firmware/game-abstraction.md#modes), [game files](firmware/game-files.md#modes) |
| Rules | One built-in game, which the player wins or loses. | **Several games** lie on the memory card, each with rules, sounds and pictures. A new game needs no firmware build. **Up to four players** take turns. Each game **keeps a high-score list** with a name for each entry. [Game abstraction](firmware/game-abstraction.md), [game files](firmware/game-files.md) |

## Playfield

| Feature | Stock machine | Modification |
|---|---|---|
| **Scoop** | None. | **A scoop catches the ball** and holds it until the game **throws it out with a coil**. [Scoop](firmware/components/scoop.md) |
| **Rotating sea lion** | The sea lion in the middle of the playfield turns when the ball hits it. | **A shot that turns the sea lion scores**, by how far and in which direction it turns. [Magnetic rotary sensor](parts/magnetic-rotary/design.md) |
| **Stand-up targets** | None. | The playfield gets **stand-up targets**. The game sees every hit on one. [Hit targets](parts/contacts/design.md#stand-up-targets) |
| **Tracks** | Three of the four tracks see the ball and score it. | **All four tracks see the ball.** [IR ball sensing](parts/ir-reflective/design.md) |
| **Top lanes** | None. | **Three top lanes** each have a sensor and a light. The game sees every ball that rolls through one. [Light layout](parts/lighting/design.md#light-layout) |
| **Inlanes** | Two inlanes run beside the flippers on each side. | **Each of the four inlanes gets a light and a sensor**, so the game sees every ball that rolls through one. |
| Bells | The ball rings two bells. | Each bell becomes **a hit target**. The game sees every hit on it. [Hit targets](parts/contacts/design.md#hit-targets) |

## Display

| Feature | Stock machine | Modification |
|---|---|---|
| **Screen** | None. | **A 2.8 inch touch display** shows the score, pictures, animations and **videos**, over the whole screen or in a part of it. [Display](parts/display/design.md), [video player](firmware/components/video-player.md) |
| **Touch** | None. | A game reacts when the player **taps the screen**. The player **picks a game** on the screen. **A menu** at the right edge sets sound and lights during a game and **mutes the machine**. [Host screens](firmware/host-screens.md) |
| **Flipper buttons** | A knob on each side wall pushes its flipper. | The knobs still push the flippers. Each knob also presses a switch, so the knobs **work the screen as touch does**. Left and right move **a gold ring** from control to control. A press of both presses the control in the ring, so the menu, the dialogs and **the keyboard** need no finger. A choice in a game works the same way. In the game choice, left and right **turn the game cards**. A press of both starts the game. A game **reacts to the buttons**, such as a skill shot whose lit top lane moves on at each press. [Flipper buttons](firmware/components/screen.md#flipper-buttons), [events](firmware/game-files.md#events) |

## Lights

| Feature | Stock machine | Modification |
|---|---|---|
| Lamps | Single-colored LEDs light the playfield, switched only in groups. | Every light is **an RGB LED whose color the game sets**. **New lights** mark the tracks, the scoop, the targets, the top lanes and the goals of the game's modes. A light **blinks, pulses, fades or runs along several lights**. The effects of several modes **overlap**. [Lighting](parts/lighting/design.md), [lamps](firmware/components/lamps.md) |
| Ambient light | White strips light the sides of the playfield and the ceiling of the diorama. | **RGB strips** at the same places run **effects and palettes** along their whole length. |

## Sound

| Feature | Stock machine | Modification |
|---|---|---|
| Speaker | One sound plays at a time. An effect cuts off the background music, which then starts again from its beginning. | **The music and up to three effects play at once**. The music **goes on where an effect interrupted it**. [Sounds](firmware/components/sounds.md) |
| Sounds | Seven built-in sounds. | **Each game brings music and effects** as files on the SD card. **Each mode of a game can play different music**. |

[`use-cases.md`](use-cases.md) lists every use case in detail, each with the document that realizes it.
