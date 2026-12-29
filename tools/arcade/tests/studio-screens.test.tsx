// @vitest-environment jsdom
// The Screens tab's layout editor: edits of a layout file that change only their lines, the
// completion of keys and values from the schema, the file list with the tree, the add button, Undo
// and Save, the scenes the file builds, the text behind its button with the reader's mistakes, the
// keys of the picked widget and the mistakes in the right panel, moving and sizing a widget with the
// mouse, and the dev server's writer of the files.
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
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
import { LayoutFiles, LayoutProperties } from "../src/ui/studio/tabs/screens/LayoutEditor";
import { choicesByKey, colorKeys, describeAt, detailOf, keysOf, layoutCompletions, sizesFor, valuesUsed, type LayoutSchema } from "../src/ui/studio/tabs/screens/layout-schema";
import { editFit, editScale, fitIn, textShown } from "../src/ui/studio/tabs/screens/ScreenPanel";

// the text pane as the Screens tab opens it, before a test closes it
const textAtStart = textShown.value;
import { boxes, layoutName, layoutTexts, picked, repoLayouts, saved } from "../src/ui/studio/tabs/screens/layouts";
import { boxAt, cursorOf, gripAt, gripOn, ScreenPanel, shareAt, splitGrid, textPlace, textShare } from "../src/ui/studio/tabs/screens/ScreenPanel";
import { EDITOR_PX, editorPx } from "../src/ui/studio/editor-zoom";
import { scene, screensPlaying } from "../src/ui/studio/tabs/screens/screen-state";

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
  properties: { page: { $ref: "#/$defs/widgets" } },
  $defs: {
    widgets: { type: "array" },
    widget: { properties: { label: { $ref: "#/$defs/kind_label" }, stack: { $ref: "#/$defs/kind_stack" }, card: { $ref: "#/$defs/kind_card" } } },
    font_sizes: {
      allOf: [
        { if: { not: { required: ["font"] } }, then: { properties: { size: { enum: [12, 14] } } } },
        { if: { required: ["font"], properties: { font: { const: "display" } } }, then: { properties: { size: { enum: [9, 20] } } } },
        { if: { required: ["font"], properties: { font: { const: "mono" } } }, then: { properties: { size: { enum: [16] } } } },
      ],
    },
    color: { enum: ["cream", "gold"] },
    font: { enum: ["display", "mono"] },
    size: { enum: [9, 12, 14, 16, 20] },
    animation: { type: "object", properties: { property: { enum: ["x", "y"] }, ms: { type: "integer", minimum: 0, maximum: 60000 } } },
    kind_label: {
      description: "a text",
      properties: { name: { type: "string" }, x: { type: "integer", minimum: -640, maximum: 640, description: "pixels from the left" }, color: { $ref: "#/$defs/color" }, text: { type: "string" }, font: { $ref: "#/$defs/font" }, size: { $ref: "#/$defs/size" }, margin: { anyOf: [{ type: "integer" }, { type: "array" }] } },
    },
    kind_stack: {
      description: "widgets in a row or a column",
      properties: { name: { type: "string" }, width: { anyOf: [{ type: "integer" }, { const: "content" }] }, children: { $ref: "#/$defs/widgets" } },
    },
    kind_card: {
      description: "a card",
      properties: { title: { type: "string" }, wrap: { type: "boolean" }, children: { $ref: "#/$defs/widgets" } },
    },
  },
};

