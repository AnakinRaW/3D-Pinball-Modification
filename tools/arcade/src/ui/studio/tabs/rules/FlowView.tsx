// The Flow on the stage: the modes as nodes in the columns of a ball's start, the play and a ball's
// end, the steps between them as pills, and the edges from what raises an event to what takes it. The
// base mode runs below as a band. A feature of the rule card or a mode's part narrows the Flow, and
// the check's marks stand on the modes. A click on a mode opens its file, a click on a step its line,
// and either brings forward the paths through it. The Flow zooms with a pinch or Ctrl and the wheel,
// and moves with the wheel, two fingers or a drag. The search fades what it does not find and brings
// each find into the middle in turn.
import { useEffect, useLayoutEffect, useMemo, useRef, useState } from "preact/hooks";
import { focus } from "../../state";
import { checked, shown } from "./check";
import { cardLines } from "./CardView";
import { titlesOf } from "./event-names";
import { curveOf, flowOf, narrowTo, opensPart, pathThrough, searchFlow, SIZE, type Flow, type FlowHit, type FlowStep } from "./flow";
import { Mark } from "./Mark";
import { drill, feature, openAt, openFile, openPath } from "./rules-state";
import { moment } from "./trace-state";
import { workspace } from "./workspace";

// the scales the Flow zooms between, the largest one a fit takes, and the least a new Flow opens at,
// whose words still read
const MIN_SCALE = 0.2;
const MAX_SCALE = 3;
const FIT_MAX = 1.25;
const READ_SCALE = 0.8;
// the factor a button's zoom step takes, and the zoom a pixel of the wheel's travel gives
const ZOOM_STEP = 1.25;
const WHEEL_ZOOM = 0.01;
// the room a fit leaves around the Flow, px
const FIT_PAD = 16;
// the travel of a press, px, that makes it a drag instead of a click
const DRAG_PX = 4;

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
      <button
        class={`rules-feat${feature.value === null ? " on" : ""}`}
        onClick={() => {
          feature.value = null;
          drill.value = [];
        }}
      >
        All
      </button>
      {lines.map((l, i) => (
        <button key={i} class={`rules-feat${feature.value === i ? " on" : ""}`} data-feature={i} onClick={() => {
            feature.value = feature.value === i ? null : i;
            drill.value = [];
          }}
        >
          {l.title}
        </button>
      ))}
    </span>
  );
}

interface View {
  s: number;
  x: number;
  y: number;
}

const clamp = (s: number) => Math.min(MAX_SCALE, Math.max(MIN_SCALE, s));

// Gets the view a Flow opens at in a stage of a size: across the stage's width, at a scale whose words
// still read, centered where it fits. whole fits the height as well, at any scale.
export function fitView(flow: Flow, w: number, h: number, whole = false): View {
  const across = (w - FIT_PAD * 2) / flow.width;
  const s = clamp(whole ? Math.min(FIT_MAX, across, (h - FIT_PAD * 2) / flow.height) : Math.min(FIT_MAX, Math.max(READ_SCALE, across)));
  return { s, x: Math.max(FIT_PAD, (w - flow.width * s) / 2), y: FIT_PAD };
}

// Gets the view zoomed by a factor around a point of the stage, which stays where it is.
export function zoomAt(v: View, factor: number, px: number, py: number): View {
  const s = clamp(v.s * factor);
  const k = s / v.s;
  return { s, x: px - (px - v.x) * k, y: py - (py - v.y) * k };
}

// Gets the view that brings a box into the middle of a stage, at a scale whose words still read.
export function centerOn(v: View, box: FlowHit, w: number, h: number): View {
  const s = Math.max(v.s, READ_SCALE);
  return { s, x: w / 2 - (box.x + box.w / 2) * s, y: h / 2 - (box.y + box.h / 2) * s };
}

