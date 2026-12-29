// The Lamps page's drawing: every section of the playfield as its wire from lamp to lamp with the
// LEDs' numbers, the open group as the order a run takes it, or the open strip as its LEDs with the gaps
// left empty. A click on a lamp picks it, and with
// "Wire by click" on it puts the lamp at the end of the open list, so clicking the lamps one after the
// other wires them in that order.
import { useEffect, useMemo } from "preact/hooks";
import { SECTIONS, STRIP_GROUPS } from "../../../../model/config";
import { alongWire, configLampName, drawingLampId, inGap, lampOf, type Strip, type Wiring } from "../../../../model/lamp-wiring";
import type { Point } from "../../../../model/playfield";
import type { Rgb } from "../../../../sim/lights";
import { createState, type Model } from "../../../../state";
import { Drawing } from "../../../Drawing";
import { COLORS, css, gapByClick, isSection, isStrip, ledsText, openList, pick, pickedLamp, pickedLed, pickLed } from "./wiring-state";

const BESIDE = 0.4; // how bright a section shows beside the open one
const FONT = 7; // mm, an LED's number in the open list
const FONT_BESIDE = 4.6; // mm, in the other sections
const RING = 8; // mm, the ring around the picked lamp
const LED_R = 2.6; // mm, an LED of the open strip, short of its neighbors

const ledsOf = (model: Model, strip: string) => {
  const id = Object.entries(model.hw.map.strips).find(([, g]) => g === strip)?.[0];
  return model.pf.strips.find((s) => s.id === id)?.leds ?? [];
};

// The open strip's LEDs, each to click, the ones in a gap empty. The ends of the gaps and the picked LED
// carry their numbers.
function StripLeds({ model, w, strip }: { model: Model; w: Wiring; strip: Strip }) {
  const leds = ledsOf(model, strip).slice(0, w.counts[strip]);
  const from = gapByClick.value;
  const named = new Set((w.gaps[strip] ?? []).flatMap(([first, n]) => [first, first + n - 1]));
  if (pickedLed.value !== null) named.add(pickedLed.value);
  return (
    <g class="strip-leds">
      {leds.map((led, i) => (
        <circle
          key={i}
          class={`${inGap(w, strip, i) ? "gap" : ""}${i === pickedLed.value || i === from ? " picked" : ""}`}
          data-led={i}
          cx={led.point[0]}
          cy={led.point[1]}
          r={LED_R}
          onPointerDown={(e) => e.stopPropagation()}
          onClick={() => pickLed(i)}
        >
          <title>{i}</title>
        </circle>
      ))}
      {[...named]
        .filter((i) => leds[i])
        .map((i) => (
          <text key={i} x={leds[i]!.point[0]} y={leds[i]!.point[1] - LED_R - 1} font-size={FONT}>
            {i}
          </text>
        ))}
    </g>
  );
}

// The wires over the drawing: each section's from lamp to lamp, the open one bright, or the open
// group's order.
function Wires({ model, w }: { model: Model; w: Wiring }) {
  const list = openList.value;
  const at = (name: string): Point | undefined => model.pf.lamps.find((l) => l.id === drawingLampId(name))?.point;
  const line = (names: string[]) => names.flatMap((n) => (at(n) ? [at(n)!.join(",")] : [])).join(" ");
  const tag = (name: string, text: string, open: boolean) => {
    const p = at(name);
    const size = open ? FONT : FONT_BESIDE;
    return (
      p && (
        <text key={name} class={open ? "" : "beside"} data-wired={name} x={p[0]} y={p[1] + size / 3} font-size={size}>
          {text}
        </text>
      )
    );
  };
  const group = isSection(list) || isStrip(list) ? null : (w.groups[list] ?? []);
  const sections = [...SECTIONS].sort((a, b) => Number(a === list) - Number(b === list));
  const picked = pickedLamp.value && !isStrip(list) ? at(pickedLamp.value) : undefined;
  return (
    <g class="lamp-wires">
      {sections.map((s) => (
        <polyline key={s} class={s === list ? "" : "beside"} data-wire={s} points={line(alongWire(w, s).map((l) => l.name))} style={{ stroke: css(COLORS[s]) }} />
      ))}
      {group && <polyline class="group" data-wire={list} points={line(group)} />}
      {picked && <circle class="picked" cx={picked[0]} cy={picked[1]} r={RING} />}
      {group
        ? group.map((n, i) => tag(n, String(i + 1), true))
        : sections.flatMap((s) => alongWire(w, s).map((l) => tag(l.name, ledsText(l.leds), s === list)))}
      {model.pf.lamps.map((l) => configLampName(l.id)).filter((n) => !lampOf(w, n)).map((n) => tag(n, "?", true))}
      {isStrip(list) && <StripLeds model={model} w={w} strip={list} />}
    </g>
  );
}

// The drawing without its ramps, every section in one color, on a state apart from the app's, so the
// other views keep theirs.
export function WireDrawing({ model, w }: { model: Model; w: Wiring }) {
  const list = openList.value;
  // the config's gaps say which LEDs show, in place of the drawing's
  const bare = useMemo<Model>(() => {
    const strips = model.pf.strips.map((s) => ({ ...s, leds: s.leds.map((led) => ({ ...led, hidden: false })) }));
    return { ...model, pf: { ...model.pf, strips } };
  }, [model]);
  const state = useMemo(() => {
    const s = createState(model);
    s.view.value = "studio"; // the drawing shows the lamps' colors as it does in the studio
    s.hiddenRamps.value = model.hw.map.ramps.map((r) => r.id);
    return s;
  }, [model]);
  useEffect(() => {
    const colors = new Map<string, Rgb>();
    const group = isSection(list) || isStrip(list) ? null : (w.groups[list] ?? []);
    for (const s of SECTIONS) {
      for (const l of w.lamps[s]) {
        const open = group ? group.includes(l.name) : s === list;
        colors.set(drawingLampId(l.name), COLORS[s]!.map((v) => Math.round(open ? v : v * BESIDE)) as Rgb);
      }
    }
    for (const g of STRIP_GROUPS) {
      const color = COLORS[g]!.map((v) => Math.round(g === list ? v : v * BESIDE)) as Rgb;
      ledsOf(model, g).forEach((led, i) => {
        if (i < (w.counts[g] ?? 0) && !inGap(w, g, i)) colors.set(led.id, color);
      });
    }
    state.glow.value = colors;
  }, [state, w, list]);

  const onPart = (id: string) => {
    const lamp = model.pf.lamps.find((l) => l.id === id || l.on === id);
    if (lamp) pick(configLampName(lamp.id));
    return true;
  };
  return <Drawing model={bare} state={state} onPart={onPart} lampNumbers={false} marks={<Wires model={model} w={w} />} />;
}
