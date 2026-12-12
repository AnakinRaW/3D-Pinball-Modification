// The machine in 3D, the model assets/cgi/machine.glb holds, shown with three.js. A drag orbits, the wheel
// zooms and a right drag pans. A click on a part works as a click on the drawing does: it selects the
// feature that shows the part or opens its card, and in the studio it picks the effect's target. The marked
// parts glow. The lamps light in fixed colors, and in the studio in the colors the firmware sends. In the
// rules explorer the rule card's badges stand above their shots in the light of the day, and the badges of
// the line in focus stand out. A rule's steps lie on the playfield as bands of chevrons that climb the ramps their way
// names and lay themselves down as the explorer's clock moves.
import "@fontsource/bungee/latin-400.css";
import { effect, type ReadonlySignal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { MeshBVH, acceleratedRaycast } from "three-mesh-bvh";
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
import { HEAD_AIM_MM } from "../model/rule-steps";
import type { RuleMarks } from "./Drawing";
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
const BADGE_RISE = 34; // mm, how high a rule card's badge stands above its part, on a stem
const BADGE_R = 13; // px, the badge's radius on screen
// the ramps that hide a rule's arrows: the distance along a band between two rays from the camera, how
// far in front of a point a ramp has to stand, both in mm, and how long the view waits after a camera move
// before it looks again, in ms
const OVER_STEP_MM = 30;
const OVER_SPARE_MM = 6;
const OVER_LOOK_MS = 120;
// a step's count and time on a dark tag beside its badge, in px: the text's size, its width per character,
// the tag's padding and its height
const NOTE_3D = { font: 14, char: 9.5, pad: 8, height: 24 };
// A step's band in mm: its width, its thickness and how high it floats over the surface under it, the arc it
// flies in as the share of its length its peak rises and the most that is, the dark rim under it as its width
// and thickness, the chevrons on its top, and the head at its front. The picked step's band is orange, a done
// step's teal, each as see-through as its opacity says.
const BAND = {
  width: 8,
  thick: 3,
  rise: 0.5,
  arc: { share: 0.18, most: 55 },
  opacity: { picked: 0.8, done: 0.5, rim: 0.4, chevron: 0.9 },
  rim: { width: 11, thick: 1.6, color: "#2a0d06" },
  chevron: { half: 2.4, depth: 2, stroke: 1, thick: 0.5 },
  head: { half: 7.5, length: 11 },
  gold: "#ff7b00",
  teal: "#13b9a3",
  cream: "#fff4d6",
};

// a flat shape pointing along +x with its tip at the origin, extruded upward along +z
function extruded(points: [number, number][], thick: number): THREE.BufferGeometry {
  const shape = new THREE.Shape();
  points.forEach(([x, y], i) => (i === 0 ? shape.moveTo(x, y) : shape.lineTo(x, y)));
  shape.closePath();
  return new THREE.ExtrudeGeometry(shape, { depth: thick, bevelEnabled: false });
}

function chevronGeometry(): THREE.BufferGeometry {
  const { half, depth, stroke, thick } = BAND.chevron;
  return extruded([[-depth, -half], [0, 0], [-depth, half], [-depth - stroke, half], [-stroke, 0], [-depth - stroke, -half]], thick);
}

// The head continues the band as a wedge of the band's thickness, its tip at the origin. Its rim is the
// same wedge grown by the band's rim on every side.
function headGeometry(): THREE.BufferGeometry {
  const { half, length } = BAND.head;
  return extruded([[0, 0], [-length, half], [-length, -half]], BAND.thick);
}

function headRimGeometry(): THREE.BufferGeometry {
  const { half, length } = BAND.head;
  const grow = (BAND.rim.width - BAND.width) / 2;
  return extruded([[grow, 0], [-length - grow, half + grow], [-length - grow, -half - grow]], BAND.rim.thick);
}

// The band's ribbon: a top and two sides for each stretch between two points, with the faces of one stretch
// after another in the index, so a draw range lays the band down from its start.
function ribbonGeometry(centers: THREE.Vector3[], up: THREE.Vector3, width: number, thick: number): THREE.BufferGeometry {
  const half = width / 2;
  const positions: number[] = [];
  const index: number[] = [];
  const side = (k: number) => {
    const a = centers[Math.max(0, k - 1)]!;
    const b = centers[Math.min(centers.length - 1, k + 1)]!;
    return b.clone().sub(a).cross(up).normalize().multiplyScalar(half);
  };
  const lift = up.clone().multiplyScalar(thick);
  for (let k = 0; k < centers.length; k++) {
    const c = centers[k]!;
    const s = side(k);
    const lb = c.clone().sub(s);
    const rb = c.clone().add(s);
    const lt = lb.clone().add(lift);
    const rt = rb.clone().add(lift);
    // top, left side, right side: two points each
    for (const v of [lt, rt, lb, lt, rt, rb]) positions.push(v.x, v.y, v.z);
  }
  for (let k = 0; k + 1 < centers.length; k++) {
    const [a, b] = [k * 6, (k + 1) * 6];
    for (const f of [0, 2, 4]) index.push(a + f, a + f + 1, b + f + 1, a + f, b + f + 1, b + f);
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  g.setIndex(index);
  g.computeVertexNormals();
  return g;
}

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
  rules?: RuleMarks; // the rule card's badges in the rules explorer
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

export function View3D({ model, state, onClose, onPart, pulled, flashed, turned, moving, screen, rules }: { model: Model; state: State; onClose: () => void } & PartActions) {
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
    scene: THREE.Scene;
    camera: THREE.Camera;
    // calls back whenever the camera moves, until the returned function lets go
    watch: (moved: () => void) => () => void;
  } | null>(null);
  const machine = useRef<Machine | null>(null);
  const overlay = useRef<SVGSVGElement>(null);
  const marks = useRef<Mark[]>([]);
  const badgeLayer = useRef<SVGSVGElement>(null);
  const badges = useRef<{ anchor: THREE.Vector3; base: THREE.Vector3; g: SVGGElement; stem: SVGLineElement; arrow?: number }[]>([]);
  const [ready, setReady] = useState(false);
  // the parts between the camera and the rule's arrows, which turn faint so the arrows show
  const [over, setOver] = useState<string[]>([]);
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
    const watchers = new Set<() => void>();
    controls.addEventListener("change", () => watchers.forEach((w) => w()));
    const watch = (moved: () => void) => {
      watchers.add(moved);
      return () => void watchers.delete(moved);
    };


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
    api.current = { go, mark, dim, invalidate, drawNow: () => draw(), scene, camera, watch };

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

    // each rule card's badge stands where its anchor lands on screen, hidden behind the camera
    const drawBadges = () => {
      const { clientWidth: w, clientHeight: h } = el;
      const screen = (p: THREE.Vector3) => {
        const v = p.clone().project(camera);
        return { x: ((v.x + 1) / 2) * w, y: ((1 - v.y) / 2) * h, on: v.z < 1 && Math.abs(v.x) < 1.2 && Math.abs(v.y) < 1.2 };
      };
      for (const b of badges.current) {
        const top = screen(b.anchor);
        const base = screen(b.base);
        b.g.style.display = top.on && !b.g.classList.contains("waiting") ? "" : "none";
        b.g.setAttribute("transform", `translate(${top.x.toFixed(1)} ${top.y.toFixed(1)})`);
        b.stem.setAttribute("x2", (base.x - top.x).toFixed(1));
        b.stem.setAttribute("y2", (base.y - top.y).toFixed(1));
      }
    };

    const draw = () => {
      dirty = false;
      if (dimmed) composer.render();
      else renderer.render(scene, camera);
      if (drawMarks()) dirty = true;
      drawBadges();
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
      // a view that watches the machine takes no clicks on it, whose inputs come from the ball or the
      // replay, and the rules explorer shows the machine as it stands
      if (watchesMachine(state.view.value) || state.view.value === "games") return;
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
  // The rules explorer takes nothing apart and marks no part. The ramps above the shots its arrows
  // point at and the ramps in front of its arrows turn faint.
  const play = watchesMachine(state.view.value);
  const plain = state.view.value === "games";
  const studio = state.view.value === "studio" || play || plain;
  const hl = state.highlight.value;
  const gone = [...(play ? [] : state.hiddenRamps.value), ...(studio ? [] : hl.hidden)];
  const reveal = studio ? [] : hl.reveal;
  const through = [...(studio ? [] : hl.through), ...(rules?.covers ?? []), ...over];
  // the marked parts: in the studio the picked target, elsewhere the feature's targets or the part whose
  // card shows
  const picked = state.picked.value?.id;
  const marked = plain
    ? []
    : studio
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

  // the rule card's badges, built anew when the card or the focus changes
  const badgeKey = JSON.stringify(rules ? [rules.badges, rules.focus] : null);
  useEffect(() => {
    const m = machine.current;
    const svg = badgeLayer.current;
    if (!ready || !m || !svg) return;
    svg.replaceChildren();
    badges.current = [];
    for (const b of rules?.badges ?? []) {
      const anchor = m.anchor(b.id);
      if (!anchor) continue;
      const g = document.createElementNS(SVG, "g");
      const focus = rules?.focus ?? null;
      g.setAttribute("class", `rule-badge${focus === b.number ? " focus" : focus !== null ? " faded" : ""}`);
      g.setAttribute("data-badge", String(b.number));
      const stem = document.createElementNS(SVG, "line");
      stem.setAttribute("class", "rule-stem");
      g.append(stem);
      const circle = document.createElementNS(SVG, "circle");
      circle.setAttribute("r", String(BADGE_R));
      g.append(circle);
      // a card line's badge is a disc in its color, a step's carries its number
      if (b.color) circle.style.fill = b.color;
      else {
        const label = document.createElementNS(SVG, "text");
        label.setAttribute("text-anchor", "middle");
        label.setAttribute("dominant-baseline", "central");
        label.textContent = String(b.number);
        g.append(label);
      }
      if (b.note) {
        const tag = document.createElementNS(SVG, "g");
        tag.setAttribute("class", "rule-note");
        const plate = document.createElementNS(SVG, "rect");
        plate.setAttribute("x", String(BADGE_R + 4));
        plate.setAttribute("y", String(-NOTE_3D.height / 2));
        plate.setAttribute("width", String(b.note.length * NOTE_3D.char + 2 * NOTE_3D.pad));
        plate.setAttribute("height", String(NOTE_3D.height));
        plate.setAttribute("rx", String(NOTE_3D.height / 2));
        const note = document.createElementNS(SVG, "text");
        note.setAttribute("x", String(BADGE_R + 4 + NOTE_3D.pad));
        note.setAttribute("dominant-baseline", "central");
        note.setAttribute("font-size", String(NOTE_3D.font));
        note.textContent = b.note;
        tag.append(plate, note);
        g.append(tag);
      }
      svg.appendChild(g);
      // the badge stands on a stem over the drawing's point of the shot, from the height of its part, since
      // a part of several pieces has its middle between them
      const base = m.onBoard(b.at, m.lift(anchor));
      badges.current.push({ anchor: m.onBoard(b.at, m.lift(anchor) + BADGE_RISE), base, g, stem, arrow: b.arrow });
    }
    api.current?.invalidate();
  }, [ready, badgeKey]);

  // The steps' bands: a ribbon along the smoothed way with chevrons on its top and a head at its front,
  // laid onto the board or onto the ramp its way climbs. The clock lays the band down from the flipper:
  // the ribbon's draw range, the chevrons and the head follow how far along the way the trail has come.
  const arrowKey = JSON.stringify(rules?.arrows ?? null);
  useEffect(() => {
    const m = machine.current;
    const a = api.current;
    const arrows = rules?.arrows;
    if (!ready || !m || !a || !arrows) return;
    const group = new THREE.Group();
    const up = new THREE.Vector3(0, 1, 0).applyQuaternion(m.tilt);
    const chevronShape = chevronGeometry();
    const headShape = headGeometry();
    const headRimShape = headRimGeometry();
    const lit = (color: string, opacity: number) =>
      new THREE.MeshLambertMaterial({
        color,
        emissive: color,
        emissiveIntensity: 0.2,
        side: THREE.DoubleSide,
        transparent: true,
        opacity,
        depthWrite: false,
      });
    const o = BAND.opacity;
    const [gold, teal, cream, dark] = [
      lit(BAND.gold, o.picked),
      lit(BAND.teal, o.done),
      lit(BAND.cream, o.chevron),
      lit(BAND.rim.color, o.rim),
    ];
    const geometries: THREE.BufferGeometry[] = [];
    // a shape's turn: x along the way, z up from the board
    const facing = (dir: THREE.Vector3) => {
      const x = dir.clone().normalize();
      const y = up.clone().cross(x).normalize();
      const z = x.clone().cross(y).normalize();
      return new THREE.Quaternion().setFromRotationMatrix(new THREE.Matrix4().makeBasis(x, y, z));
    };
    // the points of each band the camera has to see, every few along it, with the parts its way runs along
    const looked: { at: THREE.Vector3; along: string[] }[] = [];
    const bands = arrows.map((arrow) => {
      // each corner on a ramp lifts the way to the ramp's top, and the way never sinks under the surface
      const cornerH = arrow.ids.map((id, i) => {
        const top = i > 0 && id.startsWith("ramp") ? m.anchor(id) : null;
        return top ? Math.max(0, m.lift(top)) : 0;
      });
      const heightAt = (d: number, p: [number, number]) => {
        let i = 1;
        while (i < arrow.corners.length - 1 && arrow.corners[i]! < d) i++;
        const [d0, d1] = [arrow.corners[i - 1]!, arrow.corners[i]!];
        const u = d1 > d0 ? Math.min(1, Math.max(0, (d - d0) / (d1 - d0))) : 1;
        const way = cornerH[i - 1]! + (cornerH[i]! - cornerH[i - 1]!) * u;
        // a parabola over the way: it leaves the flipper, peaks halfway and comes down into the shot
        const t = arrow.length > 0 ? d / arrow.length : 0;
        const peak = Math.min(BAND.arc.most, BAND.arc.share * arrow.length);
        return Math.max(way, m.ground(p)) + BAND.rise + 4 * peak * t * (1 - t);
      };
      const centers = arrow.points.map((p, k) => m.onBoard(p, heightAt(arrow.dists[k]!, p)));
      let next = 0;
      arrow.dists.forEach((d, k) => {
        if (d < next) return;
        looked.push({ at: centers[k]!, along: arrow.ids });
        next = d + OVER_STEP_MM;
      });
      looked.push({ at: centers[centers.length - 1]!, along: arrow.ids });
      const ribbon = ribbonGeometry(centers, up, BAND.width, BAND.thick);
      const rimRibbon = ribbonGeometry(centers, up, BAND.rim.width, BAND.rim.thick);
      geometries.push(ribbon, rimRibbon);
      const material = arrow.faded ? teal : gold;
      const band = new THREE.Mesh(ribbon, material);
      band.renderOrder = 12;
      const rim = new THREE.Mesh(rimRibbon, dark);
      rim.renderOrder = 11;
      const onTop = (d: number) => {
        const k = Math.min(centers.length - 1, Math.max(1, arrow.dists.findIndex((x) => x >= d)));
        const dir = centers[k]!.clone().sub(centers[k - 1]!);
        const span = arrow.dists[k]! - arrow.dists[k - 1]!;
        const u = span > 0 ? Math.min(1, Math.max(0, (d - arrow.dists[k - 1]!) / span)) : 1;
        const at = centers[k - 1]!.clone().lerp(centers[k]!, u).add(up.clone().multiplyScalar(BAND.thick));
        return { at, turn: facing(dir) };
      };
      const chevrons = arrow.chevrons.map((c) => {
        const mesh = new THREE.Mesh(chevronShape, cream);
        const { at, turn } = onTop(c.dist);
        mesh.position.copy(at);
        mesh.quaternion.copy(turn);
        mesh.renderOrder = 13;
        return mesh;
      });
      const head = new THREE.Mesh(headShape, material);
      head.renderOrder = 12;
      const headRim = new THREE.Mesh(headRimShape, dark);
      headRim.renderOrder = 11;
      group.add(rim, band, ...chevrons, headRim, head);
      // shows the band up to d mm along the way, with the head's tip at its front, pointing along the last
      // HEAD_AIM_MM of the way
      const reveal = (d: number) => {
        const k = arrow.dists.findIndex((x) => x > d - BAND.head.length);
        // the band runs on under the head's back, so no gap opens between them
        const stretches = k < 0 ? centers.length - 1 : k;
        ribbon.setDrawRange(0, stretches * 18);
        rimRibbon.setDrawRange(0, stretches * 18);
        chevrons.forEach((c, j) => (c.visible = arrow.chevrons[j]!.dist < d - BAND.head.length));
        head.visible = headRim.visible = d > 0;
        const tip = Math.min(Math.max(d, HEAD_AIM_MM), arrow.length);
        const front = onTop(tip).at;
        const back = onTop(Math.max(0, tip - HEAD_AIM_MM)).at;
        // the wedge stands on the band's underside, where the band it continues stands
        head.position.copy(onTop(Math.min(d, arrow.length)).at).add(up.clone().multiplyScalar(-BAND.thick));
        if (front.distanceToSquared(back) > 0) head.quaternion.copy(facing(front.clone().sub(back)));
        headRim.position.copy(head.position);
        headRim.quaternion.copy(head.quaternion);
      };
      return { arrow, reveal };
    });
    a.scene.add(group);
    // The ramps between the camera and the bands turn faint: a ray from the camera to each point the
    // band has to show meets them first. The rays test the ramps alone, and a ramp the way runs along
    // stays, since it shows the way. Each ramp keeps a bounding volume tree, built once, so a ray tests
    // only the triangles near it, and the first hit on a ramp is enough.
    const rampIds = new Set(model.hw.map.ramps.map((r) => r.id));
    const ramps = m.parts.filter((p) => (p.userData.ids as string[]).some((id) => rampIds.has(id)));
    for (const r of ramps) {
      r.geometry.boundsTree ??= new MeshBVH(r.geometry);
      r.raycast = acceleratedRaycast;
    }
    const ray = new THREE.Raycaster();
    ray.firstHitOnly = true;
    const shown = (o: THREE.Object3D | null): boolean => !o || (o.visible && shown(o.parent));
    const eye = new THREE.Vector3();
    let last = "";
    const look = () => {
      const covering = new Set<string>();
      a.camera.getWorldPosition(eye);
      for (const { at, along } of looked) {
        const toward = at.clone().sub(eye);
        const far = toward.length() - OVER_SPARE_MM;
        ray.set(eye, toward.normalize());
        ray.far = far;
        for (const h of ray.intersectObjects(ramps, false)) {
          if (!shown(h.object)) continue;
          for (const id of h.object.userData.ids as string[]) if (rampIds.has(id) && !along.includes(id)) covering.add(id);
        }
      }
      const ids = [...covering].sort();
      if (ids.join(" ") === last) return;
      last = ids.join(" ");
      setOver(ids);
    };
    look();
    // the camera's moves look again, at most once in OVER_LOOK_MS
    let waiting: ReturnType<typeof setTimeout> | null = null;
    const unwatch = a.watch(() => {
      if (waiting === null) waiting = setTimeout(() => ((waiting = null), look()), OVER_LOOK_MS);
    });
    // the clock: how far each trail has come, and a badge once its arrow arrived
    const stop = effect(() => {
      const shown = rules?.shown?.value ?? [];
      bands.forEach(({ arrow, reveal }, i) => {
        const n = arrow.chevrons.length;
        reveal(n === 0 ? arrow.length : (arrow.length * (shown[i] ?? n)) / n);
      });
      for (const b of badges.current) {
        const waiting = b.arrow !== undefined && (shown[b.arrow] ?? 0) < (arrows[b.arrow]?.chevrons.length ?? 0);
        b.g.classList.toggle("waiting", waiting);
      }
      a.invalidate();
    });
    return () => {
      stop();
      unwatch();
      if (waiting !== null) clearTimeout(waiting);
      setOver([]);
      a.scene.remove(group);
      [chevronShape, headShape, headRimShape, ...geometries].forEach((x) => x.dispose());
      [gold, teal, cream, dark].forEach((x) => x.dispose());
      a.invalidate();
    };
  }, [ready, arrowKey, badgeKey]);

  return (
    <div class="stage stage-3d">
      <div class="view3d-host" ref={host} data-over={over.join(" ")} />
      <svg class="view3d-marks" ref={overlay} aria-hidden="true" />
      <svg class="view3d-badges" ref={badgeLayer} aria-hidden="true" />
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

