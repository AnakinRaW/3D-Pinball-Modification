// The Machine view's Lights page: the playfield and the diorama drawn with their lamps and strips,
// where a click lights that lamp or strip alone on the machine, the patterns of the lights' station,
// and any playfield lamp picked by its place.
import { useMemo, useState } from "preact/hooks";
import type { Model } from "../../../state";
import { prepareSvg } from "../../Drawing";
import { machineModel } from "../drawing";
import { Card, Figure, Press, StationFrame } from "../station/Frame";
import { live, num, press, station, text, value } from "../station/session";

// the patterns, by the action that starts each and the name the firmware gives it while it runs
const PATTERNS = [
  { action: "all_on", label: "ALL ON", mode: "all on" },
  { action: "colors", label: "COLORS", mode: "colors" },
  { action: "demo", label: "DEMO", mode: "demo" },
  { action: "off", label: "OFF", mode: "off" },
];
// the strips by the drawing's firmware name, numbered as the station's STRIP takes them
const STRIPS: Record<string, number> = { perimeterLeft: 1, perimeterRight: 2, ceiling: 3 };
const LAMP_MIN_MM = 3; // the smallest ring a click finds, around a lamp drawn smaller
const STRIP_LED_MM = 2; // the dot of a strip's LED
const PLAYFIELD_MARGIN_MM = 6; // the drawing kept around the playfield's lamps and perimeters
const DIORAMA_MARGIN_X_MM = 40; // the drawing kept beside the ceiling
const DIORAMA_MARGIN_Y_MM = 55; // the drawing kept above and below the ceiling

type Box = [number, number, number, number];
type Point = [number, number];

// The box around the points with a margin, the drawing's whole box where there are none.
function boxAround(model: Model, points: Point[], mx: number, my: number): Box {
  if (points.length === 0) return model.pf.viewBox;
  const xs = points.map((p) => p[0]);
  const ys = points.map((p) => p[1]);
  const x = Math.min(...xs) - mx;
  const y = Math.min(...ys) - my;
  return [x, y, Math.max(...xs) + mx - x, Math.max(...ys) + my - y];
}