describe("an edit of a layout file", () => {
  it("numbers the widgets as the slide reader does, each before the widgets inside it", () => {
    const widgets = widgetsOf(notice);
    expect(widgets.slice(0, 4).map((w) => [w.type, w.name, w.depth])).toEqual([
      ["sunburst_background", "background", 0],
      ["backdrop", "backdrop", 0],
      ["card", "card", 1],
      ["stack", "body", 2],
    ]);
    expect(widgets.find((w) => w.name === "bulb")?.parent).toBe(widgets.find((w) => w.name === "line")?.index);
    expect(widgetsOf("page: [")).toEqual([]);
    // a template holds one widget, and a kind without keys holds nothing
    expect(widgetsOf("template:\n  stack:\n    children:\n      - players: {}\n      - label:\n").map((w) => [w.type, w.depth, w.parent])).toEqual([
      ["stack", 0, null],
      ["players", 1, 0],
      ["label", 1, 0],
    ]);
  });

  it("changes a value in place and touches no other line", () => {
    const card = widgetsOf(notice).find((w) => w.name === "card")!.index;
    const next = edit(notice, setKey(notice, card, "width", 280));
    expect(changedLines(notice, next)).toEqual(["            width: 280"]);
    expect(valueOf(next, card, "width")).toBe(280);
    expect(valueOf(edit(notice, setKey(notice, card, "title", "NO CARD, NO GAME")), card, "title")).toBe("NO CARD, NO GAME");
  });

  it("adds a key before the widgets of a block widget and at the end of a flow widget", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!.index;
    const hidden = edit(notice, setKey(notice, card, "hidden", true));
    expect(hidden).toContain("            v_align: center\n            hidden: true\n            children:");
    const bulb = widgets.find((w) => w.name === "bulb")!.index;
    const lit = edit(notice, setKey(notice, bulb, "light", "failed"));
    expect(lit).toContain("bulb: {name: bulb, margin: [0, 3, 0, 0], light: failed}");
    const named = edit(notice, setKey(notice, bulb, "name", "a, b"));
    expect(valueOf(named, bulb, "name")).toBe("a, b");
    // the sunburst background ends the file's first widget, so the key follows its last line
    const dim = edit(notice, setKey(notice, 0, "x", 4));
    expect(dim).toContain("      dim: true\n      x: 4\n  - backdrop:");
    // a kind without keys takes its first key as a flow mapping
    const bare = "page:\n  - label: {}\n  - label:\n";
    expect(edit(bare, setKey(bare, 0, "x", 4))).toBe("page:\n  - label: {x: 4}\n  - label:\n");
    expect(edit(bare, setKey(bare, 1, "x", 4))).toBe("page:\n  - label: {}\n  - label: {x: 4}\n");
  });

  it("takes a key out of a block widget and out of a flow widget, but not the widgets a widget holds", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!.index;
    const plain = edit(notice, setKey(notice, card, "v_align", undefined));
    expect(valueOf(plain, card, "v_align")).toBeUndefined();
    expect(plain.split("\n").length).toBe(notice.split("\n").length - 1);
    const bulb = widgets.find((w) => w.name === "bulb")!.index;
    expect(edit(notice, setKey(notice, bulb, "margin", undefined))).toContain("bulb: {name: bulb}");
    // a margin reads and writes as its list of numbers
    expect(valueOf(notice, bulb, "margin")).toEqual([0, 3, 0, 0]);
    expect(edit(notice, setKey(notice, bulb, "margin", [0, 4]))).toContain("bulb: {name: bulb, margin: [0, 4]}");
    expect(setKey(notice, card, "children", 3)).toBeNull();
    expect(setKey(notice, 999, "x", 1)).toBeNull();
  });

  it("adds a widget after the picked one, inside it, at the end, and into a file without widgets", () => {
    const widgets = widgetsOf(notice);
    const after = addWidget(notice, "label", 0, false)!;
    const next = applyChange(notice, after.change);
    expect(widgetsOf(next)[after.index]).toMatchObject({ type: "label", depth: 0, index: 1 });
    expect(next).toContain("      dim: true\n  - label: {}\n  - backdrop:");

    const buttons = widgets.find((w) => w.name === "buttons")!;
    const inside = addWidget(notice, "label", buttons.index, true)!;
    const placed = widgetsOf(applyChange(notice, inside.change))[inside.index];
    expect(placed).toMatchObject({ type: "label", parent: buttons.index });

    const end = addWidget(notice, "sunburst_background", null, false)!;
    const last = widgetsOf(applyChange(notice, end.change));
    expect(last[last.length - 1]).toMatchObject({ type: "sunburst_background", depth: 0, index: end.index });

    const bare = addWidget("# a slide\n", "label", null, false)!;
    expect(applyChange("# a slide\n", bare.change)).toBe("# a slide\npage:\n  - label: {}\n");

    const nested = addWidget(notice, "label", 0, true)!;
    expect(applyChange(notice, nested.change)).toContain("      dim: true\n      children:\n        - label: {}\n");
    // a kind without keys opens a block for the widgets inside it, and a template's widget takes no neighbor
    const empty = "page:\n  - stack: {}\n";
    const opened = addWidget(empty, "label", 0, true)!;
    expect(applyChange(empty, opened.change)).toBe("page:\n  - stack:\n      children:\n        - label: {}\n");
    expect(addWidget("template:\n  stack: {}\n", "label", 0, false)).toBeNull();
    expect(addWidget("template:\n  stack: {}\n", "label", null, false)).toBeNull();
  });

  it("takes a widget out with the widgets inside it, and an emptied list with its key", () => {
    const widgets = widgetsOf(notice);
    const card = widgets.find((w) => w.name === "card")!;
    const gone = edit(notice, removeWidget(notice, card.index));
    expect(widgetsOf(gone).map((w) => w.type)).toEqual(["sunburst_background", "backdrop"]);
    expect(gone).not.toContain("children:\n        - card:");
    expect(gone).toMatch(/name: backdrop\n?$/);
    const first = edit(notice, removeWidget(notice, 0));
    expect(widgetsOf(first)[0].type).toBe("backdrop");
    expect(first.startsWith(notice.slice(0, notice.indexOf("page:")))).toBe(true);
  });
});

