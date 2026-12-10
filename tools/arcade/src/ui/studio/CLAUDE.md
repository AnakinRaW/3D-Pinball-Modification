# The studio

The studio makes games. Its bar holds the game it edits, a tab for each part of a game and the mode in focus. A tab fills the three columns below the bar: the left panel, the stage and the right panel. The storyboards behind this layout are the published Artifact "Arcade Storyboards", frames S1 to S6.

The studio's contents are provisional. Its first real use is a game such as Star Hunt written by hand in `game.yml` and played on the firmware's game runtime in WebAssembly. A tab grows from what that work shows is missing, never ahead of it.

## Building a tab

A tab is registered in [`tabs.tsx`](tabs.tsx) with up to three components, `left`, `stage` and `side`, each taking the model and the app's state. A tab still to be built shows `Placeholder` from `src/ui/Placeholder.tsx` on its stage.

- **A tab's code lives in a folder** `tabs/<key>/` beside the registry, as Lights does in `tabs/lights/` and Screens in `tabs/screens/`.
- **The stage shows the machine through `MachineStage`**, the drawing or the machine in 3D, wherever a tab works on the playfield. A click on a part arrives in `state.picked`, or in the tab's `onPart` where the tab acts on the part, as Simulate does.
- **The focus is the mode a tab narrows to**, in [`state.ts`](state.ts). Rules sets it when a mode is picked. Screens, Lights and Sounds then show what lies on that mode's layer, and the chip in the bar clears it.
- **Rules and Simulate run on the firmware's game runtime in WebAssembly.** The runtime is not code yet, since `firmware/src/game/` holds only headers. Until it is, Rules stays a placeholder and Simulate runs the firmware's host with its screens. Nothing in the Arcade imitates the runtime.
- **Rules edits each file of a game as a form, with a switch to its YAML text.** Both edit the same file, and the firmware's loader in WebAssembly reports each error with file, line and column.
- **An editing tab has one frame.** The left panel lists the files and the parts of the open one, the stage previews the open file, and the right panel holds the properties of the part picked with the reader's mistakes. The file's YAML opens beside the preview with a Text button. Play in the bar of the stage hands the preview to the mouse as the player's input, and Edit takes it back. A simulation with a separate clock belongs in Simulate.
- **A text editor takes the theme's colors and the editor's zoom**, `editorColors` from `src/ui/editor-colors.ts` and `useEditorZoom` from [`editor-zoom.ts`](editor-zoom.ts). A tab with a history of changes takes Ctrl+Z and Ctrl+Y through `useUndoKeys` from [`undo-keys.ts`](undo-keys.ts).
- **A tab shows controls and figures.** An explanation belongs in a code comment, not in the app.
- **Each tab gets its tests** in `tests/studio-<key>.test.tsx`. `tests/app.test.tsx` keeps the bar and the tabs that existed before it.

## The tabs

| Tab | Shows | Needs |
|---|---|---|
| Rules | The game as a tree, the modes stacked by priority with the event that starts each, the selected file as a form, and the loader's errors. Shots and combos are laid out on the drawing | The game runtime |
| Screens | The layout files and their widgets on the left, the open file on the machine's display in the scenes that build from it, every page of the host by its group, Play to work the pages as on the touch panel, and the keys of the picked widget with the reader's mistakes on the right | Built for the host's layout files and the slides of the firmware's built-in games. The slides of a game on the card or in the repository follow with the loader |
| Lights | The playground's effect and stack, the LED places' anchors, or the open show's tracks and steps on the left, the machine above the open show's timeline, and the clock, the picked anchor or the keys of the picked step with the show player's mistakes, and the current on the right | Built for the playground and the Arcade's shows. The show of the mode in focus follows with the game runtime |
| Sounds | The sounds of the game or of the mode in focus, by the event that plays them, each with a play button | The sounds component in WebAssembly |
| Simulate | The machine in 3D beside its display, a power switch that starts the firmware's host on a fresh module, the game picked in the bar running, events raised by clicks on the machine or by the ball of virtual play, the players, the running modes and a timeline. A run saves as a test run of events and seed, which runs again after a change, and a replay of the machine runs the same way | Runs the firmware's host, its screens and its stand-ins for the drivers' events. The rest needs the game runtime |
