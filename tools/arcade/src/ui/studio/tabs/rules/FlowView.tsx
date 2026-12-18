// The Flow on the stage: the modes as nodes in the columns of a ball's start, the play and a ball's
// end, the steps between them as pills, and the edges from what raises an event to what takes it. The
// base mode runs below as a band. A feature of the rule card narrows the Flow to its part, and the
// check's marks stand on the modes. A click on a mode opens its file, a click on a step its line.
import { useEffect, useRef, useState } from "preact/hooks";
import { focus } from "../../state";
import { markOf, shown } from "./check";
import { cardLines } from "./CardView";
import { curveOf, flowOf, narrowTo, SIZE, type Flow, type FlowStep } from "./flow";
import { checked } from "./check";
import { feature, openAt, openFile, openPath } from "./rules-state";
import { moment } from "./trace-state";
import { workspace } from "./workspace";

// the smallest scale the Flow is drawn at
const MIN_SCALE = 0.8;

// the last Flow that could be drawn, which stands while a mistake keeps the loader from reading the rules
let lastFlow: Flow | null = null;

function currentFlow(): Flow | null {
  const rules = checked.value?.rules;
  if (rules) lastFlow = flowOf(rules);
  return lastFlow;
}

// Opens the line that makes a step: a count's entry, or the action that lights a shot.
function openStep(s: FlowStep): void {
  const path = `modes/${s.owner}.yml`;
  if (s.line && s.line.file) {
    openAt(s.line.file, s.line.line);
    return;
  }
  const text = workspace.value?.files[path] ?? "";
  const i = text.split("\n").findIndex((l) => new RegExp(`\\b(?:light|light_random|rove)\\s+${s.name}\\b`).test(l));
  openAt(path, i >= 0 ? i + 1 : 1);
}

function Chips() {
  const lines = cardLines(workspace.value?.files["game.yml"] ?? "");
  if (lines.length === 0) return null;
  return (
    <span class="rules-chips">
      <button class={`rules-feat${feature.value === null ? " on" : ""}`} onClick={() => (feature.value = null)}>
        All
      </button>
      {lines.map((l, i) => (
        <button key={i} class={`rules-feat${feature.value === i ? " on" : ""}`} data-feature={i} onClick={() => (feature.value = feature.value === i ? null : i)}>
          {l.title}
        </button>
      ))}
    </span>
  );
}

