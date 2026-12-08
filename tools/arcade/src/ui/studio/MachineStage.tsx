// The machine as the studio's tabs show it: in 3D where the view is on and the browser draws it, the
// drawing otherwise.
import { lazy, Suspense } from "preact/compat";
import { Drawing } from "../Drawing";
import type { PartActions } from "../View3D";
import type { Panel } from "./tabs";

// the 3D view and three.js load once a tab shows the machine in 3D
const View3D = lazy(() => import("../View3D").then((m) => ({ default: m.View3D })));

// A stage that sets things off with a click on a part hands its actions to both views. The drawing
// shows no coil's pull.
export function MachineStage({ model, state, onPart, pulled }: Panel & PartActions) {
  return state.threeD.value ? (
    <Suspense fallback={<div class="stage" />}>
      <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} onPart={onPart} pulled={pulled} />
    </Suspense>
  ) : (
    <Drawing model={model} state={state} onPart={onPart} />
  );
}
