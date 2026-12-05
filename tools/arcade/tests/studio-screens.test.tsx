// @vitest-environment jsdom
// The Screens tab's layout editor: edits of a layout file that change only their lines, the
// completion of keys and values from the schema, the panel with its tree, palette, keys, Undo and
// Save, the text beside the screen with the reader's mistakes, moving and sizing a widget with the
// mouse, and the dev server's writer of the files.
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { Readable } from "node:stream";
import type { IncomingMessage, ServerResponse } from "node:http";
import { CompletionContext, type CompletionResult } from "@codemirror/autocomplete";
import { yaml } from "@codemirror/lang-yaml";
import { EditorState } from "@codemirror/state";
import { EditorView } from "@codemirror/view";
import { signal } from "@preact/signals";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { writeLayout } from "../server/layout-files";
import type { LayoutBox, LayoutProblem } from "../src/sim/layouts";
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../src/sim/screen";
import type { State } from "../src/state";
import { addWidget, applyChange, removeWidget, setKey, valueOf, widgetsOf, type Change } from "../src/ui/studio/tabs/screens/layout-edit";
import { LayoutPanel } from "../src/ui/studio/tabs/screens/LayoutEditor";
import { layoutCompletions, type LayoutSchema } from "../src/ui/studio/tabs/screens/layout-schema";
import { layoutName, layoutTexts, picked, repoLayouts, saved } from "../src/ui/studio/tabs/screens/layouts";
import { boxAt, ScreenPanel } from "../src/ui/studio/tabs/screens/ScreenPanel";
import { scene } from "../src/ui/studio/tabs/screens/screen-state";

// jsdom lays nothing out, so the text editor measures ranges without rectangles
Range.prototype.getClientRects ??= () => [] as unknown as DOMRectList;
Range.prototype.getBoundingClientRect ??= () => new DOMRect();

const notice = readFileSync(resolve("../../firmware/src/resources/views/notice-view.yml"), "utf8").replace(/\r\n/g, "\n");
const edit = (text: string, change: Change | null) => {
  expect(change).not.toBeNull();
  return applyChange(text, change!);
};
// the lines that differ between two texts of the same length in lines
const changedLines = (a: string, b: string) => {
  const left = a.split("\n");
  return b.split("\n").filter((line, i) => line !== left[i]);
};

// a schema of the shape the module's slide reader gives, cut down to what the tests reach
const SCHEMA: LayoutSchema = {
  properties: { widgets: { $ref: "#/$defs/widgets" } },
  $defs: {
    widgets: { type: "array" },
    widget: { properties: { type: { enum: ["label", "stack", "card"] } } },
    color: { enum: ["cream", "gold"] },
    animation: { type: "object", properties: { property: { enum: ["x", "y"] }, ms: { type: "integer", minimum: 0, maximum: 60000 } } },
    kind_label: {
      description: "a text",
      properties: { type: { const: "label" }, name: { type: "string" }, x: { type: "integer", minimum: -640, maximum: 640 }, color: { $ref: "#/$defs/color" } },
    },
    kind_stack: {
      description: "widgets in a row or a column",
      properties: { type: { const: "stack" }, name: { type: "string" }, width: { anyOf: [{ type: "integer" }, { const: "content" }] }, widgets: { $ref: "#/$defs/widgets" } },
    },
    kind_card: {
      description: "a card",
      properties: { type: { const: "card" }, title: { type: "string" }, wrap: { type: "boolean" }, widgets: { $ref: "#/$defs/widgets" } },
    },
  },
};

