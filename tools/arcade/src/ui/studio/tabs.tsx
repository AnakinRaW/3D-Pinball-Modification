// The studio's tabs, one for each part of a game, in the bar's order. A tab fills the three columns
// below the bar: the left panel, the stage in the middle and the right panel. A tab still to be built
// shows a placeholder on the stage.
import type { ComponentType } from "preact";
import type { Model, State } from "../../state";
import { Placeholder } from "../Placeholder";
import { LayoutFiles, LayoutProperties } from "./tabs/screens/LayoutEditor";
import { ScreenScenes, ScreenPanel } from "./tabs/screens/ScreenPanel";
import { screensPlaying } from "./tabs/screens/screen-state";
import { LightsFiles, LightsSide, LightsStage, studio } from "./tabs/lights/Lights";
import { SimulateSide, SimulateStage } from "./tabs/simulate/Simulate";
import { RulesSide, RulesStage, RulesTree } from "./tabs/rules/Rules";
import { TraceLeft, TraceList } from "./tabs/trace/Trace";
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
    left: RulesTree,
    stage: RulesStage,
    side: RulesSide,
  },
  {
    key: "screens",
    label: "Screens",
    left: ({ state }) => <LayoutFiles module={studio.lights.value} state={state} />,
    stage: () => <ScreenPanel module={studio.lights.value} mode={screensPlaying.value ? "play" : "edit"} />,
    side: () => (
      <>
        <ScreenScenes module={studio.lights.value} />
        {!screensPlaying.value && <LayoutProperties module={studio.lights.value} />}
      </>
    ),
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
    key: "simulate",
    label: "Simulate",
    // The simulated machine runs the firmware's host and its screens as on the machine, and the
    // trace of its rules stands around them.
    left: TraceLeft,
    stage: SimulateStage,
    side: SimulateWithTrace,
  },
];

// Simulate's right panel: the trace above the machine's controls.
function SimulateWithTrace(panel: Panel) {
  return (
    <div class="trace-side">
      <TraceList />
      <SimulateSide {...panel} />
    </div>
  );
}

export const tabOf = (key: TabKey): Tab => TABS.find((t) => t.key === key) ?? TABS[0];