// The modes whose part is open, as links back to the whole Flow and to each part before.
function Crumbs() {
  const list = drill.value;
  if (!list.length) return null;
  return (
    <div class="rules-crumbs" data-crumbs>
      <button data-crumb="all" onClick={() => (drill.value = [])}>
        ← All
      </button>
      {list.map((m, i) => (
        <button key={i} data-crumb={m} class={i === list.length - 1 ? "on" : ""} onClick={() => (drill.value = list.slice(0, i + 1))}>
          › {m}
        </button>
      ))}
    </div>
  );
}

export function FlowView() {
  const host = useRef<HTMLDivElement>(null);
  const [size, setSize] = useState({ w: 0, h: 0 });
  const [view, setView] = useState<View | null>(null);
  // the paths brought forward, from a click on an element or an edge
  const [path, setPath] = useState<{ ids: Set<string>; edges: Set<string> } | null>(null);
  const press = useRef<{ x: number; y: number; vx: number; vy: number; moved: boolean } | null>(null);
  // the search's text and the find in the middle
  const [query, setQuery] = useState("");
  const [at, setAt] = useState(0);
  const findBox = useRef<HTMLInputElement>(null);
  useEffect(() => {
    const el = host.current;
    if (!el) return;
    const measure = () => setSize({ w: el.clientWidth, h: el.clientHeight });
    measure();
    const o = typeof ResizeObserver === "undefined" ? null : new ResizeObserver(measure);
    o?.observe(el);
    // A pinch on a trackpad arrives as the wheel with Ctrl, and zooms. The wheel alone moves the Flow,
    // as two fingers on a trackpad do.
    const wheel = (e: WheelEvent) => {
      e.preventDefault();
      const r = el.getBoundingClientRect();
      setView((v) => {
        if (!v) return v;
        if (e.ctrlKey || e.metaKey) return zoomAt(v, Math.exp(-e.deltaY * WHEEL_ZOOM), e.clientX - r.left, e.clientY - r.top);
        return { ...v, x: v.x - e.deltaX, y: v.y - e.deltaY };
      });
    };
    el.addEventListener("wheel", wheel, { passive: false });
    // Ctrl+F searches the Flow, unless a text field or the editor holds the keys
    const find = (e: KeyboardEvent) => {
      if (!(e.ctrlKey || e.metaKey) || e.key.toLowerCase() !== "f") return;
      const t = document.activeElement;
      if (t && t !== findBox.current && (t.closest("input, textarea, select, .cm-editor") || (t as HTMLElement).isContentEditable)) return;
      e.preventDefault();
      findBox.current?.focus();
      findBox.current?.select();
    };
    window.addEventListener("keydown", find);
    return () => {
      o?.disconnect();
      el.removeEventListener("wheel", wheel);
      window.removeEventListener("keydown", find);
    };
  }, []);
  const whole = currentFlow();
  const problems = shown.value;
  const lines = cardLines(workspace.value?.files["game.yml"] ?? "");
  const line = feature.value === null ? null : lines[feature.value];
  // the mode whose part is open, while the whole Flow still holds it
  const opened = drill.value.at(-1) ?? null;
  const inWhole = !!opened && !!whole?.nodes.some((n) => n.mode === opened);
  // a feature of the card or a mode's part lays out the part of the Flow that builds it
  const keep = whole && inWhole ? narrowTo(whole, opened, []) : whole && line ? narrowTo(whole, line.explore, line.shots) : null;
  const rules = checked.value?.rules;
  const flow = keep && rules ? flowOf(rules, keep) : whole;
  const now = moment.value;
  const files = workspace.value?.files ?? null;
  const titles = useMemo(() => titlesOf(rules ?? null, files), [rules, files]);
  const found = flow ? searchFlow(flow, query, titles.mode) : null;
  // A new part, feature or game fits the Flow into the stage again, and an edit keeps the view.
  const shownKey = `${workspace.value?.key ?? ""}|${feature.value}|${drill.value.join(">")}`;
  useLayoutEffect(() => {
    if (flow && size.w > 0 && size.h > 0) setView(fitView(flow, size.w, size.h));
    setPath(null);
  }, [shownKey, size.w > 0 && size.h > 0, !!flow]);
  if (!flow) return <div class="rules-flow" ref={host} />;
  const v = view ?? { s: 1, x: FIT_PAD, y: FIT_PAD };
  const baseY = flow.height - SIZE.base - 4;
  // a path brought forward fades the rest, else a search fades what it does not find
  const fadesNode = (id: string) => (path ? !path.ids.has(id) : !!found && !found.hits.some((h) => h.id === id));
  const fadesEdge = (key: string) => (path ? !path.edges.has(key) : !!found && !found.edges.has(key));
  const faded = (id: string) => (fadesNode(id) ? " faded" : "");
  const current = found?.hits.length ? found.hits[at % found.hits.length]! : null;
  const hit = (id: string) => (!path && current?.id === id ? " hit" : "");
  const goTo = (h: FlowHit | null | undefined) => h && size.w && setView((x) => centerOn(x ?? v, h, size.w, size.h));
  const search = (text: string) => {
    setQuery(text);
    setAt(0);
    setPath(null);
    goTo(searchFlow(flow, text, titles.mode)?.hits[0]);
  };
  const step = (by: number) => {
    const n = found?.hits.length ?? 0;
    if (!n) return;
    const k = (((at + by) % n) + n) % n;
    setAt(k);
    setPath(null);
    goTo(found!.hits[k]);
  };
  const bring = (seed: { node: string } | { edge: string }) => setPath(pathThrough(flow, seed));
  const zoomBy = (f: number) => setView((x) => (x ? zoomAt(x, f, size.w / 2, size.h / 2) : x));
  return (
    <div
      class="rules-flow"
      ref={host}
      onPointerDown={(e) => {
        if ((e.target as Element).closest("button, .rules-zoom, .rules-crumbs, .rules-find, .rules-hit")) return;
        press.current = { x: e.clientX, y: e.clientY, vx: v.x, vy: v.y, moved: false };
        (e.currentTarget as HTMLElement).setPointerCapture?.(e.pointerId);
      }}
      onPointerMove={(e) => {
        const p = press.current;
        if (!p) return;
        const dx = e.clientX - p.x;
        const dy = e.clientY - p.y;
        if (!p.moved && Math.hypot(dx, dy) < DRAG_PX) return;
        p.moved = true;
        setView((x) => (x ? { ...x, x: p.vx + dx, y: p.vy + dy } : x));
      }}
      onPointerUp={() => {
        const p = press.current;
        press.current = null;
        // a click on the empty stage lets the paths go back
        if (p && !p.moved) setPath(null);
      }}
    >
      <Crumbs />
      <div class="rules-find">
        <input
          ref={findBox}
          data-filter="flow"
          value={query}
          placeholder="Search"
          onInput={(e) => search((e.currentTarget as HTMLInputElement).value)}
          onKeyDown={(e) => {
            if (e.key === "Enter") step(e.shiftKey ? -1 : 1);
            else if (e.key === "Escape") search("");
          }}
        />
        {found && (
          <>
            <span class={`count${found.hits.length ? "" : " none"}`} data-figure="flow-hits">
              {found.hits.length ? `${(at % found.hits.length) + 1}/${found.hits.length}` : "0"}
            </span>
            <button data-action="find-prev" onClick={() => step(-1)}>
              ‹
            </button>
            <button data-action="find-next" onClick={() => step(1)}>
              ›
            </button>
            <button data-action="find-clear" onClick={() => search("")}>
              ×
            </button>
          </>
        )}
      </div>
      <div class="rules-zoom">
        <button data-action="zoom-out" onClick={() => zoomBy(1 / ZOOM_STEP)}>
          −
        </button>
        <button data-action="zoom-fit" data-figure="zoom" onClick={() => size.w && setView(fitView(flow, size.w, size.h, true))}>
          {Math.round(v.s * 100)} %
        </button>
        <button data-action="zoom-in" onClick={() => zoomBy(ZOOM_STEP)}>
          +
        </button>
      </div>
      <div
        class="rules-flow-inner"
        data-scale={v.s.toFixed(3)}
        style={{ width: `${flow.width}px`, height: `${flow.height}px`, transform: `translate(${v.x}px, ${v.y}px) scale(${v.s})` }}
      >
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
            const key = `${e.from}>${e.to}`;
            // a wire out of a mode that ended in the traced moment fades with it
            const dim = !!now && e.from.startsWith("mode:") && now.ended.has(e.from.slice(5));
            const on = path?.edges.has(key);
            return (
              <g key={i} class={fadesEdge(key) ? "faded" : on ? "on" : ""}>
                <path d={c.d} class={`rules-wire${dim ? " dim" : ""}`} marker-end={`url(#rules-arrow-${dim ? "dim" : "blue"})`} data-edge={key} />
                <path d={c.d} class="rules-hit" data-hit={key} onClick={() => bring({ edge: key })} />
              </g>
            );
          })}
        </svg>
        {flow.edges.map((e, i) => {
          const c = e.label ? curveOf(flow, e) : null;
          const key = `${e.from}>${e.to}`;
          return c ? (
            <span key={i} class={`rules-elabel${fadesEdge(key) ? " faded" : ""}`} style={{ left: `${c.mid[0] + (e.points ? 0 : 26)}px`, top: `${c.mid[1]}px` }}>
              {e.label}
            </span>
          ) : null;
        })}
        {flow.nodes.map((n) => {
          const file = `modes/${n.mode}.yml`;
          const marks = problems.filter((p) => p.file === file);
          const mark = marks.length ? (marks.some((p) => p.severity !== "warning") ? "error" : "warning") : null;
          const state = now?.running.has(n.mode) ? " run" : now?.ended.has(n.mode) ? " ended" : "";
          // a mode that leads on or is led to opens its part, unless that part is the one open
          const part = whole && n.mode !== opened && opensPart(whole, n.mode);
          return (
            <button
              key={n.id}
              data-mode={n.mode}
              class={`rules-node${openPath.value === file ? " selected" : ""}${mark ? ` ${mark}` : ""}${state}${part ? " opens" : ""}${n.mode === opened ? " opened" : ""}${faded(n.id)}${hit(n.id)}`}
              data-node={n.mode}
              style={{ left: `${n.x}px`, top: `${n.y}px`, width: `${n.w}px`, height: `${n.h}px` }}
              onClick={() => {
                openFile(file);
                focus.value = n.mode;
                bring({ node: n.id });
              }}
              onDblClick={() => part && (drill.value = [...drill.value, n.mode])}
            >
              <Mark list={marks} cls="rules-badge" />
              <span class="t">
                <span class="rules-pr">{n.priority}</span>
                {n.mode}
              </span>
              {n.start && <span class="rules-ev">{n.start}</span>}
              {part && (
                <span
                  class="rules-open"
                  data-open={n.mode}
                  onClick={(e) => {
                    e.stopPropagation();
                    drill.value = [...drill.value, n.mode];
                  }}
                >
                  ›
                </span>
              )}
            </button>
          );
        })}
        {flow.steps.map((s) => {
          const figure = now?.counts.get(s.id) ?? `0/${s.target ?? "?"}`;
          return (
            <button
              key={s.id}
              class={`rules-step ${s.kind}${faded(s.id)}${hit(s.id)}`}
              data-step={s.id}
              style={{ left: `${s.x}px`, top: `${s.y}px`, width: `${s.w}px` }}
              onClick={() => {
                openStep(s);
                bring({ node: s.id });
              }}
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
            class={`rules-node base${openPath.value === `modes/${flow.base}.yml` ? " selected" : ""}`}
            data-node={flow.base}
            style={{ left: "0px", top: `${baseY}px`, width: `${flow.width}px`, height: `${SIZE.base}px` }}
            onClick={() => {
              openFile(`modes/${flow.base}.yml`);
              focus.value = flow.base;
              setPath(null);
            }}
          >
            <Mark list={problems.filter((p) => p.file === `modes/${flow.base}.yml`)} cls="rules-badge" />
            <span class="t">
              <span class="rules-pr">0</span>
              {flow.base}
            </span>
          </button>
        )}
      </div>
    </div>
  );
}

FlowView.Chips = Chips;
