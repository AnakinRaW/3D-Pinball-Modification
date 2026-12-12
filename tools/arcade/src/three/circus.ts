// The circus the machine stands in: a ring of sawdust with a red curb and a gold rim under the machine,
// and around it the inside of a big top, its striped canvas, a valance with strings of lights and the
// tiers of the audience, painted once as a panorama, blurred and kept dim, so the machine stays the one
// lit thing. The panorama is the scene's background, which costs nothing as the camera turns.
import * as THREE from "three";

// the panorama's size in px, as an equirectangular picture: 360° across, 180° down
const PANORAMA = { width: 4096, height: 2048 };
// how soft the panorama is, in px of its width: 4096 px span 360°, so 8 px are about 0.7°
const BLUR_PX = 8;
// the panorama's rows as shares of its height, 0 at the top and 0.5 at the horizon: where the canvas
// meets the valance, where the tiers begin and end, and where the barrier gives way to the floor
const ROWS = { valance: 0.32, tiersTop: 0.37, tiersBottom: 0.5, floor: 0.535 };
const STRIPES = 28; // the canvas's stripes around the tent
const TIERS = 8; // the rows of seats
const AISLES = 8; // the stairs that cut the tiers
const BULBS = 96; // the lights on the valance's strings
// the colors, all held low, so the tent reads as dusk
const COLOR = {
  peak: "#070405",
  canvasRed: "#4a1520",
  canvasCream: "#55463a",
  gold: "#8f6c32",
  bulb: "255, 206, 140",
  tierBack: "#1c1114",
  rail: "#0f0a0b",
  barrier: "#2c0d13",
  floor: "#120c0a",
  clothes: ["#4a1b22", "#1d2740", "#4d4126", "#2b3326", "#3a2436", "#5a4a3c"],
  heads: ["#2e211c", "#3d2b22", "#1f1714", "#4a382c"],
};

// The ring in mm: the sawdust floor's radius, the curb's width and height, and the gold rim's thickness.
// The machine stands in the middle with room around it.
const RING = { radius: 1520, curb: 140, height: 150, rim: 18 };
// the floor beyond the ring, in mm, out to where it melts into the panorama's floor
const OUTER_MM = 6000;
// The sawdust: its color in the middle and at the curb, and a tile of its grain, with its size in px and
// in mm, so one px of the grain covers about a quarter of a mm. The tile repeats across the ring, and the colors
// run from the middle to the curb across the ring's vertices, so the floor stays sharp at any size.
const SAWDUST = { light: "#a07c55", dark: "#3b2a1d", speck: 9000, tilePx: 1024, tileMm: 240, rings: 48 };
const CURB_RED = "#6a1420";
// The shadows under the machine, as four floodlights high over the ring's corners cast them. Each light
// lays the machine's outline onto the floor, away from the light and the longer the taller the part, as
// an even, faint shadow with a soft edge. Where shadows overlap the floor darkens more. A seam in the
// shape of the machine's foot grounds it. The light's height over the horizon in degrees, then in mm how
// soft a shadow's edge is and how soft the seam is, how dark each is, and the px of the shadow per mm.
const SHADOW = { lights: 4, elevationDeg: 52, softMm: 34, seamMm: 5, alpha: 0.16, seamAlpha: 0.55, pxPerMm: 1.5 };
const RIM_GOLD = "#a8823c";