describe("an edit of a layout file", () => {
  it("numbers the widgets as the slide reader does, each before the widgets inside it", () => {
    const widgets = widgetsOf(notice);
    expect(widgets.slice(0, 4).map((w) => [w.type, w.name, w.depth])).toEqual([
      ["rays", "rays", 0],
      ["backdrop", "backdrop", 0],
      ["card", "card", 1],
      ["stack", "body", 2],
    ]);
    expect(widgets.find((w) => w.name === "bulb_0")?.parent).toBe(widgets.find((w) => w.name === "line_0")?.index);
    expect(widgetsOf("widgets: [")).toEqual([]);
  });

  it("changes a value in place and touches no other line", () => {
    const card = widgetsOf(notice).find((w) => w.name === "card")!.index;
    const next = edit(notice, setKey(notice, card, "width", 280));
    expect(changedLines(notice, next)).toEqual(["        width: 280"]);
    expect(valueOf(next, card, "width")).toBe(280);
    expect(valueOf(edit(notice, setKey(notice, card, "title", "NO CARD, NO GAME")), card, "title")).toBe("NO CARD, NO GAME");
  });

  it("adds a key before the widgets of a block widget and at the end of a flow widget", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!.index;
    const hidden = edit(notice, setKey(notice, card, "hidden", true));
    expect(hidden).toContain("        align: center\n        hidden: true\n        widgets:");
    const bulb = widgets.find((w) => w.name === "bulb_0")!.index;
    const lit = edit(notice, setKey(notice, bulb, "light", "failed"));
    expect(lit).toContain("{type: bulb, name: bulb_0, margin_top: 3, light: failed}");
    const named = edit(notice, setKey(notice, bulb, "name", "a, b"));
    expect(valueOf(named, bulb, "name")).toBe("a, b");
    // the rays end the file's first widget, so the key follows their last line
    const dim = edit(notice, setKey(notice, 0, "x", 4));
    expect(dim).toContain("    dim: true\n    x: 4\n  - type: backdrop");
  });

  it("takes a key out of a block widget and out of a flow widget, but not the type a list item opens with", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!.index;
    const plain = edit(notice, setKey(notice, card, "align", undefined));
    expect(valueOf(plain, card, "align")).toBeUndefined();
    expect(plain.split("\n").length).toBe(notice.split("\n").length - 1);
    const bulb = widgets.find((w) => w.name === "bulb_0")!.index;
    expect(edit(notice, setKey(notice, bulb, "margin_top", undefined))).toContain("{type: bulb, name: bulb_0}");
    expect(setKey(notice, card, "type", undefined)).toBeNull();
    expect(setKey(notice, card, "widgets", 3)).toBeNull();
    expect(setKey(notice, 999, "x", 1)).toBeNull();
  });

  it("adds a widget after the picked one, inside it, at the end, and into a file without widgets", () => {
    const widgets = widgetsOf(notice);
    const after = addWidget(notice, "label", 0, false)!;
    const next = applyChange(notice, after.change);
    expect(widgetsOf(next)[after.index]).toMatchObject({ type: "label", depth: 0, index: 1 });
    expect(next).toContain("    dim: true\n  - type: label\n  - type: backdrop");

    const buttons = widgets.find((w) => w.name === "buttons")!;
    const inside = addWidget(notice, "label", buttons.index, true)!;
    const placed = widgetsOf(applyChange(notice, inside.change))[inside.index];
    expect(placed).toMatchObject({ type: "label", parent: buttons.index });

    const end = addWidget(notice, "rays", null, false)!;
    const last = widgetsOf(applyChange(notice, end.change));
    expect(last[last.length - 1]).toMatchObject({ type: "rays", depth: 0, index: end.index });

    const bare = addWidget("# a slide\n", "label", null, false)!;
    expect(applyChange("# a slide\n", bare.change)).toBe("# a slide\nwidgets:\n  - type: label\n");

    const rays = addWidget(notice, "label", 0, true)!;
    expect(applyChange(notice, rays.change)).toContain("    dim: true\n    widgets:\n      - type: label\n");
  });

  it("takes a widget out with the widgets inside it, and an emptied list with its key", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!;
    const gone = edit(notice, removeWidget(notice, card.index));
    expect(widgetsOf(gone).map((w) => w.type)).toEqual(["rays", "backdrop"]);
    expect(gone).not.toContain("widgets:\n      - type: card");
    expect(gone).toMatch(/name: backdrop\n?$/);
    const rays = edit(notice, removeWidget(notice, 0));
    expect(widgetsOf(rays)[0].type).toBe("backdrop");
    expect(rays.startsWith(notice.slice(0, notice.indexOf("widgets:")))).toBe(true);
  });
});

