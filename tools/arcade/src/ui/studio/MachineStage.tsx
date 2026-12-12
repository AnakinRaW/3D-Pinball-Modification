// The machine as the studio's tabs show it: in 3D where the view is on and the browser draws it, the
// drawing otherwise.
import { lazy, Suspense } from "preact/compat";
import { Drawing } from "../Drawing";
import type { PartActions } from "../View3D";
import type { Panel } from "./tabs";

// the 3D view and three.js load once a tab shows the machine in 3D
const View3D = lazy(() => import("../View3D").then((m) => ({ default: m.View3D })));

// A stage that sets things off with a click on a part hands its actions to both views. The drawing
// lights a part a coil pulls or whose sensor fired, and turns a turning part, without moving a coil's
// part.
export function MachineStage({ model, state, ...actions }: Panel & PartActions) {
  return state.threeD.value ? (
    <Suspense fallback={<div class="stage" />}>
      <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} {...actions} />
    </Suspense>
  ) : (
    <Drawing
      model={model}
      state={state}
      onPart={actions.onPart}
      moving={actions.moving}
      fired={new Set([...(actions.pulled ?? []), ...(actions.flashed ?? [])])}
      turned={actions.turned}
    />
  );
}