// A generator of the same numbers every time, so the painting does not change between loads.
function seeded(seed: number): () => number {
  let s = seed >>> 0;
  return () => {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// Paints the tent around the full circle. A shape near an edge is painted again on the other side, so
// the picture closes where its ends meet.
function paintTent(g: CanvasRenderingContext2D, w: number, h: number): void {
  const random = seeded(7);
  const at = (draw: (dx: number) => void) => [-w, 0, w].forEach(draw);
  const y = (share: number) => share * h;

  // the dark from the peak down to the floor
  const sky = g.createLinearGradient(0, 0, 0, y(ROWS.floor));
  sky.addColorStop(0, COLOR.peak);
  sky.addColorStop(1, COLOR.tierBack);
  g.fillStyle = sky;
  g.fillRect(0, 0, w, h);

  // the canvas: stripes that meet at the peak, darker toward it
  const stripe = w / STRIPES;
  for (let i = 0; i < STRIPES; ++i) {
    g.fillStyle = i % 2 === 0 ? COLOR.canvasRed : COLOR.canvasCream;
    g.fillRect(i * stripe, 0, stripe + 1, y(ROWS.valance));
  }
  const shade = g.createLinearGradient(0, 0, 0, y(ROWS.valance));
  shade.addColorStop(0, "rgba(0, 0, 0, 0.92)");
  shade.addColorStop(0.6, "rgba(0, 0, 0, 0.55)");
  shade.addColorStop(1, "rgba(0, 0, 0, 0.25)");
  g.fillStyle = shade;
  g.fillRect(0, 0, w, y(ROWS.valance));

  // the tiers: rows of seats, each lower one nearer and larger, cut by stairs
  const top = y(ROWS.tiersTop);
  const bottom = y(ROWS.tiersBottom);
  g.fillStyle = COLOR.tierBack;
  g.fillRect(0, top, w, bottom - top);
  for (let r = 0; r < TIERS; ++r) {
    const t0 = top + ((bottom - top) * r) / TIERS;
    const t1 = top + ((bottom - top) * (r + 1)) / TIERS;
    const row = t1 - t0;
    g.fillStyle = COLOR.rail;
    g.fillRect(0, t1 - row * 0.12, w, row * 0.12);
    // the audience: a head over a blot of clothes, close together, some seats empty
    const size = row * 0.34;
    for (let x = random() * size; x < w; x += size * (1.5 + random() * 0.6)) {
      const aisle = (x / w) * AISLES;
      if (aisle - Math.floor(aisle) < 0.04) continue;
      if (random() < 0.12) continue;
      const cx = x;
      const body = COLOR.clothes[Math.floor(random() * COLOR.clothes.length)]!;
      const head = COLOR.heads[Math.floor(random() * COLOR.heads.length)]!;
      const lift = (random() - 0.5) * row * 0.08;
      at((dx) => {
        g.fillStyle = body;
        g.beginPath();
        g.ellipse(cx + dx, t1 - row * 0.3 + lift, size * 0.62, row * 0.3, 0, 0, Math.PI * 2);
        g.fill();
        g.fillStyle = head;
        g.beginPath();
        g.arc(cx + dx, t1 - row * 0.62 + lift, size * 0.32, 0, Math.PI * 2);
        g.fill();
      });
    }
  }
  // the stairs, a dark cut through every row
  g.fillStyle = COLOR.rail;
  for (let a = 0; a < AISLES; ++a) g.fillRect((a / AISLES) * w, top, (w / AISLES) * 0.04, bottom - top);
  // the tiers fade into the dark under the valance
  const haze = g.createLinearGradient(0, top, 0, bottom);
  haze.addColorStop(0, "rgba(7, 4, 5, 0.75)");
  haze.addColorStop(1, "rgba(7, 4, 5, 0.15)");
  g.fillStyle = haze;
  g.fillRect(0, top, w, bottom - top);

  // the barrier around the arena with its gold edge, then the floor
  g.fillStyle = COLOR.barrier;
  g.fillRect(0, bottom, w, y(ROWS.floor) - bottom);
  g.fillStyle = COLOR.gold;
  g.fillRect(0, bottom, w, 2);
  g.fillStyle = COLOR.floor;
  g.fillRect(0, y(ROWS.floor), w, h - y(ROWS.floor));

  // the valance: scallops hanging from the canvas, a gold edge, and strings of warm lights
  const v = y(ROWS.valance);
  for (let i = 0; i < STRIPES; ++i) {
    g.fillStyle = i % 2 === 0 ? COLOR.canvasRed : COLOR.canvasCream;
    g.beginPath();
    g.arc((i + 0.5) * stripe, v, stripe / 2, 0, Math.PI);
    g.fill();
  }
  g.fillStyle = "rgba(0, 0, 0, 0.35)";
  g.fillRect(0, v, w, stripe / 2);
  g.fillStyle = COLOR.gold;
  g.fillRect(0, v - 2, w, 3);
  for (let b = 0; b < BULBS; ++b) {
    const u = (b + 0.5) / BULBS;
    const sag = Math.sin(((u * STRIPES) / 2) * Math.PI * 2) ** 2;
    const bx = u * w;
    const by = v + 6 + sag * stripe * 0.35;
    at((dx) => {
      const glow = g.createRadialGradient(bx + dx, by, 0, bx + dx, by, 9);
      glow.addColorStop(0, `rgba(${COLOR.bulb}, 0.9)`);
      glow.addColorStop(1, `rgba(${COLOR.bulb}, 0)`);
      g.fillStyle = glow;
      g.fillRect(bx + dx - 9, by - 9, 18, 18);
    });
  }
}

// The panorama: the tent painted wide enough to wrap, blurred, then cut to one turn. Gets null where
// the browser draws no canvas.
function panorama(): THREE.Texture | null {
  const { width: w, height: h } = PANORAMA;
  const margin = BLUR_PX * 4;
  const raw = document.createElement("canvas");
  [raw.width, raw.height] = [w, h];
  const rg = raw.getContext("2d");
  if (!rg) return null;
  paintTent(rg, w, h);
  const wide = document.createElement("canvas");
  [wide.width, wide.height] = [w + 2 * margin, h];
  const wg = wide.getContext("2d")!;
  for (const dx of [-w, 0, w]) wg.drawImage(raw, margin + dx, 0);
  const out = document.createElement("canvas");
  [out.width, out.height] = [w, h];
  const og = out.getContext("2d")!;
  og.filter = `blur(${BLUR_PX}px)`;
  og.drawImage(wide, -margin, 0);
  const t = new THREE.CanvasTexture(out);
  t.mapping = THREE.EquirectangularReflectionMapping;
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

// A tile of the sawdust's grain around white, which the vertex colors tint: fine light and dark specks
// and short fibers, wrapping at its edges.
function sawdustGrain(): THREE.Texture | null {
  const n = SAWDUST.tilePx;
  const c = document.createElement("canvas");
  [c.width, c.height] = [n, n];
  const g = c.getContext("2d");
  if (!g) return null;
  const random = seeded(11);
  g.fillStyle = "#e6e0d8";
  g.fillRect(0, 0, n, n);
  for (let i = 0; i < SAWDUST.speck; ++i) {
    const [x, y] = [random() * n, random() * n];
    const light = random() < 0.5;
    g.strokeStyle = light ? "rgba(255, 250, 240, 0.55)" : "rgba(70, 50, 35, 0.35)";
    g.lineWidth = 0.6 + random() * 1.4;
    const [angle, length] = [random() * Math.PI, 1 + random() * 5];
    for (const [dx, dy] of [[0, 0], [-n, 0], [n, 0], [0, -n], [0, n]] as const) {
      g.beginPath();
      g.moveTo(x + dx, y + dy);
      g.lineTo(x + dx + Math.cos(angle) * length, y + dy + Math.sin(angle) * length);
      g.stroke();
    }
  }
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.anisotropy = 8;
  return t;
}

// The sawdust's disc: warm and light in the middle where the spot falls, darker toward the curb, as
// colors on rings of vertices, with the grain repeating across it.
function sawdustFloor(): THREE.BufferGeometry {
  const geometry = new THREE.RingGeometry(0, RING.radius, 128, SAWDUST.rings);
  const [light, dark] = [new THREE.Color(SAWDUST.light), new THREE.Color(SAWDUST.dark)];
  const position = geometry.getAttribute("position");
  const colors = new Float32Array(position.count * 3);
  const c = new THREE.Color();
  for (let i = 0; i < position.count; ++i) {
    const share = Math.hypot(position.getX(i), position.getY(i)) / RING.radius;
    c.copy(light).lerp(dark, THREE.MathUtils.smoothstep(share, 0.45, 1));
    c.toArray(colors, i * 3);
  }
  geometry.setAttribute("color", new THREE.BufferAttribute(colors, 3));
  return geometry;
}

// The floor beyond the ring: dark near the curb, melting into the panorama's floor color.
function outerFloor(): THREE.Texture | null {
  const n = 512;
  const c = document.createElement("canvas");
  [c.width, c.height] = [n, n];
  const g = c.getContext("2d");
  if (!g) return null;
  const inner = (RING.radius + RING.curb) / OUTER_MM;
  const fade = g.createRadialGradient(n / 2, n / 2, (inner * n) / 2, n / 2, n / 2, n / 2);
  fade.addColorStop(0, "#22160f");
  fade.addColorStop(0.35, COLOR.floor);
  fade.addColorStop(1, COLOR.floor);
  g.fillStyle = fade;
  g.fillRect(0, 0, n, n);
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  return t;
}

export type Circus = {
  background: THREE.Texture | null;
  ring: (center: THREE.Vector3) => THREE.Group;
  shadow: (renderer: THREE.WebGLRenderer, machine: THREE.Object3D, footprint: THREE.Box3) => THREE.Mesh | null;
  dispose: () => void;
};

// Makes the circus: the panorama for the scene's background, and the ring, laid under the machine
// once the machine's footprint is known. dispose() frees every texture and geometry it made.
export function makeCircus(): Circus {
  const owned: { dispose(): void }[] = [];
  const keep = <T extends { dispose(): void } | null>(x: T): T => (x && owned.push(x), x);
  const background = keep(panorama());

  const ring = (center: THREE.Vector3) => {
    const group = new THREE.Group();
    group.position.copy(center);
    // the sawdust, lit like the machine
    const grain = keep(sawdustGrain());
    grain?.repeat.setScalar((2 * RING.radius) / SAWDUST.tileMm);
    const floor = new THREE.Mesh(keep(sawdustFloor()), keep(new THREE.MeshLambertMaterial({ map: grain, vertexColors: true })));
    floor.rotateX(-Math.PI / 2);
    group.add(floor);
    // the curb: a low wall of red velvet around the sawdust
    const [r0, r1, h] = [RING.radius, RING.radius + RING.curb, RING.height];
    const profile = [new THREE.Vector2(r0, 0), new THREE.Vector2(r0, h), new THREE.Vector2(r1, h), new THREE.Vector2(r1, 0)];
    const curb = new THREE.Mesh(keep(new THREE.LatheGeometry(profile, 160)), keep(new THREE.MeshLambertMaterial({ color: CURB_RED, side: THREE.DoubleSide })));
    group.add(curb);
    // the gold rims on its top edges
    const gold = keep(new THREE.MeshPhongMaterial({ color: RIM_GOLD, shininess: 60, specular: "#5a4626" }));
    for (const r of [r0, r1]) {
      const rim = new THREE.Mesh(keep(new THREE.TorusGeometry(r, RING.rim / 2, 8, 160)), gold);
      rim.rotateX(Math.PI / 2);
      rim.position.y = h;
      group.add(rim);
    }
    // the floor beyond, unlit, so its color meets the panorama's floor without a seam
    const outer = new THREE.Mesh(
      keep(new THREE.RingGeometry(r1, OUTER_MM, 128)),
      keep(new THREE.MeshBasicMaterial({ map: keep(outerFloor()) })),
    );
    outer.rotateX(-Math.PI / 2);
    outer.position.y = -0.5;
    group.add(outer);
    return group;
  };

  // The shadows, painted once on a plane just over the floor under the machine, so no light computes them
  // while the view turns. The graphics card draws the machine's outline as each light lays it onto the
  // floor, seen from straight above, and the page softens and stacks the outlines.
  const shadow = (renderer: THREE.WebGLRenderer, machine: THREE.Object3D, footprint: THREE.Box3) => {
    const size = footprint.getSize(new THREE.Vector3());
    const floor = footprint.min.y;
    const run = size.y / Math.tan(THREE.MathUtils.degToRad(SHADOW.elevationDeg));
    const reach = run + 2 * SHADOW.softMm;
    const [x0, z0] = [footprint.min.x - reach, footprint.min.z - reach];
    const [w, d] = [size.x + 2 * reach, size.z + 2 * reach];
    const px = SHADOW.pxPerMm;
    const [cw, ch] = [Math.ceil(w * px), Math.ceil(d * px)];
    const c = document.createElement("canvas");
    [c.width, c.height] = [cw, ch];
    const g = c.getContext("2d");
    if (!g) return null;

    // The camera's matrix lays every point onto the floor along the light, then maps the floor's
    // rectangle onto the picture, with the smallest z at the picture's top.
    const target = new THREE.WebGLRenderTarget(cw, ch);
    const camera = new THREE.Camera();
    const pixels = new Uint8Array(cw * ch * 4);
    const stage = new THREE.Scene();
    stage.overrideMaterial = new THREE.MeshBasicMaterial({ color: "#000000", side: THREE.DoubleSide, depthTest: false, depthWrite: false });
    const parent = machine.parent;
    const clear = { color: renderer.getClearColor(new THREE.Color()), alpha: renderer.getClearAlpha() };
    const culled: [THREE.Object3D, boolean][] = [];
    machine.traverse((o) => (culled.push([o, o.frustumCulled]), (o.frustumCulled = false)));
    stage.add(machine);
    const [a, b] = [2 / w, -2 * x0 / w - 1];
    const [cz, e] = [-2 / d, 2 * z0 / d + 1];
    const view = new THREE.Matrix4().set(a, 0, 0, b, 0, 0, cz, e, 0, 0, 0, 0, 0, 0, 0, 1);
    const outline = (ux: number, uz: number, slope: number): HTMLCanvasElement => {
      // a point at height y moves away from the light by slope · (y − floor)
      const lay = new THREE.Matrix4().set(1, ux * slope, 0, -ux * slope * floor, 0, 0, 0, floor, 0, uz * slope, 1, -uz * slope * floor, 0, 0, 0, 1);
      camera.projectionMatrix.multiplyMatrices(view, lay);
      camera.projectionMatrixInverse.copy(camera.projectionMatrix).invert();
      renderer.setRenderTarget(target);
      renderer.setClearColor(0x000000, 0);
      renderer.clear();
      renderer.render(stage, camera);
      renderer.readRenderTargetPixels(target, 0, 0, cw, ch, pixels);
      const image = new ImageData(cw, ch);
      // the target's rows run from the bottom, the canvas's from the top
      for (let r = 0; r < ch; ++r) {
        const from = (ch - 1 - r) * cw * 4;
        for (let i = 0; i < cw; ++i) image.data[r * cw * 4 + i * 4 + 3] = pixels[from + i * 4 + 3]!;
      }
      const mask = document.createElement("canvas");
      [mask.width, mask.height] = [cw, ch];
      mask.getContext("2d")!.putImageData(image, 0, 0);
      return mask;
    };
    const slope = 1 / Math.tan(THREE.MathUtils.degToRad(SHADOW.elevationDeg));
    for (let l = 0; l < SHADOW.lights; ++l) {
      const angle = Math.PI / 4 + (l * 2 * Math.PI) / SHADOW.lights;
      g.filter = `blur(${(SHADOW.softMm * px) / 2}px)`;
      g.globalAlpha = SHADOW.alpha;
      g.drawImage(outline(Math.cos(angle), Math.sin(angle), slope), 0, 0);
    }
    g.filter = `blur(${(SHADOW.seamMm * px) / 2}px)`;
    g.globalAlpha = SHADOW.seamAlpha;
    g.drawImage(outline(0, 0, 0), 0, 0);
    g.globalAlpha = 1;

    renderer.setRenderTarget(null);
    renderer.setClearColor(clear.color, clear.alpha);
    parent?.add(machine);
    for (const [o, f] of culled) o.frustumCulled = f;
    (stage.overrideMaterial as THREE.Material).dispose();
    target.dispose();

    const map = keep(new THREE.CanvasTexture(c));
    const plane = new THREE.Mesh(
      keep(new THREE.PlaneGeometry(w, d)),
      keep(new THREE.MeshBasicMaterial({ map, transparent: true, depthWrite: false, color: "#ffffff" })),
    );
    plane.rotateX(-Math.PI / 2);
    plane.position.set(x0 + w / 2, floor + 0.3, z0 + d / 2);
    plane.renderOrder = 1;
    return plane;
  };

  return { background, ring, shadow, dispose: () => owned.forEach((x) => x.dispose()) };
}
