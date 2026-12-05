// The studio's tabs, one for each part of a game, in the bar's order. A tab fills the three columns
// below the bar: the left panel, the stage in the middle and the right panel. A tab still to be built
// shows a placeholder on the stage.
import type { ComponentType } from "preact";
import type { Model, State } from "../../state";
import { Placeholder } from "../Placeholder";
import { LayoutPanel } from "./tabs/screens/LayoutEditor";
import { ScreenPanel, ScreenScenes } from "./tabs/screens/ScreenPanel";
import { studio, StudioControls, StudioCurrent, StudioStatus } from "./tabs/lights/Lights";
import { MachineStage } from "./MachineStage";
import type { TabKey } from "./state";

export interface Panel {
  model: Model;
  state: State;
}

export interface Tab {
  key: TabKey;
  label: string;
  left?: ComponentType<Panel>;
  stage: ComponentType<Panel>;
  side?: ComponentType<Panel>;
}

const todo = (title: string, shows: string) => () => <Placeholder title={title} shows={shows} />;

export const TABS: Tab[] = [
  {
    key: "rules",
    label: "Rules",
    stage: todo("Rules", "The game as a tree, the modes stacked by priority, and each file as a form with its YAML"),
  },
  {
    key: "screens",
    label: "Screens",
    left: () => <LayoutPanel module={studio.lights.value} />,
    stage: ({ state }) => <ScreenPanel module={studio.lights.value} state={state} />,
    side: ({ state }) => <ScreenScenes module={studio.lights.value} state={state} />,
  },
  {
    key: "lights",
    label: "Lights",
    left: StudioControls,
    stage: MachineStage,
    side: ({ model, state }) => (
      <>
        <StudioStatus model={model} state={state} />
        <StudioCurrent model={model} />
      </>
    ),
  },
  {
    key: "sounds",
    label: "Sounds",
    stage: todo("Sounds", "The sounds of the game or of the mode in focus, by the event that plays them"),
  },
  {
    key: "play",
    label: "Play",
    stage: todo("Play", "The game on the firmware's game runtime, with events raised by clicks on the machine"),
  },
];

export const tabOf = (key: TabKey): Tab => TABS.find((t) => t.key === key) ?? TABS[0];
