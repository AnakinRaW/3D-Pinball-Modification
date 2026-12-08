// The studio's Lights tab on the firmware's lamps component, lighting driver and show player in
// WebAssembly. The left panel lists the playground and the light shows of tools/arcade/lights. Below
// the list it holds the playground's effect and its stack of running effects with a way into the LED
// places, the strips' anchors of the LED places, or the tracks and steps of the open show with Undo,
// Redo and Save. The stage shows the machine and, under it, the open show as a timeline with its YAML
// beside it. The right panel holds the playground's clock and profile, the picked anchor, or the
// properties of the step picked with the player's mistakes, and the current the machine draws. The
// Screens tab runs on the same module.
import { useEffect, useRef, useState } from "preact/hooks";
import { ADAPTERS } from "../../../../model/current";
import type { LightsModule } from "../../../../sim/lights";
import { problemLine } from "../../../../sim/shows";
import type { Model, State } from "../../../../state";
import { CurrentReadout } from "../../../CurrentReadout";
import { MachineStage } from "../../MachineStage";
import { tab } from "../../state";
import { useUndoKeys } from "../../undo-keys";
import "./lights.css";
import {
  adapter,
  advance,
  ambientBrightness,
  cap,
  chains,
  ensureLoaded,
  FRAME_MS,
  lights,
  nowMs,
  playfieldBrightness,
  running,
  setView,
  speed,
  status,
} from "./lights-state";
import {
  clearPlayground,
  EffectPanel,
  hidePlayground,
  PlaygroundEffects,
  layers,
  pickPlaygroundTarget,
  PlaygroundStatus,
  selection,
  showPlayground,
  tried,
  triedSteps,
} from "./Playground";
import { addStep, applyChange, showOf } from "./show-edit";
import {
  canRedo,
  canUndo,
  editShow,
  openShow,
  openText,
  parkShow,
  playhead,
  redoShow,
  reloadShow,
  runClock,
  savedShows,
  saveShow,
  selectedStep,
  selectedTrack,
  setShowText,
  showInfo,
  showTexts,
  foldedTracks,
  showHeight,
  textShown,
  textWidth,
  undoShow,
} from "./show-state";
import { closePlaces, openPlaces, PlaceProps, placesChanged, PlacesList, placesOpen, redoPlaces, undoPlaces, usePlacePicks } from "./Places";
import { ShowText } from "./ShowText";
import { StepProps, setStepTarget } from "./StepProps";
import { shiftDown, targetOf, trackShift } from "./targets";
import { ShowBar, stepLabel, Timeline, trackCount } from "./Timeline";

export { targetLabel, targetOf, type TargetRef } from "./targets";
export type { Layer } from "./Playground";

const MAX_STEP_MS = 100; // a pass of the loop never advances the clock further, so a hidden tab does not jump

// Opens a show by its name, or the playground for null. A show puts the clock at its start and
// pauses it, and the playground's effects leave the lamps until the playground opens again.
export function openLightsFile(name: string | null): void {
  closePlaces();
  if (openShow.value === name) return;
  const m = lights.value;
  const fromPlayground = openShow.value === null;
  openShow.value = name;
  selectedStep.value = null;
  selectedTrack.value = 0;
  playhead.value = 0;
  if (!m) return;
  if (name === null) {
    m.showStop();
    showInfo.value = null;
    showPlayground(m);
    running.value = true;
    advance(m, FRAME_MS);
    return;
  }
  if (fromPlayground) hidePlayground(m);
  running.value = false;
  reloadShow();
}

// Adds a step to the open show on the track picked at the playhead: steady white on the playfield
// for a second.
function addDefaultStep(): void {
  const added = addStep(openText(), [
    ["at", Math.round(playhead.value / 10) * 10],
    ["track", selectedTrack.value],
    ["lamps", "playfield"],
    ["effect", "set"],
    ["a", "white"],
    ["for", 1000],
  ]);
  if (!added) return;
  editShow(added.change);
  selectedStep.value = added.index;
}