describe("the completion of a layout file", () => {
  const offer = (text: string): string[] => {
    const state = EditorState.create({ doc: text, extensions: [yaml()] });
    const result = layoutCompletions(SCHEMA)(new CompletionContext(state, text.length, true)) as CompletionResult | null;
    return result?.options.map((o) => o.label) ?? [];
  };

  it("offers the keys of the widget the cursor stands in, without those written", () => {
    expect(offer("")).toEqual(["widgets"]);
    expect(offer("widgets:\n  - type: card\n    title: A\n    ")).toEqual(["wrap", "widgets"]);
    expect(offer("widgets:\n  - type: stack\n    widgets:\n      - type: label\n        ")).toEqual(["name", "x", "color"]);
    expect(offer("widgets:\n  - type: stack\n    widgets:\n      - type: label\n    ")).toEqual(["name", "width"]);
    expect(offer("widgets:\n  - {type: label, ")).toEqual(["name", "x", "color"]);
  });

  it("offers the values of the key before the cursor", () => {
    expect(offer("widgets:\n  - type: ")).toEqual(["label", "stack", "card"]);
    expect(offer("widgets:\n  - type: label\n    color: ")).toEqual(["cream", "gold"]);
    expect(offer("widgets:\n  - type: card\n    wrap: ")).toEqual(["true", "false"]);
    expect(offer("widgets:\n  - {type: label, color: ")).toEqual(["cream", "gold"]);
    expect(offer("widgets:\n  - type: label\n    x: ")).toEqual([]);
  });
});

// A module with the screen's and the layouts' functions, which records what it is handed.
function fakeModule(problems: (text: string) => LayoutProblem[] = () => []) {
  const pixels = new Uint8Array(SCREEN_WIDTH * SCREEN_HEIGHT * 2);
  const card: LayoutBox = { index: 2, x: 14, y: 40, width: 292, height: 160 };
  const m = {
    loads: [] as [string, string][],
    boxes: [{ index: 0, x: 0, y: 0, width: 320, height: 240 }, card] as LayoutBox[],
    screenBegin: vi.fn(() => true),
    screenScene: vi.fn((_scene: string) => true),
    screenScenes: () => [
      { key: "games", label: "Games", inGame: false },
      { key: "restarted", label: "Restarted", inGame: false },
    ],
    screenPlay: vi.fn(() => true),
    screenAnimate: vi.fn(),
    cardFile: vi.fn(),
    touch: vi.fn(),
    screenPixels: () => pixels,
    screenRectangles: () => 0,
    screenEvents: () => [],
    screenFrames: () => [],
    screenReference: vi.fn(),
    layoutNames: () => ["notice-view"],
    layoutText: () => notice,
    layoutLoad(name: string, text: string) {
      m.loads.push([name, text]);
      const found = problems(text);
      return { ok: !found.length, problems: found };
    },
    layoutSchema: () => JSON.stringify(SCHEMA),
    layoutBoxes: () => m.boxes,
  };
  return m;
}

function testState(): Pick<State, "games" | "selectedGame"> {
  return { games: signal([]), selectedGame: signal<string | null>(null) } as unknown as Pick<State, "games" | "selectedGame">;
}