export function FlowView() {
  const host = useRef<HTMLDivElement>(null);
  const [width, setWidth] = useState(0);
  useEffect(() => {
    const el = host.current;
    if (!el) return;
    const measure = () => setWidth(el.clientWidth);
    measure();
    const o = typeof ResizeObserver === "undefined" ? null : new ResizeObserver(measure);
    o?.observe(el);
    return () => o?.disconnect();
  }, []);
  const whole = currentFlow();
  const problems = shown.value;
  const lines = cardLines(workspace.value?.files["game.yml"] ?? "");
  const line = feature.value === null ? null : lines[feature.value];
  // a feature of the card lays out the part of the Flow that builds it
  const keep = whole && line ? narrowTo(whole, line.explore, line.shots) : null;
  const rules = checked.value?.rules;
  const flow = keep && rules ? flowOf(rules, keep) : whole;
  const now = moment.value;
  // the Flow fits the stage's width down to a size whose words still read, and scrolls beyond it
  const scale = flow && width ? Math.max(MIN_SCALE, Math.min(1.25, (width - 8) / flow.width)) : 1;
  if (!flow) return <div class="rules-flow" ref={host} />;
  const baseY = flow.height - SIZE.base - 4;
  return (
    <div class="rules-flow" ref={host}>
      <div style={{ width: `${flow.width * scale}px`, height: `${flow.height * scale}px` }}>
      <div class="rules-flow-inner" style={{ width: `${flow.width}px`, height: `${flow.height}px`, transform: `scale(${scale})` }}>
        {flow.columns.map((c) => (
          <div key={c.column} class="rules-colhead" style={{ left: `${c.x}px`, width: `${c.w}px` }}>
            {c.column === "start" ? "Ball start" : c.column === "play" ? "Play" : "Ball end"}
          </div>
        ))}
        <svg class="rules-wires" width={flow.width} height={flow.height}>
          <defs>
            {["blue", "dim"].map((k) => (
              <marker key={k} id={`rules-arrow-${k}`} viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto">
                <path d="M0,0 L10,5 L0,10 z" class={`rules-head-${k}`} />
              </marker>
            ))}
          </defs>
          {flow.edges.map((e, i) => {
            const c = curveOf(flow, e);
            if (!c) return null;
            // a wire out of a mode that ended in the traced moment fades with it
            const faded = !!now && e.from.startsWith("mode:") && now.ended.has(e.from.slice(5));
            return <path key={i} d={c.d} class={`rules-wire${faded ? " dim" : ""}`} marker-end={`url(#rules-arrow-${faded ? "dim" : "blue"})`} data-edge={`${e.from}>${e.to}`} />;
          })}
        </svg>
        {flow.edges.map((e, i) => {
          const c = e.label ? curveOf(flow, e) : null;
          return c ? (
            <span key={i} class="rules-elabel" style={{ left: `${c.mid[0] + 26}px`, top: `${c.mid[1]}px` }}>
              {e.label}
            </span>
          ) : null;
        })}
        {flow.nodes.map((n) => {
          const path = `modes/${n.mode}.yml`;
          const mark = markOf(problems, path);
          const state = now?.running.has(n.mode) ? " run" : now?.ended.has(n.mode) ? " ended" : "";
          return (
            <button
              key={n.id}
              data-mode={n.mode}
              class={`rules-node${openPath.value === path ? " selected" : ""}${mark ? ` ${mark}` : ""}${state}`}
              data-node={n.mode}
              style={{ left: `${n.x}px`, top: `${n.y}px`, width: `${n.w}px`, height: `${n.h}px` }}
              onClick={() => {
                openFile(path);
                focus.value = n.mode;
              }}
            >
              {mark && <span class={`rules-badge ${mark}`}>{mark === "error" ? "✖" : "▲"}</span>}
              <span class="t">
                <span class="rules-pr">{n.priority}</span>
                {n.mode}
              </span>
              {n.start && <span class="rules-ev">{n.start}</span>}
            </button>
          );
        })}
        {flow.steps.map((s) => {
          const figure = now?.counts.get(s.id) ?? `0/${s.target ?? "?"}`;
          return (
            <button
              key={s.id}
              class={`rules-step ${s.kind}`}
              data-step={s.id}
              style={{ left: `${s.x}px`, top: `${s.y}px`, width: `${s.w}px` }}
              onClick={() => openStep(s)}
            >
              {s.kind === "count" ? (
                <>
                  {s.name} <span class="prog">{figure}</span>
                  <span class="own">{s.owner}</span>
                </>
              ) : (
                <>{s.name} lit</>
              )}
            </button>
          );
        })}
        {flow.base && (
          <button
            class={`rules-node base${openPath.value === `modes/${flow.base}.yml` ? " selected" : ""}${markOf(problems, `modes/${flow.base}.yml`) ? ` ${markOf(problems, `modes/${flow.base}.yml`)}` : ""}`}
            data-node={flow.base}
            style={{ left: "0px", top: `${baseY}px`, width: `${flow.width}px`, height: `${SIZE.base}px` }}
            onClick={() => {
              openFile(`modes/${flow.base}.yml`);
              focus.value = flow.base;
            }}
          >
            <span class="t">
              <span class="rules-pr">0</span>
              {flow.base}
            </span>
          </button>
        )}
      </div>
      </div>
    </div>
  );
}

FlowView.Chips = Chips;
