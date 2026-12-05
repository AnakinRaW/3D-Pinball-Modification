# Slide test

The test shows whether slides described in YAML work on the screen. It runs in the Arcade, with the firmware's screen code compiled to WebAssembly. The format is the one [`game-files.md`](../firmware/game-files.md#screen) gives. The test is the third step of the first stage of [`game-files-plan.md`](game-files-plan.md#step-3-the-slides).

## Step 1: the slide class

- Widget structs that mirror the entries of `game.yml` one to one: `label`, `image`, `video`, `animation` and `rect`, and the host's `button`, `card` and `bulb`. Each holds its place and its size. `animate` names a property, a start, a target and a time. A widget with a `name` is found by that name. The code that shows the slide fills it and follows its presses.
- A class that builds LVGL objects from a list of widgets into the object it is handed. That object is a slide from `slide(layer)`, the overlay from `overlay()` or a host view. The caller deletes what the class built. When a mode ends, the mode deletes its overlay widgets and releases its pictures.
- Placeholders such as `"{score}"` bind to variables through LVGL's subjects. A narrow interface maps a name to a subject until the variable store exists. The host hands its values through the same interface.
- `button`, `card` and `bulb` draw through the host's controls. The controls move with the palette and the fonts from `host/views/` into `components/`, beside the screen. A game's slide then draws them without depending on the host.
- The labels take the host's fonts. Every widget takes the colors of the [host's palette](../firmware/host-screens.md#colors) by name, such as `gold`.
- Computer tests beside `test_screen` with its fake display, and their rows in [`testing.md`](../firmware/testing.md).

## Step 2: test YAMLs

1. The score as a bound label that counts up.
2. A picture with a text that fades in.
3. A video with a caption in front of it.
4. A sequence of pictures.
5. A card with a `button` and a `bulb`, as the host's screens draw them.

## Step 3: the screen in the Arcade

The WebAssembly module in `firmware/sim` takes LVGL, the screen component, the picture memory, the video player and the file system with a card held in memory. A simulated display driver copies LVGL's rectangles into a frame of 320 × 240 pixels, which the Arcade draws into a canvas. The whole game needs the same view later.

## Step 4: the slide reader

The slide reader fills the widget structs from a slide's file in a `YamlTree`, the tree the [config component](../firmware/components/config.md#the-file) reads its file into. Each error names the file, the line and the column. The host's layouts and the game's loader take the same reader. Computer tests read every widget and a file with each kind of error.

A test program in the module reads the test YAMLs through the reader. It shows the slides one after another while the score counts up. Since the program is C++, it runs on the Teensy unchanged.

## Step 5: evaluation

What works and what fails on the screen goes into `game-files.md`, into the loader's design and into the [first host layout](game-files-plan.md#step-4-the-first-host-layout).
