# The studio

The studio makes games. Its bar holds the game it edits, a tab for each part of a game and the mode in focus. A tab fills the three columns below the bar: the left panel, the stage and the right panel. The storyboards behind this layout are the published Artifact "Arcade Storyboards", frames S1 to S6.

The studio's contents are provisional. Its first real use is a game such as Star Hunt written by hand in `game.yml` and played on the firmware's game runtime in WebAssembly. A tab grows from what that work shows is missing, never ahead of it.

## Building a tab

A tab is registered in [`tabs.tsx`](tabs.tsx) with up to three components, `left`, `stage` and `side`, each taking the model and the app's state. A tab still to be built shows `Placeholder` from `src/ui/Placeholder.tsx` on its stage.

- **A tab's code lives in a folder** `tabs/<key>/` beside the registry. Lights and Screens sit in `src/ui/Studio.tsx` and `src/ui/ScreenPanel.tsx` and move into such a folder when they next change.
- **The stage shows the machine through `MachineStage`**, the drawing or the machine in 3D, wherever a tab works on the playfield. A click on a part arrives in `state.picked`.
- **The focus is the mode a tab narrows to**, in [`state.ts`](state.ts). Rules sets it when a mode is picked. Screens, Lights and Sounds then show what lies on that mode's layer, and the chip in the bar clears it.
- **Rules and Play run on the firmware's game runtime in WebAssembly.** The runtime is not code yet, since `firmware/src/game/` holds only headers. Until it is, these tabs stay placeholders, and nothing in the Arcade imitates the runtime.
- **Rules edits each file of a game as a form, with a switch to its YAML text.** Both edit the same file, and the firmware's loader in WebAssembly reports each error with file, line and column.
- **A tab shows controls and figures.** An explanation belongs in a code comment, not in the app.
- **Each tab gets its tests** in `tests/studio-<key>.test.tsx`. `tests/app.test.tsx` keeps the bar and the tabs that existed before it.

## The tabs

| Tab | Shows | Needs |
|---|---|---|
| Rules | The game as a tree, the modes stacked by priority with the event that starts each, the selected file as a form, and the loader's errors. Shots and combos are laid out on the drawing | The game runtime |
| Screens | The machine's display with the slides of the game or of the mode in focus. The layout editor for YAML screens fills it | Built for the host's screens |
| Lights | The firmware's lamps with effects and light sequences, the current the machine draws, and the light show of the mode in focus as a timeline | Built for effects and sequences |
| Sounds | The sounds of the game or of the mode in focus, by the event that plays them, each with a play button | The sounds component in WebAssembly |
| Play | The game running, events raised by clicks on the machine, the players, the running modes and a timeline. A run saves as a test run of events and seed, which runs again after a change, and a replay of the machine runs the same way | The game runtime |
