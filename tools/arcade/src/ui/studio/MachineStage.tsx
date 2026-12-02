// The machine as the studio's tabs show it: in 3D where the view is on and the browser draws it, the
// drawing otherwise.
import { lazy, Suspense } from "preact/compat";
import { Drawing } from "../Drawing";
import type { Panel } from "./tabs";

// the 3D view and three.js load once a tab shows the machine in 3D
const View3D = lazy(() => import("../View3D").then((m) => ({ default: m.View3D })));

export function MachineStage({ model, state }: Panel) {
  return state.threeD.value ? (
    <Suspense fallback={<div class="stage" />}>
      <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} />
    </Suspense>
  ) : (
    <Drawing model={model} state={state} />
  );
}
