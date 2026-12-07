// The studio's tabs, one for each part of a game, in the bar's order. A tab fills the three columns
// below the bar: the left panel, the stage in the middle and the right panel. A tab still to be built
// shows a placeholder on the stage.
import type { ComponentType } from "preact";
import type { Model, State } from "../../state";
import { Placeholder } from "../Placeholder";
import { LayoutFiles, LayoutProperties } from "./tabs/screens/LayoutEditor";
import { ScreenPanel, ScreenScenes } from "./tabs/screens/ScreenPanel";
import { LightsBrightness, LightsFiles, LightsSide, LightsStage, studio } from "./tabs/lights/Lights";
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
    left: ({ state }) => <LayoutFiles module={studio.lights.value} state={state} />,
    stage: ({ state }) => <ScreenPanel module={studio.lights.value} state={state} mode="edit" />,
    side: () => <LayoutProperties module={studio.lights.value} />,
  },
  {
    key: "lights",
    label: "Lights",
    left: LightsFiles,
    stage: LightsStage,
    side: LightsSide,
  },
  {
    key: "sounds",
    label: "Sounds",
    stage: todo("Sounds", "The sounds of the game or of the mode in focus, by the event that plays them"),
  },
  {
    key: "play",
    label: "Play",
    // The firmware's host and its screens run here as on the machine, until the game runtime
    // joins them.
    stage: ({ state }) => <ScreenPanel module={studio.lights.value} state={state} />,
    side: ({ model, state }) => (
      <>
        <ScreenScenes module={studio.lights.value} state={state} />
        <LightsBrightness model={model} />
      </>
    ),
  },
];

export const tabOf = (key: TabKey): Tab => TABS.find((t) => t.key === key) ?? TABS[0];
