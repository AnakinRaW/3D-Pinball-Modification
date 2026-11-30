// The app: the Features view with the list, the drawing or the machine in 3D, and the feature's or the
// part's card; the Games view with every source's games as covers below the picked one; the Machine
// view with the real machine over USB; and the studio with the game it edits, its
// Lights controls, the drawing in the firmware's colors, the clock with the layers and the current, or
// on its Screen tab the machine's display.
import { lazy, Suspense } from "preact/compat";
import type { Model, State } from "./state";
import { Drawing } from "./ui/Drawing";
import { GamesView } from "./ui/Games";
import { FeatureCard, FeatureList, PartCard, ThemeSwitch, TopBar } from "./ui/Panels";
import { panels, Splitter } from "./ui/Splitter";
import { ScreenPanel, ScreenScenes } from "./ui/ScreenPanel";
import { studio, StudioControls, StudioCurrent, StudioStatus, useStudioClock } from "./ui/Studio";

// the 3D view and three.js load after the page, so the drawing and the lists stand at once
const View3D = lazy(() => import("./ui/View3D").then((m) => ({ default: m.View3D })));
// the Machine view and its pages load once the view opens
const MachineView = lazy(() => import("./ui/machine/Machine").then((m) => ({ default: m.MachineView })));

export function App({ model, state }: { model: Model; state: State }) {
  useStudioClock(model, state);
  const view = state.view.value;
  const left =
    view === "studio" ? (
      <StudioControls model={model} state={state} />
    ) : (
      <FeatureList model={model} state={state} />
    );
  const side =
    view === "studio" ? (
      studio.subTab.value === "Screen" ? (
        <ScreenScenes module={studio.lights.value} state={state} />
      ) : (
        <>
          <StudioStatus model={model} state={state} />
          <StudioCurrent model={model} />
        </>
      )
    ) : state.inspected.value ? (
      <PartCard model={model} state={state} />
    ) : (
      <FeatureCard model={model} state={state} />
    );
  return (
    <div class="app">
      <TopBar state={state} />
      {view === "games" ? (
        <GamesView state={state} />
      ) : view === "machine" ? (
        <Suspense fallback={<main class="machine-view" />}>
          <MachineView />
        </Suspense>
      ) : view === "studio" ? (
        <main
          class="features-view resizable"
          style={{ gridTemplateColumns: `${panels.value.left}px 6px minmax(0, 1fr) 6px ${panels.value.right}px` }}
        >
          {left}
          <Splitter side="left" />
          {studio.subTab.value === "Screen" ? (
            <ScreenPanel module={studio.lights.value} state={state} />
          ) : state.threeD.value ? (
            <Suspense fallback={<div class="stage" />}>
              <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} />
            </Suspense>
          ) : (
            <Drawing model={model} state={state} />
          )}
          <Splitter side="right" />
          <div class="side">{side}</div>
        </main>
      ) : (
        <main class="features-view">
          {left}
          {state.threeD.value ? (
            <Suspense fallback={<div class="stage" />}>
              <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} />
            </Suspense>
          ) : (
            <Drawing model={model} state={state} />
          )}
          <div class="side">{side}</div>
        </main>
      )}
      <ThemeSwitch />
    </div>
  );
}