export function LightsFiles({ model, state }: { model: Model; state: State }) {
  const [said, setSaid] = useState("");
  useUndoKeys(
    () => (placesOpen.value ? undoPlaces(state) : undoShow()),
    () => (placesOpen.value ? redoPlaces(state) : redoShow()),
  );
  const name = openShow.value;
  const text = openText();
  const show = showOf(text);
  const tracks = trackCount(show.steps);
  const m = lights.value;
  return (
    <aside class="list studio-controls lights-files">
      <h3>Files</h3>
      <ul class="lights-file-list">
        <li>
          <button class={name === null ? "active" : ""} data-file="" onClick={() => openLightsFile(null)}>
            Playground
          </button>
        </li>
        {Object.keys(showTexts.value).map((n) => (
          <li key={n}>
            <button class={n === name ? "active" : ""} data-file={n} onClick={() => openLightsFile(n)}>
              {n}.lights
              {showTexts.value[n] !== savedShows.value[n] && <span class="muted"> •</span>}
            </button>
          </li>
        ))}
      </ul>
      {name === null && placesOpen.value ? (
        <PlacesList state={state} model={model} />
      ) : name === null ? (
        <>
          <div class="actions">
            <button
              onClick={() => {
                if (m) clearPlayground(m);
              }}
            >
              Clear
            </button>
          </div>
          <h3>Effect</h3>
          <EffectPanel />
          <PlaygroundEffects />
          <button class="lights-places-open" data-action="led-places" title="Where the perimeter LEDs lie on the machine in 3D" onClick={() => openPlaces(state, () => openLightsFile(null))}>
            LED places
            {placesChanged(model, state) && " •"}
          </button>
        </>
      ) : (
        <>
          <div class="actions">
            <button data-action="undo" disabled={!canUndo(name)} onClick={undoShow}>
              Undo
            </button>
            <button data-action="redo" disabled={!canRedo(name)} onClick={redoShow}>
              Redo
            </button>
            <button data-action="save" disabled={text === savedShows.value[name]} onClick={() => void saveShow(name).then(setSaid)}>
              Save
            </button>
          </div>
          {said && <p class="muted">{said}</p>}
          <div class="lights-tracks-head">
            <h3>Tracks</h3>
            <button data-action="add-step" title="Add a step to the track picked at the playhead" onClick={addDefaultStep}>
              +
            </button>
          </div>
          <ol class="lights-tracks">
            {Array.from({ length: tracks }, (_, i) => tracks - 1 - i).map((track) => (
              <li key={track} data-track={track}>
                <div class="lights-track-row">
                  <button
                    class="lights-fold"
                    data-fold={track}
                    aria-expanded={!foldedTracks.value.includes(track)}
                    title={foldedTracks.value.includes(track) ? "Expand" : "Collapse"}
                    onClick={() => {
                      const rest = foldedTracks.value.filter((t) => t !== track);
                      foldedTracks.value = foldedTracks.value.includes(track) ? rest : [...rest, track];
                    }}
                  >
                    {foldedTracks.value.includes(track) ? "▸" : "▾"}
                  </button>
                  <button class={`lights-track-name${track === selectedTrack.value ? " active" : ""}`} onClick={() => (selectedTrack.value = track)}>
                    Track {track}
                  </button>
                </div>
                <ul hidden={foldedTracks.value.includes(track)}>
                  {show.steps
                    .filter((s) => s.track === track)
                    .map((s) => (
                      <li key={s.index}>
                        <button
                          class={s.index === selectedStep.value ? "active" : ""}
                          data-step={s.index}
                          onClick={() => {
                            selectedStep.value = s.index;
                            selectedTrack.value = s.track;
                          }}
                        >
                          <span class="muted">{(s.atMs / 1000).toFixed(2)}</span> {stepLabel(s)}
                        </button>
                      </li>
                    ))}
                </ul>
              </li>
            ))}
          </ol>
        </>
      )}
    </aside>
  );
}

const SHOW_MIN_PX = 120; // the bar and two rows of the timeline
const MACHINE_MIN_PX = 160; // what the machine keeps above the show

// The line between the machine and the show, which a drag moves to give the show more height or less.
function ShowGrip() {
  const press = (e: MouseEvent) => {
    e.preventDefault();
    const stage = (e.currentTarget as HTMLElement).parentElement!.getBoundingClientRect();
    const onMove = (m: MouseEvent) => {
      showHeight.value = Math.round(Math.min(stage.height - MACHINE_MIN_PX, Math.max(SHOW_MIN_PX, stage.bottom - m.clientY)));
    };
    const onUp = () => {
      window.removeEventListener("mousemove", onMove);
      window.removeEventListener("mouseup", onUp);
    };
    window.addEventListener("mousemove", onMove);
    window.addEventListener("mouseup", onUp);
  };
  return <div class="lights-grip" role="separator" aria-orientation="horizontal" data-testid="show-grip" onMouseDown={press} />;
}