describe("the layout editor", () => {
  let root: HTMLElement;
  const $ = (selector: string) => root.querySelector(selector) as HTMLElement | null;
  const click = (selector: string) =>
    act(() => {
      $(selector)!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    });
  const text = () => layoutTexts.value["notice-view"];

  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
    layoutTexts.value = repoLayouts();
    saved.value = repoLayouts();
    layoutName.value = "notice-view";
    picked.value = null;
    scene.value = "restarted";
    vi.spyOn(HTMLCanvasElement.prototype, "getContext").mockImplementation(
      () =>
        ({
          createImageData: (w: number, h: number) => ({ width: w, height: h, data: new Uint8ClampedArray(w * h * 4) }),
          putImageData: () => undefined,
        }) as unknown as CanvasRenderingContext2D,
    );
  });
  afterEach(() => {
    render(null, root);
    root.remove();
    vi.restoreAllMocks();
  });

  const both = (m: ReturnType<typeof fakeModule>) =>
    act(() =>
      render(
        <>
          <LayoutPanel module={m} />
          <ScreenPanel module={m} state={testState()} />
        </>,
        root,
      ),
    );

  it("reads the repository's files into the module and shows the text beside the screen", () => {
    expect(repoLayouts()["notice-view"]).toBe(notice);
    const m = fakeModule();
    both(m);
    expect(m.loads[0]).toEqual(["notice-view", notice]);
    expect(m.screenScene).toHaveBeenCalledWith("restarted");
    expect($(".screen-work [data-editor=layout] .cm-content")!.textContent).toContain("type: rays");
    expect($("[data-testid=layout-problems]")!.textContent).toBe("Reads without a mistake");
  });

  it("shows the reader's mistakes at their lines as the text changes", async () => {
    const m = fakeModule((t) => (t.includes("wobble") ? [{ file: "notice-view.yml", line: 6, column: 5, text: "wobble: unknown key of a rays" }] : []));
    both(m);
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    act(() => view.dispatch({ changes: { from: notice.indexOf("    dim: true"), insert: "    wobble: 1\n" } }));
    expect(m.loads[m.loads.length - 1][1]).toContain("wobble: 1");
    expect($("[data-testid=layout-problems]")!.textContent).toBe("1 mistakes");
    await act(() => new Promise((r) => setTimeout(r, 250)));
    expect($(".cm-lintRange-error")).not.toBeNull();
  });

  it("lists the widgets, adds one from the palette into the picked widget, sets a key and takes both back with Undo", () => {
    const m = fakeModule();
    both(m);
    const rows = [...root.querySelectorAll("[data-widget]")].map((b) => b.textContent);
    expect(rows.slice(0, 3)).toEqual(["rays rays", "backdrop backdrop", "card card"]);
    click("[data-widget='2']");
    expect(picked.value).toBe(2);
    click("[data-kind=label]");
    const added = picked.value!;
    expect(widgetsOf(text())[added]).toMatchObject({ type: "label", parent: 2 });
    const x = $("[data-key=x]") as HTMLInputElement;
    act(() => {
      x.value = "12";
      x.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(valueOf(text(), added, "x")).toBe(12);
    const color = $("select[data-key=color]") as HTMLSelectElement;
    act(() => {
      color.value = "gold";
      color.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(valueOf(text(), added, "color")).toBe("gold");
    click("[data-action=undo]");
    click("[data-action=undo]");
    click("[data-action=undo]");
    expect(text()).toBe(notice);
    click("[data-action=redo]");
    expect(widgetsOf(text())[added]?.type).toBe("label");
    expect(m.loads[m.loads.length - 1][1]).toBe(text());
  });

  it("takes the picked widget out", () => {
    const m = fakeModule();
    both(m);
    click("[data-widget='0']");
    click("[data-action=remove]");
    expect(widgetsOf(text())[0].type).toBe("backdrop");
    expect(picked.value).toBeNull();
  });

  it("picks the smallest widget under the mouse, moves it and sizes it from its corner", () => {
    expect(boxAt([{ index: 0, x: 0, y: 0, width: 320, height: 240 }, { index: 2, x: 14, y: 40, width: 292, height: 160 }], 20, 50)?.index).toBe(2);
    expect(boxAt([{ index: 0, x: 0, y: 0, width: 10, height: 10 }], 20, 50)).toBeUndefined();
    const m = fakeModule();
    both(m);
    click("[data-action=edit-layout]");
    const canvas = $("canvas.screen-canvas") as HTMLCanvasElement;
    vi.spyOn(canvas, "getBoundingClientRect").mockReturnValue({ left: 0, top: 0, width: SCREEN_WIDTH, height: SCREEN_HEIGHT } as DOMRect);
    const pointer = (type: string, x: number, y: number) =>
      act(() => {
        canvas.dispatchEvent(new PointerEvent(type, { clientX: x, clientY: y, pointerId: 1, bubbles: true }));
      });
    pointer("pointerdown", 100, 100);
    expect(picked.value).toBe(2);
    expect($("[data-testid=screen-pick]")!.style.width).toBe(`${292 * 2}px`);
    pointer("pointermove", 103, 98);
    pointer("pointermove", 105, 97);
    pointer("pointerup", 105, 97);
    expect([valueOf(text(), 2, "x"), valueOf(text(), 2, "y")]).toEqual([5, -3]);
    // the text's cursor stands on the picked widget's first line
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    expect(view.state.doc.lineAt(view.state.selection.main.head).text).toBe("      - type: card");
    expect(m.touch).not.toHaveBeenCalled();
    // the corner of the picked card sizes it
    pointer("pointerdown", 14 + 292 - 1, 40 + 160 - 1);
    pointer("pointermove", 14 + 292 - 11, 40 + 160 + 4);
    pointer("pointermove", 14 + 292 - 21, 40 + 160 + 9);
    pointer("pointerup", 14 + 292 - 21, 40 + 160 + 9);
    expect([valueOf(text(), 2, "width"), valueOf(text(), 2, "height")]).toEqual([272, 170]);
    // Undo takes back one drag at a time, each with every move it made
    click("[data-action=undo]");
    expect([valueOf(text(), 2, "width"), valueOf(text(), 2, "x")]).toEqual([292, 5]);
    click("[data-action=undo]");
    expect(text()).toBe(notice);
    // without Edit the mouse is the finger again
    click("[data-action=edit-layout]");
    pointer("pointerdown", 100, 100);
    expect(m.touch).toHaveBeenCalled();
  });

  it("saves the file through the dev server and keeps Save off until the text changes", async () => {
    const m = fakeModule();
    both(m);
    expect(($("[data-action=save]") as HTMLButtonElement).disabled).toBe(true);
    click("[data-widget='0']");
    click("[data-action=remove]");
    const posted = vi.spyOn(globalThis, "fetch").mockResolvedValue(new Response("notice-view.yml written, 10 characters"));
    click("[data-action=save]");
    await act(() => new Promise((r) => setTimeout(r, 0)));
    expect(posted).toHaveBeenCalledWith("/layouts/notice-view", { method: "POST", body: text() });
    expect($(".layout-said")!.textContent).toBe("notice-view.yml written, 10 characters");
    expect(($("[data-action=save]") as HTMLButtonElement).disabled).toBe(true);
  });
});

describe("the dev server's writer of layout files", () => {
  const post = (folder: string, url: string, body: string, method = "POST") =>
    new Promise<{ status: number; text: string; handled: boolean }>((done) => {
      const request = Object.assign(Readable.from([Buffer.from(body)]), { url, method }) as unknown as IncomingMessage;
      let status = 200;
      const response = {
        set statusCode(s: number) {
          status = s;
        },
        setHeader: () => undefined,
        end: (text: string) => done({ status, text, handled: true }),
      } as unknown as ServerResponse;
      if (!writeLayout(folder, request, response)) done({ status: 0, text: "", handled: false });
    });

  it("writes a file that stands there with the line ends it has, and refuses any other", async () => {
    const folder = mkdtempSync(join(tmpdir(), "layouts-"));
    writeFileSync(join(folder, "notice-view.yml"), "widgets:\r\n  - type: rays\r\n");
    const written = await post(folder, "/layouts/notice-view", "widgets:\n  - type: card\n");
    expect(written.status).toBe(200);
    expect(readFileSync(join(folder, "notice-view.yml"), "utf8")).toBe("widgets:\r\n  - type: card\r\n");
    expect((await post(folder, "/layouts/new-view", "widgets: []")).status).toBe(404);
    expect((await post(folder, "/layouts/..%2Fsecret", "x")).status).toBe(404);
    expect((await post(folder, "/layouts/notice-view", "", "GET")).status).toBe(405);
    expect((await post(folder, "/teensy", "")).handled).toBe(false);
  });
});