describe("the completion of a layout file", () => {
  const offer = (text: string): string[] => {
    const state = EditorState.create({ doc: text, extensions: [yaml()] });
    const result = layoutCompletions(SCHEMA)(new CompletionContext(state, text.length, true)) as CompletionResult | null;
    return result?.options.map((o) => o.label) ?? [];
  };

  it("offers the keys of the widget the cursor stands in, without those written", () => {
    expect(offer("")).toEqual(["page"]);
    expect(offer("page:\n  - card:\n      title: A\n      ")).toEqual(["wrap", "children"]);
    expect(offer("page:\n  - stack:\n      children:\n        - label:\n            ")).toEqual(["name", "x", "color", "text", "font", "size", "margin"]);
    expect(offer("page:\n  - stack:\n      children:\n        - label:\n      ")).toEqual(["name", "width"]);
    expect(offer("page:\n  - label: {")).toEqual(["name", "x", "color", "text", "font", "size", "margin"]);
    expect(offer("page:\n  - label: {x: 2, ")).toEqual(["name", "color", "text", "font", "size", "margin"]);
  });

  it("offers the kinds of widgets where a widget starts, in a page's list and under template", () => {
    expect(offer("page:\n  - ")).toEqual(["label", "stack", "card"]);
    expect(offer("page:\n  - stack:\n      children:\n        - ")).toEqual(["label", "stack", "card"]);
    expect(offer("template:\n  ")).toEqual(["label", "stack", "card"]);
    expect(offer("template:\n  stack:\n    ")).toEqual(["name", "width", "children"]);
  });

  it("offers an animation's keys under animate and under each transition's name, and no name for a transition", () => {
    const label = "page:\n  - label:\n";
    expect(offer(`${label}      animate:\n        `)).toEqual(["property", "ms"]);
    expect(offer(`${label}      transitions:\n        `)).toEqual([]);
    expect(offer(`${label}      transitions:\n        close:\n          property: x\n          `)).toEqual(["ms"]);
    expect(offer(`${label}      transitions:\n        close:\n          ms: 9\n        open:\n          `)).toEqual(["property", "ms"]);
  });

  it("offers the file's values inside a text's braces and closes the brace", () => {
    const complete = (text: string, after = "") => {
      const state = EditorState.create({ doc: text + after, extensions: [yaml()] });
      return layoutCompletions(SCHEMA, () => ["score", "ball"])(new CompletionContext(state, text.length, true)) as CompletionResult | null;
    };
    const typed = complete('page:\n  - label: {text: "Score {sc');
    expect(typed!.options.map((o) => [o.label, o.apply])).toEqual([
      ["score", "score}"],
      ["ball", "ball}"],
    ]);
    expect(typed!.from).toBe('page:\n  - label: {text: "Score {'.length);
    expect(complete("page:\n  - label:\n      text: {", "}")!.options.map((o) => o.apply)).toEqual(["score", "ball"]);
    // a flow mapping's brace opens no value
    expect(offer("page:\n  - label: {")).not.toContain("score");
  });

  it("finds each name in braces inside a text, and nothing outside one", () => {
    const text = 'page:\n  - label: {text: "{score} of {best}"}\n  - label: {name: x}\n';
    expect(valuesUsed(text).map((u) => [u.name, text.slice(u.from, u.to)])).toEqual([
      ["score", "{score}"],
      ["best", "{best}"],
    ]);
  });

  it("says what a key under the mouse is, with its values, and what a kind is", () => {
    const text = "page:\n  - label:\n      x: 4\n  - card: {x: 2}\n";
    const at = (word: string, nth = 0) => {
      let i = -1;
      for (let n = 0; n <= nth; n++) i = text.indexOf(word, i + 1);
      return i + 1;
    };
    expect(describeAt(SCHEMA, text, at("x:"))).toEqual({ from: at("x:") - 1, to: at("x:"), text: "x: pixels from the left\n-640 to 640" });
    expect(describeAt(SCHEMA, text, at("label"))!.text).toBe("label: a text");
    expect(describeAt(SCHEMA, text, at("card"))!.text).toBe("card: a card");
    expect(describeAt(SCHEMA, text, at("page"))!.text).toBe("page: the widgets of the page\nlist");
    // a card takes no x, and a value names nothing
    expect(describeAt(SCHEMA, text, at("x:", 1))).toBeNull();
    expect(describeAt(SCHEMA, text, at("4"))).toBeNull();
  });

  it("offers the values of the key before the cursor", () => {
    expect(offer("page:\n  - label:\n      color: ")).toEqual(["cream", "gold"]);
    expect(offer("page:\n  - card:\n      wrap: ")).toEqual(["true", "false"]);
    expect(offer("page:\n  - label: {color: ")).toEqual(["cream", "gold"]);
    expect(offer("page:\n  - label:\n      x: ")).toEqual([]);
    expect(offer("page:\n  - label:\n      margin: ")).toEqual([]);
  });

  it("offers only the sizes the widget's font comes in, the standard font's without one", () => {
    expect(offer("page:\n  - label: {font: display, size: ")).toEqual(["9", "20"]);
    expect(offer("page:\n  - label: {size: ")).toEqual(["12", "14"]);
    expect(offer("page:\n  - label:\n      font: mono\n      size: ")).toEqual(["16"]);
    expect(offer("page:\n  - label:\n      font: display\n  - label:\n      size: ")).toEqual(["12", "14"]);
    expect(sizesFor(SCHEMA, "mono")).toEqual([16]);
    expect(sizesFor(SCHEMA, "comic")).toEqual([]);
  });

  it("names the choices of each key and the keys that take a color", () => {
    const choices = choicesByKey(SCHEMA);
    expect(choices.has("type")).toBe(false);
    expect([...choices.get("font")!]).toEqual(["display", "mono"]);
    expect(choices.has("x")).toBe(false);
    expect([...colorKeys(SCHEMA)]).toEqual(["color"]);
    expect(detailOf(keysOf(SCHEMA, "label").find((k) => k.key === "margin")!.node)).toContain("[left, top, right, bottom]");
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
      { key: "no-card", label: "No card", inGame: false },
    ],
    screenPlay: vi.fn(() => true),
    screenAnimate: vi.fn(),
    cardFile: vi.fn(),
    touch: vi.fn(),
    flipper: vi.fn(() => true),
    screenPixels: () => pixels,
    rectangles: 0,
    screenRectangles: () => m.rectangles,
    screenEvents: () => [],
    screenFrames: () => [],
    layoutNames: () => ["notice-view"],
    layoutText: () => notice,
    layoutValues: (name: string) => (name === "free-play/play" ? ["score"] : []),
    layoutLoad(name: string, text: string) {
      m.loads.push([name, text]);
      const found = problems(text);
      return { ok: !found.length, problems: found };
    },
    layoutSchema: () => SCHEMA,
    layoutColors: () => ({ cream: "#fff3d6", gold: "#ffc94a" }),
    layoutBoxes: () => m.boxes,
    layoutTransitions: (name: string) => (name === "curtain-view" ? ["close", "open"] : []),
    layoutPlay: vi.fn((_name: string, _transition: string) => true),
  };
  return m;
}

// A state with no games, or with the studio on the game of id `game`, titled in capitals.
function testState(game?: string): Pick<State, "games" | "selectedGame" | "game"> {
  const picked = game ? { id: game, title: game.replace(/-/g, " ").toUpperCase() } : null;
  return { games: signal([]), selectedGame: signal<string | null>(null), game: signal(picked) } as unknown as Pick<
    State,
    "games" | "selectedGame" | "game"
  >;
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
    // Each test opens the text pane where it needs it.
    textShown.value = false;
    screensPlaying.value = false;
    root = document.createElement("div");
    document.body.appendChild(root);
    layoutTexts.value = repoLayouts();
    saved.value = repoLayouts();
    layoutName.value = "notice-view";
    picked.value = null;
    scene.value = "restarted";
    editFit.value = false;
    editScale.value = 2;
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

  const both = (m: ReturnType<typeof fakeModule>, game?: string) =>
    act(() =>
      render(
        <>
          <LayoutFiles module={m} state={testState(game)} />
          <ScreenPanel module={m} mode="edit" />
          <LayoutProperties module={m} />
        </>,
        root,
      ),
    );

  it("plays the pages with the Play switch, where a press reaches the touch panel, and edits them again with Edit", () => {
    const m = fakeModule();
    const Screens = () => <ScreenPanel module={m} mode={screensPlaying.value ? "play" : "edit"} />;
    act(() => render(<Screens />, root));
    const press = () =>
      act(() => {
        const canvas = $("canvas.screen-canvas")!;
        canvas.dispatchEvent(new PointerEvent("pointerdown", { clientX: 20, clientY: 20, pointerId: 1, bubbles: true }));
        canvas.dispatchEvent(new PointerEvent("pointerup", { clientX: 20, clientY: 20, pointerId: 1, bubbles: true }));
      });
    expect($("[data-action=screens-edit]")!.getAttribute("aria-pressed")).toBe("true");
    press();
    expect(m.touch).not.toHaveBeenCalled();
    click("[data-action=screens-play]");
    expect(screensPlaying.value).toBe(true);
    expect($("[data-action=screens-play]")!.getAttribute("aria-pressed")).toBe("true");
    // Play keeps the zoom, and the editor's controls keep their place out of reach
    const tools = () => $("[data-action=layout-text]")!.closest(".screen-edit-tools")!;
    expect($("[data-action=screen-zoom-in]")).not.toBeNull();
    expect(tools().classList.contains("idle")).toBe(true);
    expect(tools().hasAttribute("inert")).toBe(true);
    // the touch events take the text's place, so the screen keeps its share of the stage
    act(() => {
      textShown.value = true;
    });
    expect($(".text-pane")!.hidden).toBe(false);
    expect(($(".text-pane-text") as HTMLElement).hidden).toBe(true);
    expect($(".text-pane-events .screen-events")).not.toBeNull();
    press();
    expect(m.touch.mock.calls.map((c) => c[0])).toEqual([true, false]);
    click("[data-action=screens-edit]");
    expect(screensPlaying.value).toBe(false);
    expect(tools().classList.contains("idle")).toBe(false);
    expect(($(".text-pane-text") as HTMLElement).hidden).toBe(false);
    // the editor shows the open file again
    expect(m.screenScene).toHaveBeenLastCalledWith("restarted");
  });

  it("opens with the text beside the screen", () => {
    expect(textAtStart).toBe(true);
  });

  it("reads the repository's files into the module and opens the text in a pane of the stage with its button", () => {
    expect(repoLayouts()["notice-view"]).toBe(notice);
    const m = fakeModule();
    both(m);
    expect(m.loads[0]).toEqual(["notice-view", notice]);
    expect(m.screenScene).toHaveBeenCalledWith("restarted");
    const pane = $(".text-pane")!;
    const editor = $(".text-pane [data-editor=layout]")!;
    expect(pane.hidden).toBe(true);
    expect($("[data-testid=text-split]")!.hidden).toBe(true);
    click("[data-action=layout-text]");
    expect(pane.hidden).toBe(false);
    expect($("[data-testid=text-split]")!.hidden).toBe(false);
    expect(editor.querySelector(".cm-content")!.textContent).toContain("- sunburst_background:");
    click("[data-action=layout-text]");
    expect(pane.hidden).toBe(true);
    expect($("[data-testid=layout-problems]")!.textContent).toBe("No problems");
  });

  it("keeps the host's views and the game's slides apart behind a switch, and finds a file by a search", () => {
    const files = () => [...root.querySelectorAll("[data-layout-file]")].map((e) => e.getAttribute("data-layout-file"));
    const type = (text: string) =>
      act(() => {
        const input = $("[data-action=search-layout]") as HTMLInputElement;
        input.value = text;
        input.dispatchEvent(new Event("input", { bubbles: true }));
      });
    const m = fakeModule();
    both(m, "free-play");
    expect($("[data-scope=game]")!.textContent).toBe("FREE PLAY");
    expect($("[data-scope=host]")!.getAttribute("aria-pressed")).toBe("true");
    expect($("[data-action=pick-layout]")!.textContent).toContain("notice-view.yml");
    // the list opens with the host's views alone and narrows to a search
    click("[data-action=pick-layout]");
    expect(files()).toContain("notice-view");
    expect(files()).not.toContain("free-play/play");
    type("menu");
    expect(files()).toEqual(["edge-menu-view", "test-menu-view"]);
    type("nothing");
    expect(files()).toEqual([]);
    expect($(".layout-picker-menu")!.textContent).toContain("No match");
    // the switch opens the game's slides, whose list holds nothing of the host
    click("[data-scope=game]");
    expect(m.screenScene).toHaveBeenLastCalledWith("free-play");
    expect($("[data-action=pick-layout]")!.textContent).toContain("play.yml");
    click("[data-action=pick-layout]");
    expect(files()).toEqual(["free-play/play"]);
    // back on the host, the file opened there last opens again
    click("[data-scope=host]");
    expect($("[data-action=pick-layout]")!.textContent).toContain("notice-view.yml");
    both(fakeModule(), "star");
    expect(($("[data-scope=game]") as HTMLButtonElement).disabled).toBe(true);
  });

  it("picks a file of the list with Enter on the search", () => {
    const m = fakeModule();
    both(m);
    click("[data-action=pick-layout]");
    act(() => {
      const input = $("[data-action=search-layout]") as HTMLInputElement;
      input.value = "toast";
      input.dispatchEvent(new Event("input", { bubbles: true }));
    });
    act(() => {
      $("[data-action=search-layout]")!.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter", bubbles: true }));
    });
    expect($(".layout-picker-menu")).toBeNull();
    expect($("[data-action=pick-layout]")!.textContent).toContain("toast-view.yml");
    click("[data-action=pick-layout]");
    click("[data-layout-file=notice-view]");
    expect($("[data-action=pick-layout]")!.textContent).toContain("notice-view.yml");
  });

  it("lists the host's views under the folders of their groups and walks the list with the arrow keys", () => {
    const files = () => [...root.querySelectorAll("[data-layout-file]")].map((e) => e.getAttribute("data-layout-file"));
    const cursorAt = () => $("[data-layout-file].cursor")?.getAttribute("data-layout-file");
    const key = (selector: string, k: string) =>
      act(() => {
        $(selector)!.dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
      });
    both(fakeModule());
    // an arrow key on the file's button opens the list at the open file
    key("[data-action=pick-layout]", "ArrowDown");
    expect($(".layout-picker-menu")).not.toBeNull();
    expect([...root.querySelectorAll("[data-layout-folder]")].map((e) => e.getAttribute("data-layout-folder"))).toEqual([
      "in-game",
      "post-game",
      "service",
      "settings",
      "stage",
      "test",
      "built in",
    ]);
    expect(files().indexOf("toast-view")).toBeLessThan(files().indexOf("notice-view"));
    expect(cursorAt()).toBe("notice-view");
    const before = files()[files().indexOf("notice-view") - 1];
    key("[data-action=search-layout]", "ArrowUp");
    expect(cursorAt()).toBe(before);
    key("[data-action=search-layout]", "Enter");
    expect($(".layout-picker-menu")).toBeNull();
    expect($("[data-action=pick-layout]")!.textContent).toContain(`${before}.yml`);
    // a search for a folder lists its files, and the keys stop at the list's ends
    click("[data-action=pick-layout]");
    act(() => {
      const input = $("[data-action=search-layout]") as HTMLInputElement;
      input.value = "in-game";
      input.dispatchEvent(new Event("input", { bubbles: true }));
    });
    expect(files()).toEqual(["balls-view", "edge-menu-view", "shake-view", "status-view", "toast-view"]);
    expect(cursorAt()).toBe("balls-view");
    for (let i = 0; i < 5; i++) key("[data-action=search-layout]", "ArrowDown");
    expect(cursorAt()).toBe("toast-view");
    key("[data-action=search-layout]", "Enter");
    expect($("[data-action=pick-layout]")!.textContent).toContain("in-game/toast-view.yml");
    // Escape closes the list and keeps the open file
    click("[data-action=pick-layout]");
    key("[data-action=search-layout]", "ArrowUp");
    key("[data-action=search-layout]", "Escape");
    expect($(".layout-picker-menu")).toBeNull();
    expect($("[data-action=pick-layout]")!.textContent).toContain("toast-view.yml");
  });

  it("shows a scene the firmware draws without a file from the list's built-in entries, and a file again after it", () => {
    const m = fakeModule();
    both(m);
    click("[data-action=pick-layout]");
    expect($("[data-layout-folder='built in']")).not.toBeNull();
    click("[data-code-scene=loading]");
    expect(m.screenScene).toHaveBeenLastCalledWith("loading");
    expect(scene.value).toBe("loading");
    expect([...root.querySelectorAll("[data-preview]")].map((b) => b.getAttribute("data-preview"))).toEqual(["loading"]);
    // no widget, no text and no transition belong to it
    expect($(".layout-tree")).toBeNull();
    expect(($("[data-action=layout-text]") as HTMLButtonElement).disabled).toBe(true);
    expect($("[data-transition]")).toBeNull();
    // the list marks it, and the keys reach it after the files
    click("[data-action=pick-layout]");
    expect($("[data-code-scene=loading]")!.getAttribute("aria-pressed")).toBe("true");
    click("[data-layout-file=notice-view]");
    expect($(".layout-tree")).not.toBeNull();
    expect($("[data-action=pick-layout]")!.textContent).toContain("notice-view.yml");
    expect(scene.value).not.toBe("loading");
  });

  it("picks the host's layout files, marks the open one and an edited one, and shows the scenes it builds", () => {
    const m = fakeModule();
    scene.value = "games";
    both(m);
    // the editor moves a scene that builds no layout to the open file's first scene
    expect(scene.value).toBe("start-report");
    expect($("[data-action=pick-layout]")!.textContent).toBe("notice-view.yml▾");
    expect([...root.querySelectorAll("[data-preview]")].map((b) => b.getAttribute("data-preview"))).toEqual([
      "start-report",
      "restarted",
      "no-card",
      "end-game",
      "failed-device",
      "reset-stats",
    ]);
    expect($("[data-preview=no-card]")!.textContent).toBe("No card");
    expect($(".screen-preview-row > span")!.textContent).toBe("Sample content");
    click("[data-preview=no-card]");
    expect(m.screenScene).toHaveBeenLastCalledWith("no-card");
    expect($("[data-preview=no-card]")!.getAttribute("aria-pressed")).toBe("true");
    click("[data-widget='0']");
    click("[data-action=remove]");
    expect($("[data-action=pick-layout]")!.textContent).toBe("notice-view.yml edited▾");
  });

  it("lists the reader's mistakes with their lines in the right panel", () => {
    const m = fakeModule((t) => (t.includes("wobble") ? [{ file: "notice-view.yml", line: 6, column: 5, text: "wobble: unknown key of a sunburst_background" }] : []));
    both(m);
    expect($(".layout-problems")).toBeNull();
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    act(() => view.dispatch({ changes: { from: notice.indexOf("    dim: true"), insert: "    wobble: 1\n" } }));
    expect([...root.querySelectorAll(".layout-problems li")].map((li) => li.textContent)).toEqual(["6:5: wobble: unknown key of a sunburst_background"]);
  });

  it("shows the reader's mistakes at their lines as the text changes", async () => {
    const m = fakeModule((t) => (t.includes("wobble") ? [{ file: "notice-view.yml", line: 6, column: 5, text: "wobble: unknown key of a sunburst_background" }] : []));
    both(m);
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    act(() => view.dispatch({ changes: { from: notice.indexOf("    dim: true"), insert: "    wobble: 1\n" } }));
    expect(m.loads[m.loads.length - 1][1]).toContain("wobble: 1");
    expect($("[data-testid=layout-problems]")!.textContent).toBe("1 problem");
    await act(() => new Promise((r) => setTimeout(r, 250)));
    expect($(".cm-lintRange-error")).not.toBeNull();
  });

  it("colors the values that are choices, puts a swatch before a palette's color, and picks the widget of the line clicked", () => {
    const m = fakeModule();
    both(m);
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    const doc = "page:\n  - label: {color: gold, text: card}\n  - stack:\n      children:\n        - card: {title: A}\n";
    act(() => view.dispatch({ changes: { from: 0, to: view.state.doc.length, insert: doc } }));
    const marked = [...root.querySelectorAll(".cm-layout-choice")].map((e) => e.textContent);
    expect(marked).toEqual(["label", "gold", "stack", "card"]);
    const swatches = [...root.querySelectorAll<HTMLElement>(".cm-layout-swatch")];
    expect(swatches.map((s) => s.style.background)).toEqual(["rgb(255, 201, 74)"]);
    const select = (word: string) => act(() => view.dispatch({ selection: { anchor: doc.indexOf(word) }, userEvent: "select.pointer" }));
    select("title: A");
    expect(picked.value).toBe(2);
    select("children:\n        -");
    expect(picked.value).toBe(1);
    select("color: gold");
    expect(picked.value).toBe(0);
    // a cursor the program moves picks nothing
    act(() => view.dispatch({ selection: { anchor: doc.indexOf("title: A") } }));
    expect(picked.value).toBe(0);
  });

  it("offers a slide's values at the text of a widget and warns of a name in braces that is none of them", async () => {
    const m = fakeModule();
    both(m, "free-play");
    click("[data-scope=game]");
    click("[data-widget='0']");
    const text = () => ($("[data-key=text]") as HTMLInputElement).value;
    expect(text()).toBe("{score}");
    expect([...root.querySelectorAll("[data-value]")].map((b) => b.textContent)).toEqual(["{score}"]);
    click("[data-value=score]");
    expect(text()).toBe("{score}{score}");
    const view = EditorView.findFromDOM($(".cm-content")!)!;
    const at = view.state.doc.toString().indexOf("{score}{score}");
    act(() => view.dispatch({ changes: { from: at, to: at + "{score}{score}".length, insert: "{scroe}" } }));
    await act(() => new Promise((r) => setTimeout(r, 250)));
    expect($(".cm-lintRange-warning")).not.toBeNull();
    // a view's file takes no value, so its fields offer none
    click("[data-scope=host]");
    click("[data-widget='0']");
    expect($("[data-value]")).toBeNull();
  });

  it("plays each transition of the open file on the screen from a button, in the file's scene", () => {
    const m = fakeModule();
    both(m);
    const transitions = () => [...root.querySelectorAll("[data-transition]")].map((b) => b.getAttribute("data-transition"));
    expect(transitions()).toEqual([]);
    click("[data-action=pick-layout]");
    click("[data-layout-file=curtain-view]");
    expect(transitions()).toEqual(["close", "open"]);
    m.screenScene.mockClear();
    act(() => {
      scene.value = "games";
    });
    click("[data-transition=open]");
    expect(m.screenScene).toHaveBeenCalledWith("curtain-closed");
    expect(m.layoutPlay).toHaveBeenCalledWith("curtain-view", "open");
  });

  it("lists the widgets, adds one from the palette into the picked widget, sets a key and takes both back with Undo", () => {
    const m = fakeModule();
    both(m);
    const rows = [...root.querySelectorAll("[data-widget]")].map((b) => b.textContent);
    expect(rows.slice(0, 3)).toEqual(["sunburst_background background", "backdrop backdrop", "card card"]);
    click("[data-widget='2']");
    expect(picked.value).toBe(2);
    // the kinds show while the add button is pressed, and adding one hides them again
    expect($("[data-kind=label]")).toBeNull();
    click("[data-action=add-widget]");
    click("[data-kind=label]");
    expect($("[data-kind=label]")).toBeNull();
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

  it("marks the widget the tree picks on the screen, on a sample that builds it, at every item", () => {
    const m = fakeModule();
    // the backdrop shows only in the sample without a card, built for each of two items
    const backdrop: LayoutBox = { index: 1, x: 0, y: 0, width: 320, height: 40 };
    const plain = m.boxes;
    m.layoutBoxes = () => (m.screenScene.mock.lastCall?.[0] === "no-card" ? [...plain, backdrop, { ...backdrop, y: 200 }] : plain);
    both(m);
    expect($("[data-widget='1']")!.classList.contains("absent")).toBe(true);
    expect($("[data-widget='2']")!.classList.contains("absent")).toBe(false);
    click("[data-widget='2']");
    expect(scene.value).toBe("restarted");
    expect($("[data-testid=screen-pick]")!.style.width).toBe(`${292 * 2}px`);
    click("[data-widget='1']");
    expect(scene.value).toBe("no-card");
    expect($("[data-preview=no-card]")!.getAttribute("aria-pressed")).toBe("true");
    expect($("[data-testid=screen-pick]")!.style.height).toBe(`${40 * 2}px`);
    expect([...root.querySelectorAll<HTMLElement>("[data-testid=screen-pick]")].map((e) => e.style.top)).toEqual(["0px", `${200 * 2}px`]);
    expect($("[data-widget='1']")!.classList.contains("absent")).toBe(false);
    // the editor shows no frame budget
    expect($("[data-testid=screen-budget]")).toBeNull();
  });

  it("folds the widgets inside a widget away and opens them again, and keeps the picked one in sight", () => {
    const m = fakeModule();
    both(m);
    const inner = widgetsOf(text()).filter((w) => w.parent === 2).map((w) => String(w.index));
    expect(inner.length).toBeGreaterThan(0);
    const rows = () => [...root.querySelectorAll("[data-widget]")].map((b) => b.getAttribute("data-widget"));
    // only a widget with widgets inside it folds
    expect($("[data-fold='0']")).toBeNull();
    expect($("[data-fold='2']")!.getAttribute("aria-expanded")).toBe("true");
    click("[data-fold='2']");
    expect($("[data-fold='2']")!.getAttribute("aria-expanded")).toBe("false");
    expect(rows().filter((r) => inner.includes(r!))).toEqual([]);
    expect(rows()).toContain("2");
    // a widget picked on the screen opens the widgets around it
    act(() => {
      picked.value = Number(inner[0]);
    });
    expect(rows()).toContain(inner[0]);
    act(() => {
      picked.value = null;
    });
    expect(rows()).not.toContain(inner[0]);
    click("[data-fold='2']");
    expect(rows().filter((r) => inner.includes(r!))).toEqual(inner);
  });

  it("puts the text on the side picked, with the share the separator is dragged to", () => {
    expect(splitGrid("below", 0.4)).toEqual({
      gridTemplateRows: "minmax(0, 0.6fr) 6px minmax(0, 0.4fr)",
      gridTemplateColumns: "minmax(0, 1fr)",
      gridTemplateAreas: '"screen" "split" "text"',
    });
    expect(splitGrid("left", 0.4)).toEqual({
      gridTemplateColumns: "minmax(0, 0.4fr) 6px minmax(0, 0.6fr)",
      gridTemplateRows: "minmax(0, 1fr)",
      gridTemplateAreas: '"text split screen"',
    });
    const stage = { left: 100, top: 0, width: 1000, height: 800 };
    expect(shareAt("right", stage, 700, 0)).toBeCloseTo(0.4);
    expect(shareAt("left", stage, 400, 0)).toBeCloseTo(0.3);
    expect(shareAt("below", stage, 0, 600)).toBeCloseTo(0.25);
    expect(shareAt("above", stage, 0, 10)).toBe(0.15);
    const m = fakeModule();
    act(() => {
      textPlace.value = "below";
      textShare.value = 0.45;
    });
    both(m);
    click("[data-action=layout-text]");
    const stageEl = $(".screen-area")!;
    expect([...root.querySelectorAll("[data-text-at]")].map((b) => b.getAttribute("data-text-at"))).toEqual(["below", "above", "right", "left"]);
    click("[data-text-at=right]");
    expect(stageEl.style.gridTemplateAreas).toBe('"screen split text"');
    vi.spyOn(stageEl, "getBoundingClientRect").mockReturnValue({ left: 0, top: 0, width: 1000, height: 800 } as DOMRect);
    act(() => {
      $("[data-testid=text-split]")!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientX: 550 }));
      window.dispatchEvent(new MouseEvent("mousemove", { clientX: 400 }));
      window.dispatchEvent(new MouseEvent("mouseup", {}));
    });
    expect(textShare.value).toBeCloseTo(0.6);
    expect(stageEl.style.gridTemplateColumns).toBe("minmax(0, 0.4fr) 6px minmax(0, 0.6fr)");
    click("[data-action=layout-text]");
    expect(stageEl.style.gridTemplateAreas).toBe("");
  });

  it("sizes the text with Ctrl and the wheel over the editor, and Ctrl+0 puts it back", () => {
    const m = fakeModule();
    act(() => {
      editorPx.value = EDITOR_PX;
    });
    both(m);
    const host = $("[data-editor=layout]")!;
    const wheel = (deltaY: number, ctrlKey = true) =>
      act(() => {
        host.dispatchEvent(new WheelEvent("wheel", { bubbles: true, cancelable: true, ctrlKey, deltaY }));
      });
    wheel(-100);
    wheel(-100);
    expect(editorPx.value).toBe(EDITOR_PX + 2);
    expect(host.style.getPropertyValue("--editor-px")).toBe(`${EDITOR_PX + 2}px`);
    wheel(100, false);
    expect(editorPx.value).toBe(EDITOR_PX + 2);
    act(() => {
      host.querySelector(".cm-content")!.dispatchEvent(new KeyboardEvent("keydown", { bubbles: true, cancelable: true, ctrlKey: true, key: "0" }));
    });
    expect(editorPx.value).toBe(EDITOR_PX);
    for (let i = 0; i < 40; i++) wheel(100);
    expect(editorPx.value).toBe(9);
    act(() => {
      editorPx.value = EDITOR_PX;
    });
  });

  it("zooms the screen in the editor with its buttons and with Ctrl and the wheel, and fills the pane with Fit", () => {
    // 32 px of padding and 20 px of frame around the screen
    expect(fitIn(52 + 640, 52 + 480)).toBe(2);
    expect(fitIn(52 + 960, 52 + 480)).toBe(2);
    expect(fitIn(100, 100)).toBe(0.5);
    const m = fakeModule();
    act(() => {
      editFit.value = false;
      editScale.value = 2;
    });
    both(m);
    const canvas = $("canvas.screen-canvas") as HTMLCanvasElement;
    expect($(".screen-tools [data-action=layout-text]")).not.toBeNull();
    expect($(".screen-bar")).toBeNull();
    expect($("[data-testid=screen-zoom]")!.textContent).toBe("200 %");
    click("[data-action=screen-zoom-in]");
    expect(canvas.style.width).toBe(`${SCREEN_WIDTH * 2.5}px`);
    act(() => {
      $(".screen-pane")!.dispatchEvent(new WheelEvent("wheel", { bubbles: true, cancelable: true, ctrlKey: true, deltaY: 100 }));
    });
    expect(editScale.value).toBeCloseTo(2.5 / 1.1);
    // the place buttons stand in the bar while the text is closed as well, and take a press with it open
    expect(root.querySelectorAll(".screen-tools [data-text-at]").length).toBe(4);
    expect(($(".screen-tools [data-text-at]") as HTMLButtonElement).disabled).toBe(true);
    click("[data-action=layout-text]");
    expect(($(".screen-tools [data-text-at]") as HTMLButtonElement).disabled).toBe(false);
    click("[data-action=screen-actual]");
    expect(canvas.style.width).toBe(`${SCREEN_WIDTH}px`);
    expect($("[data-action=screen-actual]")!.getAttribute("aria-pressed")).toBe("true");
    expect($(".screen-pane")!.classList.contains("fit")).toBe(false);
    click("[data-action=screen-fit]");
    expect(editFit.value).toBe(true);
    // a fitted screen shows no scroll bars
    expect($(".screen-pane")!.classList.contains("fit")).toBe(true);
    click("[data-action=layout-text]");
    act(() => {
      editFit.value = true;
    });
  });

  it("names what each kind of widget in the tree is", () => {
    const m = fakeModule();
    both(m);
    expect($("[data-widget='2']")!.title).toBe("a card");
  });

  it("takes Undo and Redo from Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z outside the typing in a field", () => {
    const m = fakeModule();
    both(m);
    const key = (target: Element, init: KeyboardEventInit) =>
      act(() => {
        target.dispatchEvent(new KeyboardEvent("keydown", { bubbles: true, cancelable: true, ctrlKey: true, ...init }));
      });
    click("[data-widget='0']");
    click("[data-action=remove]");
    const removed = text();
    key(document.body, { key: "z" });
    expect(text()).toBe(notice);
    key(document.body, { key: "y" });
    expect(text()).toBe(removed);
    key(document.body, { key: "z" });
    key(document.body, { key: "Z", shiftKey: true });
    expect(text()).toBe(removed);
    // a field keeps the keys for what is typed into it, and gives them back once its change took it
    click("[data-widget='1']");
    const field = $(".layout-fields input") as HTMLInputElement;
    act(() => {
      field.value = "moved";
      field.dispatchEvent(new Event("input", { bubbles: true }));
    });
    key(field, { key: "z" });
    expect(text()).toBe(removed);
    act(() => {
      field.dispatchEvent(new Event("change", { bubbles: true }));
    });
    const changed = text();
    expect(changed).not.toBe(removed);
    key(field, { key: "z" });
    expect(text()).toBe(removed);
    key(field, { key: "y" });
    expect(text()).toBe(changed);
  });

  it("takes the places of the widgets afresh with every frame the screen draws", async () => {
    const m = fakeModule();
    const laid = m.boxes;
    // the view has not laid its widgets out when the editor opens
    m.boxes = laid.map((b) => ({ ...b, width: 0, height: 0 }));
    both(m);
    m.boxes = laid;
    m.rectangles = 1;
    await act(() => new Promise((r) => requestAnimationFrame(() => r(undefined))));
    await act(() => new Promise((r) => requestAnimationFrame(() => r(undefined))));
    expect(boxes.value).toEqual(laid);
    click("[data-widget='2']");
    expect($("[data-testid=screen-pick]")!.style.width).toBe(`${292 * 2}px`);
  });

  it("takes hold of the edges and corners of the picked widget, and of its middle to move it", () => {
    const card = { index: 2, x: 14, y: 40, width: 292, height: 160 };
    expect(gripAt(card, 0, 0)).toBeNull();
    expect(gripAt(card, 15, 41)).toEqual({ left: true, right: false, top: true, bottom: false });
    expect(gripAt(card, 160, 199)).toEqual({ left: false, right: false, top: false, bottom: true });
    expect(gripAt(card, 160, 120)).toEqual({ left: false, right: false, top: false, bottom: false });
    // a small box keeps its middle third for moving
    expect(gripAt({ index: 5, x: 0, y: 0, width: 9, height: 9 }, 4, 4)).toEqual({ left: false, right: false, top: false, bottom: false });
    expect(gripAt({ index: 5, x: 0, y: 0, width: 9, height: 9 }, 8, 0)).toEqual({ left: false, right: true, top: true, bottom: false });
    expect(cursorOf(gripAt(card, 15, 41))).toBe("nwse-resize");
    expect(cursorOf(gripAt(card, 305, 41))).toBe("nesw-resize");
    expect(cursorOf(gripAt(card, 15, 120))).toBe("ew-resize");
    expect(cursorOf(gripAt(card, 160, 41))).toBe("ns-resize");
    expect(cursorOf(gripAt(card, 160, 120))).toBe("move");
    expect(cursorOf(null)).toBe("crosshair");
    // a widget built for each item of a list is held at the box under the press
    const entries = [card, { index: 3, x: 0, y: 0, width: 50, height: 20 }, { index: 2, x: 14, y: 210, width: 292, height: 20 }];
    expect(gripOn(entries, 2, 15, 220)?.box).toBe(entries[2]);
    expect(gripOn(entries, 2, 160, 120)?.box).toBe(card);
    expect(gripOn(entries, 3, 160, 120)).toBeNull();
    expect(gripOn(entries, null, 15, 220)).toBeNull();
    const m = fakeModule();
    both(m);
    const canvas = $("canvas.screen-canvas") as HTMLCanvasElement;
    vi.spyOn(canvas, "getBoundingClientRect").mockReturnValue({ left: 0, top: 0, width: SCREEN_WIDTH, height: SCREEN_HEIGHT } as DOMRect);
    const pointer = (type: string, x: number, y: number) =>
      act(() => {
        canvas.dispatchEvent(new PointerEvent(type, { clientX: x, clientY: y, pointerId: 1, bubbles: true }));
      });
    click("[data-widget='2']");
    expect(root.querySelectorAll("[data-testid=screen-pick] .screen-handle").length).toBe(8);
    // the left edge takes width away and moves the card by as much
    pointer("pointermove", 15, 120);
    expect(canvas.style.cursor).toBe("ew-resize");
    pointer("pointerdown", 15, 120);
    pointer("pointermove", 25, 120);
    pointer("pointerup", 25, 120);
    expect([valueOf(text(), 2, "x"), valueOf(text(), 2, "width")]).toEqual([10, 282]);
    // the top edge takes height away and moves the card down by as much
    m.boxes = [{ index: 2, x: 24, y: 40, width: 282, height: 160 }];
    pointer("pointerdown", 160, 41);
    pointer("pointermove", 160, 31);
    pointer("pointerup", 160, 31);
    expect([valueOf(text(), 2, "y"), valueOf(text(), 2, "height")]).toEqual([-10, 170]);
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
    expect(view.state.doc.lineAt(view.state.selection.main.head).text).toBe("        - card:");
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
    // a press beside every widget picks none, and the editor never touches the screen
    m.boxes = [];
    pointer("pointerdown", 100, 100);
    pointer("pointerup", 100, 100);
    expect(picked.value).toBeNull();
    expect(m.touch).not.toHaveBeenCalled();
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
    mkdirSync(join(folder, "views", "in-game"), { recursive: true });
    mkdirSync(join(folder, "games", "free-play", "slides"), { recursive: true });
    writeFileSync(join(folder, "views", "notice-view.yml"), "page:\r\n  - sunburst_background: {}\r\n");
    writeFileSync(join(folder, "views", "in-game", "toast-view.yml"), "page: []\n");
    writeFileSync(join(folder, "games", "free-play", "slides", "play.yml"), "page: []\n");
    const written = await post(folder, "/layouts/notice-view", "page:\n  - card: {}\n");
    expect(written.status).toBe(200);
    expect(readFileSync(join(folder, "views", "notice-view.yml"), "utf8")).toBe("page:\r\n  - card: {}\r\n");
    // a view's file in the folder of its group is found by the view's name
    expect((await post(folder, "/layouts/toast-view", "page:\n  - label: {}\n")).status).toBe(200);
    expect(readFileSync(join(folder, "views", "in-game", "toast-view.yml"), "utf8")).toBe("page:\n  - label: {}\n");
    expect((await post(folder, "/layouts/free-play%2Fplay", "page:\n  - label: {}\n")).status).toBe(200);
    expect(readFileSync(join(folder, "games", "free-play", "slides", "play.yml"), "utf8")).toBe("page:\n  - label: {}\n");
    expect((await post(folder, "/layouts/free-play%2Fattract", "page: []")).status).toBe(404);
    expect((await post(folder, "/layouts/new-view", "page: []")).status).toBe(404);
    expect((await post(folder, "/layouts/..%2Fsecret", "x")).status).toBe(404);
    expect((await post(folder, "/layouts/notice-view", "", "GET")).status).toBe(405);
    expect((await post(folder, "/teensy", "")).handled).toBe(false);
  });
});