const TEXT_MIN_PX = 240; // the text beside the timeline at its narrowest
const TIMELINE_MIN_PX = 200; // what the timeline keeps beside the text

// The line between the timeline and the show's text, which a drag moves to give the text more width
// or less.
function TextGrip() {
  const press = (e: MouseEvent) => {
    e.preventDefault();
    const work = (e.currentTarget as HTMLElement).parentElement!.getBoundingClientRect();
    const onMove = (m: MouseEvent) => {
      textWidth.value = Math.round(Math.min(work.width - TIMELINE_MIN_PX, Math.max(TEXT_MIN_PX, work.right - m.clientX)));
    };
    const onUp = () => {
      window.removeEventListener("mousemove", onMove);
      window.removeEventListener("mouseup", onUp);
    };
    window.addEventListener("mousemove", onMove);
    window.addEventListener("mouseup", onUp);
  };
  return <div class="lights-text-grip" role="separator" aria-orientation="vertical" data-testid="text-grip" onMouseDown={press} />;
}

export function LightsStage({ model, state }: { model: Model; state: State }) {
  const open = openShow.value !== null;
  return (
    <div class={`lights-stage${open ? " with-show" : ""}`}>
      <div class="lights-machine">
        <MachineStage model={model} state={state} />
      </div>
      {open && <ShowGrip />}
      {open && (
        <div class="lights-show" style={{ height: `${showHeight.value}px` }}>
          <ShowBar />
          <div class="lights-work" style={textShown.value ? { gridTemplateColumns: `minmax(0, 1fr) 6px ${textWidth.value}px` } : undefined}>
            <Timeline />
            {textShown.value && <TextGrip />}
            {textShown.value && <ShowText />}
          </div>
        </div>
      )}
    </div>
  );
}

// The adapter's rating and what the machine draws in the frame shown, beside the coils and the servo
// the readout fires.
function Current({ model }: { model: Model }) {
  const m = lights.value;
  if (!m || status.value !== "ready") return null;
  return (
    <>
      <div class="field">
        <span>Adapter</span>
        <div class="seg lights-adapter">
          {ADAPTERS.map((v) => (
            <button
              key={v}
              class={v === adapter.value ? "on" : ""}
              onClick={() => {
                if (m.setAdapter(v)) adapter.value = v;
              }}
            >
              {v} A
            </button>
          ))}
        </div>
      </div>
      <CurrentReadout hw={model.hw} adapter={adapter.value} chains={chains.value} capBrightness={cap.value} nowMs={nowMs.value} clockRuns={running.value} />
    </>
  );
}

// Appends the effect tried last to a show as steps at its start, and opens the show on the first.
function AddAsStep() {
  const names = Object.keys(showTexts.value);
  const [to, setTo] = useState(names[0] ?? "");
  const t = tried.value;
  return (
    <div class="field lights-add-as-step">
      <span>Show</span>
      <select data-field="add-to" value={to} onChange={(e) => setTo((e.currentTarget as HTMLSelectElement).value)}>
        {names.map((n) => (
          <option key={n} value={n}>
            {n}.lights
          </option>
        ))}
      </select>
      <button
        data-action="add-as-step"
        disabled={!t || !to}
        onClick={() => {
          if (!t) return;
          let text = showTexts.value[to] ?? "";
          let first: number | null = null;
          for (const keys of triedSteps(t, 0)) {
            const added = addStep(text, keys);
            if (!added) continue;
            text = applyChange(text, added.change);
            first ??= added.index;
          }
          setShowText(to, text, "edit");
          openLightsFile(to);
          selectedStep.value = first;
        }}
      >
        Add as step
      </button>
    </div>
  );
}

function Loading() {
  const st = status.value;
  return (
    <section class="card">
      <p class="eyebrow">Studio</p>
      <h2>{st === "loading" ? "Loading the firmware's lamps" : st === "missing" ? "The firmware's lamps are not built" : "The firmware's lamps did not start"}</h2>
      {st === "missing" && (
        <p>
          <code>npm run wasm</code>
        </p>
      )}
    </section>
  );
}

