// Where the perimeter strips' LEDs lie on the machine in 3D: the places the drawing gives, the LEDs
// between two anchors, the file tools/arcade/config/led-places.json, and the dev server's writer of it.
import { mkdtempSync, readFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { Readable } from "node:stream";
import { describe, expect, it } from "vitest";
import { writePlaces } from "../server/led-places";
import { DRAWING_TOLERANCE, drawingPlaces, loadPlaces, PLACED_STRIPS, placeLeds, placesText } from "../src/model/led-places";
import type { Strip } from "../src/model/playfield";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";

const { pf, hw } = loadModel(sources);
const strip = (id: string) => pf.items.get(id) as Strip;
const ROUNDING_MM = 0.1; // the file keeps a point to a tenth of a millimeter

describe("the places the drawing gives", () => {
  it("put every LED of each perimeter strip at the drawing's point, and hide the drawing's stretches", () => {
    for (const id of PLACED_STRIPS) {
      const s = strip(id);
      const placed = placeLeds(s.leds.length, drawingPlaces(s));
      s.leds.forEach((led, i) => {
        expect(Math.hypot(placed[i].point[0] - led.point[0], placed[i].point[1] - led.point[1])).toBeLessThanOrEqual(DRAWING_TOLERANCE + ROUNDING_MM);
        expect(placed[i].hidden).toBe(led.hidden);
      });
      // the hidden stretches are the config's gaps
      expect(drawingPlaces(s).hidden).toEqual(hw.config.groups[hw.map.strips[id]].gaps);
    }
  });
});

describe("the LEDs between two anchors", () => {
  const places = {
    anchors: [
      [10, 100, 0],
      [0, 0, 0],
      [20, 100, 50],
    ] as [number, number, number][],
    hidden: [[4, 2]] as [number, number][],
  };
  it("lie evenly on the line between them, in the anchors' LED order", () => {
    const placed = placeLeds(21, places);
    expect(placed[5].point).toEqual([50, 0]);
    expect(placed[10].point).toEqual([100, 0]);
    expect(placed[15].point).toEqual([100, 25]);
  });
  it("stay on the first or the last anchor before or after them, and hide the runs given", () => {
    const placed = placeLeds(24, { ...places, anchors: places.anchors.filter((a) => a[0] > 0) });
    expect(placed[3].point).toEqual([100, 0]);
    expect(placed[23].point).toEqual([100, 50]);
    expect(placed.map((l, i) => (l.hidden ? i : -1)).filter((i) => i >= 0)).toEqual([4, 5]);
  });
});

describe("the file of the places", () => {
  it("holds every perimeter strip, and reads back as it was written", () => {
    const places = loadPlaces(sources.ledPlacesJson, pf.strips);
    expect(Object.keys(places)).toEqual(PLACED_STRIPS);
    expect(loadPlaces(placesText(places), pf.strips)).toEqual(places);
  });
  it("gives the drawing's places for a strip it lacks or for a text that is no JSON", () => {
    const left = PLACED_STRIPS[0];
    const fromDrawing = drawingPlaces(strip(left));
    expect(loadPlaces("{}", pf.strips)[left]).toEqual(fromDrawing);
    expect(loadPlaces("{ no", pf.strips)[left]).toEqual(fromDrawing);
    expect(loadPlaces(undefined, pf.strips)[left]).toEqual(fromDrawing);
  });
});

describe("the dev server's writer of the places", () => {
  const post = (file: string, url: string, body: string, method = "POST") =>
    new Promise<{ status: number; handled: boolean }>((done) => {
      const request = Object.assign(Readable.from([Buffer.from(body)]), { url, method }) as unknown as IncomingMessage;
      let status = 200;
      const response = {
        set statusCode(s: number) {
          status = s;
        },
        setHeader: () => undefined,
        end: () => done({ status, handled: true }),
      } as unknown as ServerResponse;
      if (!writePlaces(file, request, response)) done({ status: 0, handled: false });
    });

  it("writes JSON with plain line ends, refuses text that is no JSON, and leaves every other request", async () => {
    const file = join(mkdtempSync(join(tmpdir(), "places-")), "led-places.json");
    expect((await post(file, "/led-places", '{\r\n  "a": 1\r\n}\r\n')).status).toBe(200);
    expect(readFileSync(file, "utf8")).toBe('{\n  "a": 1\n}\n');
    expect((await post(file, "/led-places", "{ no")).status).toBe(400);
    expect(readFileSync(file, "utf8")).toBe('{\n  "a": 1\n}\n');
    expect((await post(file, "/led-places", "", "GET")).handled).toBe(false);
    expect((await post(file, "/lights/attract", "x")).handled).toBe(false);
  });
});
