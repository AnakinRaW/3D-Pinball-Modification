// The machine in 3D, the model assets/cgi/machine.glb holds, shown with three.js. A drag orbits, the wheel
// zooms and a right drag pans. A click on a part works as a click on the drawing does: it selects the
// feature that shows the part or opens its card, and in the studio it picks the effect's target. The marked
// parts glow. The lamps light in fixed colors, and in the studio in the colors the firmware sends.
import "@fontsource/bungee/latin-400.css";
import { effect, type ReadonlySignal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { EffectComposer } from "three/examples/jsm/postprocessing/EffectComposer.js";
import { OutputPass } from "three/examples/jsm/postprocessing/OutputPass.js";
import { RenderPass } from "three/examples/jsm/postprocessing/RenderPass.js";
import { UnrealBloomPass } from "three/examples/jsm/postprocessing/UnrealBloomPass.js";
import { featureAt } from "../model/features";
import { resolveItem } from "../model/part-card";
import { shortName } from "../model/playfield";
import { watchesMachine, type Model, type State } from "../state";
import { SCREEN_HEIGHT, SCREEN_WIDTH, rgb565ToRgba, type ScreenModule } from "../sim/screen";
import { loadMachine, type Machine } from "../three/model";
import { RampSwitch } from "./RampSwitch";
import { targetOf } from "./studio/tabs/lights/Lights";

const FRAME = "cabinet";
const ROOM_GRAY = new THREE.Color("#a3abbb"); // the light gray the room behind the machine leans toward
const FLOOR = "#7b746c"; // the floor under the machine, a warm gray
const DRAG_PX = 4;
// The callout of a marked part, in screen pixels: how high its label stands over the part, how far out it
// leans and how much farther each label of a stack leans, the gap between stacked labels, the label's height,
// its width per character and its padding, and how fast a label glides to a new place.
const CALLOUT = { rise: 70, out: 34, fan: 20, gap: 10, plate: 28, char: 10.4, pad: 40, glide: 0.25 };
// The studio's lamps and LEDs glow past their edges: how strong the glow, how far it spreads, and how
// bright a pixel has to be to glow, past the brightness the screen shows as white.
const BLOOM = { strength: 0.9, radius: 0.55, threshold: 0.85 };
const SAMPLES = 4; // the samples a pixel's edges are smoothed with while the glow is drawn
// the band at the view's top that the ramp pills cover, which a label keeps out of by standing below its part
const PILLS_PX = 60;
const SVG = "http://www.w3.org/2000/svg";

interface Mark {
  label: string;
  anchor: THREE.Vector3;
  g: SVGGElement;
  at: [number, number] | null; // where its label's near lower corner stands, gliding toward its place
}

// the camera's places, as its position and the point it looks at, in millimeters
const VIEWS: Record<string, { pos: [number, number, number]; at: [number, number, number] }> = {
  Player: { pos: [115, 330, 760], at: [115, 10, 180] },
  Top: { pos: [115, 720, 215], at: [115, 0, 214] },
  Side: { pos: [470, 300, 520], at: [115, 0, 200] },
  Close: { pos: [115, 190, 330], at: [115, 0, 110] },
  Diorama: { pos: [115, 165, 360], at: [115, 125, 0] },
};

// The view builds its scene once, so a live update of this code would leave the running scene on the old
// code. The page loads again instead.
if (import.meta.hot) import.meta.hot.accept(() => location.reload());

// What a stage adds to the view: a click on a part that sets something off, which takes the click in
// place of the pick where it returns true, the parts a coil holds pulled, the parts whose sensor
// fired, and the parts that turn, each with its pivot in the drawing and its angle in radians. What
// moves every frame, the ball and the flippers, comes as a signal the views follow without drawing the
// stage again.
export interface PartActions {
  onPart?: (id: string) => boolean;
  pulled?: Set<string>;
  flashed?: Set<string>;
  turned?: Turn[];
  moving?: ReadonlySignal<Moving>;
  screen?: ReadonlySignal<ScreenModule | null>; // the machine whose screen the display shows, null while it is off
}

// The ball's center in the drawing with its height over the board in mm, null while no ball shows,
// and the parts that turn with it.
export interface Moving {
  ball: [number, number, number] | null;
  turned: Turn[];
  spinner?: number; // rad the spinner's flap stands turned about its rod
}

export interface Turn {
  id: string;
  pivot: [number, number];
  radians: number;
}

export function View3D({ model, state, onClose, onPart, pulled, flashed, turned, moving, screen }: { model: Model; state: State; onClose: () => void } & PartActions) {
  // the newest click handler, which the listeners set up once reach
  const partClick = useRef(onPart);
  partClick.current = onPart;
  const host = useRef<HTMLDivElement>(null);
  const api = useRef<{
    go: (v: string) => void;
    mark: (ids: Set<string>, through: Set<string>) => void;
    dim: (on: boolean) => void;
    invalidate: () => void;
    drawNow: () => void;
  } | null>(null);
  const machine = useRef<Machine | null>(null);
  const overlay = useRef<SVGSVGElement>(null);
  const marks = useRef<Mark[]>([]);
  const [ready, setReady] = useState(false);
  const [failed, setFailed] = useState<string | null>(model.machineGlb ? null : "assets/cgi/machine.glb is not in this checkout.");

  useEffect(() => {
    const el = host.current!;
    let disposed = false;
    // One plain pass straight to the screen, its edges smoothed by the graphics card, at one pixel per
    // pixel of the page. In the studio a second pass makes the lit lamps and LEDs glow past their edges.
    const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
    renderer.setPixelRatio(1);
    renderer.toneMapping = THREE.ACESFilmicToneMapping;
    renderer.toneMappingExposure = 0.9;
    el.appendChild(renderer.domElement);
    const composer = new EffectComposer(renderer, new THREE.WebGLRenderTarget(1, 1, { type: THREE.HalfFloatType, samples: SAMPLES }));
    const bloom = new UnrealBloomPass(new THREE.Vector2(1, 1), BLOOM.strength, BLOOM.radius, BLOOM.threshold);

    const scene = new THREE.Scene();
    // the stage's color of the theme, followed when the theme changes
    // The room behind the machine: the theme's stage color, lifted toward a light gray, lightest at the top.
    // A black void around the machine swallows its dark edges.
    const bg = () => {
      const stage = new THREE.Color(getComputedStyle(el).getPropertyValue("--stage").trim() || "#0d0f14");
      const [top, bottom] = [stage.clone().lerp(ROOM_GRAY, 0.45), stage.clone().lerp(ROOM_GRAY, 0.2)];
      const c = document.createElement("canvas");
      [c.width, c.height] = [2, 256];
      const g = c.getContext("2d")!;
      const grad = g.createLinearGradient(0, 0, 0, 256);
      grad.addColorStop(0, `#${top.getHexString()}`);
      grad.addColorStop(1, `#${bottom.getHexString()}`);
      g.fillStyle = grad;
      g.fillRect(0, 0, 2, 256);
      const t = new THREE.CanvasTexture(c);
      t.colorSpace = THREE.SRGBColorSpace;
      (scene.background as THREE.Texture | null)?.dispose?.();
      scene.background = t;
    };
    bg();
    const themeWatch = new MutationObserver(() => {
      bg();
      invalidate();
    });
    themeWatch.observe(document.documentElement, { attributes: true });

    // the depth buffer's precision rests on the near plane, so it stands as far out as the closest view allows
    const camera = new THREE.PerspectiveCamera(35, 1, 20, 4000);
    composer.addPass(new RenderPass(scene, camera));
    composer.addPass(bloom);
    composer.addPass(new OutputPass());
    const controls = new OrbitControls(camera, renderer.domElement);
    controls.enableDamping = true;
    // a short run-out, so the sharp frame follows soon after the view stops
    controls.dampingFactor = 0.12;
    controls.maxPolarAngle = Math.PI * 0.49;
    controls.minDistance = 60;
    controls.maxDistance = 2200;

    // Matte light from all around, then the sun and a fill from the back. Nothing casts a shadow: a shadow
    // map is a coarse picture of the depths, and on the machine's thin parts it shows as dots that shimmer as
    // the view turns.
    const sky = new THREE.HemisphereLight("#dfe6ff", "#3a2a20", 1.5);
    scene.add(sky);
    const sun = new THREE.DirectionalLight("#fff4e0", 1.7);
    sun.position.set(-260, 620, 520);
    sun.target.position.set(115, 0, 210);
    scene.add(sun, sun.target);
    const fill = new THREE.DirectionalLight("#c9d8ff", 0.5);
    fill.position.set(500, 300, -200);
    scene.add(fill);

    // a new frame is drawn only when something changed: the camera, a light, a mark or the size
    let dirty = true;
    const invalidate = () => (dirty = true);
    controls.addEventListener("change", invalidate);


    // the studio dims the room's light, so the lamps stand out
    // The pictures of the diorama glow by themselves, as the films' model brightens them, so they dim too.
    let dimmed = false;
    const dim = (on: boolean) => {
      dimmed = on;
      const k = on ? 0.3 : 1;
      sky.intensity = on ? 0.33 : 1.5;
      sun.intensity = 1.7 * k;
      fill.intensity = 0.5 * k;
      for (const mesh of parts) {
        const m = mesh.material;
        if (!(m instanceof THREE.MeshLambertMaterial || m instanceof THREE.MeshPhongMaterial) || !m.emissiveMap) continue;
        m.userData.glow ??= m.emissiveIntensity;
        m.emissiveIntensity = m.userData.glow * (on ? 0.15 : 1);
      }
      invalidate();
    };

    const go = (name: string) => {
      const v = VIEWS[name];
      camera.position.set(...v.pos);
      controls.target.set(...v.at);
      controls.update();
    };
    go("Player");

    const resize = () => {
      const { clientWidth: w, clientHeight: h } = el;
      if (!w || !h) return;
      renderer.setSize(w, h);
      composer.setSize(w, h);
      camera.aspect = w / h;
      camera.updateProjectionMatrix();
      invalidate();
    };
    const observer = new ResizeObserver(resize);
    observer.observe(el);
    resize();

    let parts: THREE.Mesh[] = [];
    const originals = new Map<THREE.Mesh, THREE.Material | THREE.Material[]>();
    const lit = new Map<THREE.Material, THREE.Material>();
    const clear = new Map<THREE.Material, THREE.Material>();
    // a copy of a material, made once: glowing for a marked part, faint for a part the feature sees through
    const variant = (cache: Map<THREE.Material, THREE.Material>, m: THREE.MeshLambertMaterial | THREE.MeshPhongMaterial, make: (c: THREE.MeshLambertMaterial | THREE.MeshPhongMaterial) => void) => {
      let v = cache.get(m);
      if (!v) {
        const c = m.clone();
        make(c);
        cache.set(m, (v = c));
      }
      return v;
    };
    const mark = (ids: Set<string>, through: Set<string>) => {
      invalidate();
      for (const [mesh, m] of originals) mesh.material = m;
      originals.clear();
      if (!ids.size && !through.size) return;
      for (const mesh of parts) {
        const own = mesh.userData.ids as string[];
        const m = mesh.material;
        if (!(m instanceof THREE.MeshLambertMaterial || m instanceof THREE.MeshPhongMaterial)) continue;
        let v: THREE.Material | null = null;
        if (own.some((id) => through.has(id)))
          v = variant(clear, m, (c) => Object.assign(c, { transparent: true, opacity: 0.3, depthWrite: false }));
        else if (own.some((id) => ids.has(id)))
          v = variant(lit, m, (c) => Object.assign(c, { emissive: new THREE.Color("#4fa3ff"), emissiveIntensity: 0.55, emissiveMap: null }));
        if (!v) continue;
        originals.set(mesh, m);
        mesh.material = v;
      }
    };
    api.current = { go, mark, dim, invalidate, drawNow: () => draw() };

    if (model.machineGlb)
      loadMachine(model.machineGlb, model.pf).then(
        (m) => {
          if (disposed) return;
          parts = m.parts;
          machine.current = m;
          scene.add(m.root);
          // the floor the machine stands on
          const base = new THREE.Box3().setFromObject(m.root).min.y;
          const floor = new THREE.Mesh(new THREE.PlaneGeometry(6000, 6000), new THREE.MeshLambertMaterial({ color: FLOOR }));
          floor.rotateX(-Math.PI / 2);
          floor.position.set(115, base - 0.5, 200);
          scene.add(floor);
          dim(dimmed);
          setReady(true);
        },
        (e) => setFailed(`The 3D model did not load: ${e}`),
      );

    // Each part gets a callout: a pulsing ring on the part, an arrow to it and a label that leans out to
    // the side of the view the part lies on, at the same size from any distance. Labels on one side stack
    // upward from the lowest part, each leaning farther out, so no arrow crosses a label. A label with no room
    // above its part, under the ramp pills, stands below it. A label glides to
    // its new place as the view turns, so it never jumps.
    // it returns whether a label still glides, which needs another frame
    const drawMarks = (): boolean => {
      let gliding = false;
      const { clientWidth: w, clientHeight: h } = el;
      const shown = marks.current
        .map((m) => ({ m, v: m.anchor.clone().project(camera) }))
        .filter(({ m, v }) => {
          const on = v.z < 1 && Math.abs(v.x) < 1.2 && Math.abs(v.y) < 1.2;
          m.g.style.display = on ? "" : "none";
          if (!on) m.at = null;
          return on;
        })
        .map(({ m, v }) => ({ m, x: ((v.x + 1) / 2) * w, y: ((1 - v.y) / 2) * h }));
      for (const side of [-1, 1]) {
        const stack = shown.filter((p) => (p.x < w / 2 ? -1 : 1) === side).sort((a, b) => b.y - a.y);
        let top = Infinity;
        stack.forEach(({ m, x, y }, level) => {
          const width = m.label.length * CALLOUT.char + CALLOUT.pad;
          const above = Math.min(y - CALLOUT.rise, top - CALLOUT.gap);
          const bottom = above - CALLOUT.plate >= PILLS_PX ? above : y + CALLOUT.rise + CALLOUT.plate;
          const out = x + side * (CALLOUT.out + level * CALLOUT.fan);
          const edge = Math.min(w - 4 - (side > 0 ? width : 0), Math.max(4 + (side < 0 ? width : 0), out));
          const [lx, ly] = m.at
            ? [m.at[0] + (edge - m.at[0]) * CALLOUT.glide, m.at[1] + (bottom - m.at[1]) * CALLOUT.glide]
            : [edge, bottom];
          if (Math.abs(edge - lx) + Math.abs(bottom - ly) > 0.5) gliding = true;
          m.at = [lx, ly];
          if (ly < y) top = ly - CALLOUT.plate;
          // the arrow runs from the label's near edge to the ring around the part
          const [ex, ey] = [lx, ly - CALLOUT.plate / 2];
          const angle = Math.atan2(y - ey, x - ex);
          const [tx, ty] = [x - Math.cos(angle) * 12, y - Math.sin(angle) * 12];
          const [target, shaft, head, tag] = Array.from(m.g.children);
          const [plate, text] = Array.from(tag.children);
          target.setAttribute("transform", `translate(${x.toFixed(1)} ${y.toFixed(1)})`);
          shaft.setAttribute("x1", ex.toFixed(1));
          shaft.setAttribute("y1", ey.toFixed(1));
          shaft.setAttribute("x2", tx.toFixed(1));
          shaft.setAttribute("y2", ty.toFixed(1));
          head.setAttribute("transform", `translate(${tx.toFixed(1)} ${ty.toFixed(1)}) rotate(${((angle * 180) / Math.PI).toFixed(1)})`);
          const left = side > 0 ? lx : lx - width;
          plate.setAttribute("x", left.toFixed(1));
          plate.setAttribute("y", (ly - CALLOUT.plate).toFixed(1));
          plate.setAttribute("width", width.toFixed(1));
          text.setAttribute("x", (left + width / 2).toFixed(1));
          text.setAttribute("y", (ly - CALLOUT.plate / 2).toFixed(1));
        });
      }
      return gliding;
    };

    const draw = () => {
      dirty = false;
      if (dimmed) composer.render();
      else renderer.render(scene, camera);
      if (drawMarks()) dirty = true;
    };
    let frame = 0;
    const loop = () => {
      frame = requestAnimationFrame(loop);
      // the camera still moves while its damping runs out
      if (controls.update()) dirty = true;
      if (dirty) draw();
    };
    loop();

    // a press that moves less than a few pixels is a click
    let down: [number, number] | null = null;
    const ray = new THREE.Raycaster();
    const onDown = (e: PointerEvent) => (down = [e.clientX, e.clientY]);
    const onUp = (e: PointerEvent) => {
      if (!down || e.button !== 0 || Math.hypot(e.clientX - down[0], e.clientY - down[1]) > DRAG_PX) return;
      down = null;
      const r = renderer.domElement.getBoundingClientRect();
      ray.setFromCamera(new THREE.Vector2(((e.clientX - r.left) / r.width) * 2 - 1, -((e.clientY - r.top) / r.height) * 2 + 1), camera);
      // the ray passes through what the view hides
      const shown = (o: THREE.Object3D | null): boolean => !o || (o.visible && shown(o.parent));
      const hit = ray.intersectObjects(parts, false).find((h) => shown(h.object));
      const item = resolveItem(model.pf, hit ? (hit.object.userData.ids as string[]) : []);
      // a view that watches the machine takes no clicks on it, whose inputs come from the ball or the replay
      if (watchesMachine(state.view.value)) return;
      if (state.view.value === "studio") {
        if (item && partClick.current?.(item.id)) return;
        if (hit && machine.current) state.pointed.value = machine.current.toDrawing(hit.point);
        // a click on anything that takes no effect, the wood or the cabinet included, clears the pick
        state.picked.value = item && targetOf(model, item) ? item : null;
        return;
      }
      const f = featureAt(model.pf, model.features.placed, item);
      state.selected.value = f?.key ?? "";
      state.inspected.value = f || !item || item.id === FRAME ? null : item.id;
    };
    renderer.domElement.addEventListener("pointerdown", onDown);
    renderer.domElement.addEventListener("pointerup", onUp);

    return () => {
      disposed = true;
      cancelAnimationFrame(frame);
      observer.disconnect();
      themeWatch.disconnect();
      controls.dispose();
      composer.dispose();
      renderer.dispose();
      el.removeChild(renderer.domElement);
    };
  }, [model]);

  // the lamps in the firmware's colors in the studio and the views that watch the machine, in fixed
  // colors elsewhere
  const glow = state.glow.value;
  const inStudio = state.view.value === "studio";
  const lit = inStudio || watchesMachine(state.view.value);
  useEffect(() => api.current?.dim(lit), [lit]);
  useEffect(() => {
    if (ready) machine.current?.paint(glow);
    api.current?.invalidate();
  }, [ready, glow]);
  // the parts a coil holds pulled
  const pulledKey = [...(pulled ?? [])].sort().join(" ");
  useEffect(() => {
    if (ready) machine.current?.pull(new Set(pulledKey ? pulledKey.split(" ") : []));
    api.current?.invalidate();
  }, [ready, pulledKey]);
  // the parts whose sensor fired
  const flashedKey = [...(flashed ?? [])].sort().join(" ");
  useEffect(() => {
    if (ready) machine.current?.flash(new Set(flashedKey ? flashedKey.split(" ") : []));
    api.current?.invalidate();
  }, [ready, flashedKey]);
  // the parts that turn
  const turnedKey = JSON.stringify(turned ?? []);
  useEffect(() => {
    if (ready) for (const t of turned ?? []) machine.current?.turn(t.id, t.pivot, t.radians);
    api.current?.invalidate();
  }, [ready, turnedKey]);
  // The ball and the flippers, drawn at once each time they move. The clock moves them in its frame,
  // which may come after the view's own in the same frame, so a flipper waits for no further frame.
  useEffect(() => {
    if (!ready || !moving) return;
    const stop = effect(() => {
      const now = moving.value;
      machine.current?.ball(now.ball);
      for (const t of now.turned) machine.current?.turn(t.id, t.pivot, t.radians);
      machine.current?.spin(now.spinner ?? 0);
      api.current?.drawNow();
    });
    return () => {
      stop();
      machine.current?.ball(null);
    };
  }, [ready, moving]);
  // The machine's screen on the display, drawn each frame it changes, as the play view's display draws it.
  useEffect(() => {
    if (!ready || !screen) return;
    const canvas = document.createElement("canvas");
    canvas.width = SCREEN_WIDTH;
    canvas.height = SCREEN_HEIGHT;
    const ctx = canvas.getContext("2d");
    const image = ctx?.createImageData(SCREEN_WIDTH, SCREEN_HEIGHT);
    let module: ScreenModule | null = null;
    let shownRectangles = -1;
    let frame = 0;
    const tick = () => {
      frame = requestAnimationFrame(tick);
      const m = screen.value;
      if (m !== module) {
        module = m;
        shownRectangles = -1;
        machine.current?.screen(m ? canvas : null);
        api.current?.invalidate();
      }
      if (!m || !ctx || !image) return;
      const rectangles = m.screenRectangles();
      if (rectangles === shownRectangles) return;
      shownRectangles = rectangles;
      rgb565ToRgba(m.screenPixels(), image.data);
      ctx.putImageData(image, 0, 0);
      machine.current?.screenDrawn();
      api.current?.invalidate();
    };
    tick();
    return () => {
      cancelAnimationFrame(frame);
      machine.current?.screen(null);
    };
  }, [ready, screen]);
  // the perimeter strips' LEDs where the place editor puts them, and its marks
  const places = state.places.value;
  const placeMarks = state.placeMarks.value;
  useEffect(() => {
    if (ready) machine.current?.place(places);
    api.current?.invalidate();
  }, [ready, places]);
  useEffect(() => {
    if (ready) machine.current?.marks(inStudio ? placeMarks : null);
    api.current?.invalidate();
  }, [ready, placeMarks, inStudio]);

  // What the view takes apart for a selected feature, as the drawing does: the covers over its parts go,
  // the parts it shows through turn faint, and the parts it shows only in a state, such as a ball at rest,
  // appear. The studio and the views that watch the machine take nothing apart, and those views mark
  // nothing. The ramps the switch bar hides go in every view but those, which show every ramp.
  const play = watchesMachine(state.view.value);
  const studio = state.view.value === "studio" || play;
  const hl = state.highlight.value;
  const gone = [...(play ? [] : state.hiddenRamps.value), ...(studio ? [] : hl.hidden)];
  const reveal = studio ? [] : hl.reveal;
  const through = studio ? [] : hl.through;
  // the marked parts: in the studio the picked target, elsewhere the feature's targets or the part whose card shows
  const picked = state.picked.value?.id;
  const marked = studio
    ? picked && !play ? [picked] : []
    : [...(state.feature.value?.targets ?? []), ...(state.inspected.value ? [state.inspected.value] : [])];
  const key = [gone, reveal, through, marked].map((l) => l.join(" ")).join("|");
  useEffect(() => {
    const m = machine.current;
    if (!ready || !m) return;
    for (const [id, objects] of m.byId) {
      const item = model.pf.items.get(id);
      const stateOnly = item?.kind === "placement" && item.hidden;
      const visible = !gone.includes(id) && (!stateOnly || reveal.includes(id));
      objects.forEach((o) => (o.visible = visible));
    }
    api.current?.mark(new Set(marked), new Set(through));
    // an arrow with its name for each marked part
    const svg = overlay.current;
    if (!svg) return;
    svg.replaceChildren();
    marks.current = [];
    const labels = studio || !state.feature.value ? marked.map((id) => ({ id, label: shortName(model.pf, id) })) : hl.marks;
    const named = new Set<string>();
    for (const { id, label } of labels) {
      const anchor = m.anchor(id);
      if (!anchor || named.has(label)) continue;
      named.add(label);
      const g = document.createElementNS(SVG, "g");
      g.setAttribute("class", "arrow-mark");
      const el = (tag: string, attrs: Record<string, string>) => {
        const e = document.createElementNS(SVG, tag);
        for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
        g.appendChild(e);
        return e;
      };
      // the ring on the part and its pulse, which scales about the ring's middle
      const target = el("g", {});
      for (const cls of ["spot", "pulse"]) {
        const c = document.createElementNS(SVG, "circle");
        c.setAttribute("class", cls);
        c.setAttribute("r", "6");
        target.appendChild(c);
      }
      // the arrow: a row of chaser lights and a lit double chevron, as the playfield's inserts point
      el("line", { class: "shaft" });
      el("path", { class: "head", d: "M -16 -7 L -9 0 L -16 7 M -8 -7 L -1 0 L -8 7" });
      // the label: a sign with a neon rim, as the backglass letters its names
      const tag = el("g", { class: "tag" });
      for (const [tagName, attrs, text] of [
        ["rect", { class: "plate", height: String(CALLOUT.plate), rx: "5" }, ""],
        ["text", { class: "label", "text-anchor": "middle", "dominant-baseline": "central" }, `★ ${label} ★`],
      ] as const) {
        const e = document.createElementNS(SVG, tagName);
        for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
        e.textContent = text;
        tag.appendChild(e);
      }
      svg.appendChild(g);
      marks.current.push({ label, anchor, g, at: null });
    }
  }, [ready, key]);

  return (
    <div class="stage stage-3d">
      <div class="view3d-host" ref={host} />
      <svg class="view3d-marks" ref={overlay} aria-hidden="true" />
      {!play && <RampSwitch model={model} state={state} />}
      <div class="view3d-bar" role="toolbar" aria-label="Camera">
        {Object.keys(VIEWS).map((v) => (
          <button key={v} class="ramp-pill" onClick={() => api.current?.go(v)}>
            {v}
          </button>
        ))}
        <button class="ramp-pill dim-switch" onClick={onClose} title="Show the drawing">
          2D
        </button>
      </div>
      {!ready && <div class="view3d-loading">{failed ?? "Loading the machine…"}</div>}
    </div>
  );
}