export function LightsSide({ model, state }: { model: Model; state: State }) {
  const m = lights.value;
  const open = openShow.value;
  const picked = state.picked.value;
  const seen = useRef(picked);

  useEffect(trackShift, []);
  usePlacePicks(model, state);
  // The open show goes back onto the lamps at the playhead as the tab shows, which also covers a
  // module that came up after the show was opened, and leaves them while another tab shows.
  useEffect(() => {
    if (m && openShow.value !== null) {
      running.value = false;
      reloadShow();
    }
    return parkShow;
  }, [m]);
  // a click on the machine sets the targets of the playground or of the step picked
  useEffect(() => {
    if (seen.current === picked) return;
    seen.current = picked;
    const t = targetOf(model, picked);
    if (!t) return;
    if (placesOpen.value) return;
    if (openShow.value === null) {
      pickPlaygroundTarget(t, shiftDown());
      return;
    }
    const s = showOf(openText()).steps.find((x) => x.index === selectedStep.value);
    if (s) editShow(setStepTarget(openText(), s, t, shiftDown()));
  }, [picked]);

  if (!m || status.value !== "ready") return <Loading />;
  const info = showInfo.value;
  return (
    <div class="lights-side">
      {open === null ? (
        <>
          <PlaygroundStatus model={model} state={state} />
          {placesOpen.value ? (
            <PlaceProps state={state} model={model} />
          ) : (
            <>
              <h3>Add as step</h3>
              <AddAsStep />
            </>
          )}
        </>
      ) : (
        <>
          <StepProps />
          <h3>Show</h3>
          <p class="muted" data-testid="show-summary">
            {info?.ok ? `${info.name || open} · ${info.tracks} tracks · ${info.effects} effects` : ""}
          </p>
          {info && info.problems.length > 0 && (
            <>
              <h3>Problems</h3>
              <ul class="errors" data-testid="show-problems">
                {info.problems.map((p) => {
                  const line = problemLine(`${open}.lights`, p);
                  return <li key={line}>{line}</li>;
                })}
              </ul>
            </>
          )}
        </>
      )}
      <h3>Current</h3>
      <Current model={model} />
    </div>
  );
}

// The brightness of the playfield's lamps and of the ambient strips, as the machine's settings give it.
// The sliders act on the module given, the studio's module where none is given. A module given as
// null leaves them standing, disabled.
export function LightsBrightness({ module }: { model?: Model; module?: Pick<LightsModule, "setBrightness"> | null }) {
  const m = module === undefined ? lights.value : module;
  if (!m && module === undefined) return null;
  const slider = (label: string, field: string, value: number, set: (v: number) => void) => (
    <label class="field">
      <span>{label}</span>
      <input
        type="range"
        data-field={field}
        min={0}
        max={1}
        step={0.05}
        value={value}
        disabled={!m}
        onInput={(e) => {
          set(Number((e.target as HTMLInputElement).value));
          m?.setBrightness(playfieldBrightness.value, ambientBrightness.value);
        }}
      />
      <output>{Math.round(value * 100)} %</output>
    </label>
  );
  return (
    <div class="group lights-brightness">
      {slider("Playfield", "playfield-brightness", playfieldBrightness.value, (v) => (playfieldBrightness.value = v))}
      {slider("Ambient", "ambient-brightness", ambientBrightness.value, (v) => (ambientBrightness.value = v))}
    </div>
  );
}

// Loads the module as the app starts, so the studio opens ready, and runs its clock in real time
// while the studio shows.
export function useStudioClock(model: Model, state: State) {
  const active = state.view.value === "studio";
  useEffect(() => {
    void ensureLoaded(model);
  }, []);
  useEffect(() => {
    if (!active) {
      setView(null);
      state.glow.value = null;
      return;
    }
    setView({ model, state });
    void ensureLoaded(model).then(() => {
      if (lights.value) advance(lights.value, 0);
    });
    let frame = 0;
    let last = performance.now();
    let carry = 0;
    const tick = (now: number) => {
      const dt = Math.min(now - last, MAX_STEP_MS);
      last = now;
      // Simulate runs a machine on a separate clock, so the studio's module waits meanwhile.
      if (lights.value && running.value && tab.value !== "simulate") {
        carry += dt * speed.value;
        const ms = Math.floor(carry);
        carry -= ms;
        if (ms > 0) runClock(ms);
      }
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(frame);
  }, [active]);
}

// the studio's module, its status, its stack of effects, its targets, its pace, its adapter and the
// open show
export const studio = { lights, status, layers, selection, running, adapter, openShow, showTexts, showInfo, playhead, selectedStep };