// the strips the drawing holds, each with its number, its name and its visible LEDs
function stripsOf(model: Model) {
  return model.pf.strips
    .filter((s) => STRIPS[s.firmware])
    .map((s) => ({
      id: s.id,
      name: s.label.split(/[(:]/)[0].trim(),
      number: STRIPS[s.firmware],
      leds: s.leds.filter((l) => !l.hidden),
    }));
}

// the playfield's box around its lamps and both perimeters, the diorama's around the ceiling
function boxesOf(model: Model): { playfield: Box; diorama: Box | null } {
  const strips = stripsOf(model);
  const lamps = model.pf.lamps.filter((l) => model.hw.spans.has(l.id)).map((l) => l.point);
  const perimeters = strips.filter((s) => s.number !== STRIPS.ceiling).flatMap((s) => s.leds.map((l) => l.point));
  const ceiling = strips.filter((s) => s.number === STRIPS.ceiling).flatMap((s) => s.leds.map((l) => l.point));
  return {
    playfield: boxAround(model, [...lamps, ...perimeters], PLAYFIELD_MARGIN_MM, PLAYFIELD_MARGIN_MM),
    diorama: ceiling.length ? boxAround(model, ceiling, DIORAMA_MARGIN_X_MM, DIORAMA_MARGIN_Y_MM) : null,
  };
}

interface Lit {
  place: number | null; // the playfield lamp lit alone
  strip: number | null; // the strip lit alone
}

// One part of the drawing, cut to a box, with a ring on every playfield lamp it shows and a row of
// dots along every strip it names. A click on either lights it alone.
function LightMap(props: { model: Model; box: Box; lamps: boolean; strips: number[]; lit: Lit; name: string }) {
  const { model, box, lit } = props;
  const markup = useMemo(
    () => ({ __html: prepareSvg(model.svg).replace(/(<svg[^>]*?)\sviewBox="[^"]*"/, `$1 viewBox="${box.join(" ")}"`) }),
    [model, box],
  );
  const waiting = station.value.waiting;
  const [x, y, w, h] = box;
  return (
    <div class="station-map" data-map={props.name} style={{ aspectRatio: `${w} / ${h}` }}>
      <div class="station-map-drawing" dangerouslySetInnerHTML={markup} />
      <svg class="station-map-lamps" viewBox={`${x} ${y} ${w} ${h}`} preserveAspectRatio="xMidYMid meet">
        {stripsOf(model)
          .filter((s) => props.strips.includes(s.number))
          .map((s) => (
            <g
              key={s.id}
              class={`station-map-strip${lit.strip === s.number ? " lit" : ""}`}
              data-strip={s.number}
              onClick={() => !waiting && press("strip", s.number)}
            >
              <title>{s.name}</title>
              <polyline class="station-map-strip-hit" points={s.leds.map((l) => l.point.join(",")).join(" ")} />
              {s.leds.map((l) => (
                <circle key={l.id} cx={l.point[0]} cy={l.point[1]} r={STRIP_LED_MM} />
              ))}
            </g>
          ))}
        {props.lamps &&
          model.pf.lamps.map((l) => {
            const span = model.hw.spans.get(l.id);
            if (!span) return null;
            const place = span.index + 1;
            return (
              <circle
                key={l.id}
                class={`station-map-lamp${lit.place === place ? " lit" : ""}`}
                data-lamp-place={place}
                cx={l.point[0]}
                cy={l.point[1]}
                r={Math.max(l.r, LAMP_MIN_MM)}
                onClick={() => !waiting && press("single", place)}
              >
                <title>
                  {span.name} ({place})
                </title>
              </circle>
            );
          })}
      </svg>
    </div>
  );
}

export default function Lights() {
  const model = machineModel.value;
  const boxes = useMemo(() => (model ? boxesOf(model) : null), [model]);
  const lamps = value("lamps");
  const [place, setPlace] = useState(1);
  const mode = text("mode");
  const on = live("lights");
  const lit: Lit = {
    place: on && text("lamp") ? num("place") : null,
    strip: on && mode === "strip" ? num("strip") : null,
  };
  const pick = (v: number) => setPlace(Math.max(1, Math.min(lamps ?? 1, v || 1)));
  const stripName = model && lit.strip ? stripsOf(model).find((s) => s.number === lit.strip)?.name : undefined;
  const alone = text("lamp") ? `${text("lamp")} (${num("place")} of ${lamps ?? 0})` : (stripName ?? (lamps === null ? null : "none"));
  return (
    <StationFrame device="lights" title="Lights">
      <Card title="Playfield" class="station-map-card">
        {model && boxes ? (
          <LightMap model={model} box={boxes.playfield} lamps strips={[STRIPS.perimeterLeft, STRIPS.perimeterRight]} lit={lit} name="playfield" />
        ) : (
          <p class="station-figure-value small">–</p>
        )}
      </Card>
      <div class="station-column">
        {model && boxes?.diorama && (
          <Card title="Diorama">
            <LightMap model={model} box={boxes.diorama} lamps={false} strips={[STRIPS.ceiling]} lit={lit} name="diorama" />
          </Card>
        )}
        <Card title="Patterns">
          <div class="station-patterns">
            {PATTERNS.map((p) => (
              <button
                key={p.action}
                class={`station-pattern ${p.action}${mode === p.mode ? " on" : ""}`}
                data-press={p.label}
                disabled={station.value.waiting}
                onClick={() => press(p.action)}
              >
                <span class="swatch" />
                {p.label}
              </button>
            ))}
          </div>
          <div class="station-figures">
            <Figure label="Running" value={mode} name="mode" />
            <Figure label="Lit alone" value={alone} name="lamp" />
          </div>
        </Card>
        <Card title="Lamp by place">
          <div class="station-lamp">
            <input
              type="range"
              min={1}
              max={Math.max(1, lamps ?? 1)}
              value={place}
              data-input="place-slider"
              onInput={(e) => pick(Number((e.target as HTMLInputElement).value))}
            />
            <input
              type="number"
              min={1}
              max={Math.max(1, lamps ?? 1)}
              value={place}
              data-input="place"
              onInput={(e) => setPlace(Number((e.target as HTMLInputElement).value))}
            />
            <Press label="Light" onPress={() => press("single", place)} />
          </div>
        </Card>
      </div>
    </StationFrame>
  );
}
