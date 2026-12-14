// The app: the Features view with the list, the drawing or the machine in 3D, and the feature's or the
// part's card; the Games view with every source's games as cards, the picked one as its launch card; the Machine
// view with the real machine over USB; the studio with the game it edits in its tabs; the play view,
// which the Games view opens to play a game; and the Replays view, which plays the machine's replays.
import { lazy, Suspense } from "preact/compat";
import type { Model, State } from "./state";
import { GamesView } from "./ui/Games";
import { PlayView } from "./ui/play/Play";
import { ReplaysView } from "./ui/replays/Replays";
import { FeatureCard, FeatureList, PartCard, ThemeSwitch, TopBar } from "./ui/Panels";
import { useStudioClock } from "./ui/studio/tabs/lights/Lights";
import { MachineStage } from "./ui/studio/MachineStage";
import { StudioView } from "./ui/studio/StudioView";

// the Machine view and its pages load once the view opens
const MachineView = lazy(() => import("./ui/machine/Machine").then((m) => ({ default: m.MachineView })));

export function App({ model, state }: { model: Model; state: State }) {
  useStudioClock(model, state);
  const view = state.view.value;
  return (
    <div class="app">
      <TopBar state={state} />
      {view === "games" ? (
        <GamesView model={model} state={state} />
      ) : view === "machine" ? (
        <Suspense fallback={<main class="machine-view" />}>
          <MachineView model={model} />
        </Suspense>
      ) : view === "studio" ? (
        <StudioView model={model} state={state} />
      ) : view === "play" ? (
        <PlayView model={model} state={state} />
      ) : view === "replays" ? (
        <ReplaysView model={model} state={state} />
      ) : (
        <main class="features-view features-page">
          <FeatureList model={model} state={state} />
          <MachineStage model={model} state={state} />
          <div class="side">
            {state.inspected.value ? <PartCard model={model} state={state} /> : <FeatureCard model={model} state={state} />}
          </div>
        </main>
      )}
      <ThemeSwitch />
    </div>
  );
}
