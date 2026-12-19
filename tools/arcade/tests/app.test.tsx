// @vitest-environment jsdom
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { App } from "../src/app";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { clampView, prepareSvg, zoomAt } from "../src/ui/Drawing";
import { studio } from "../src/ui/studio/tabs/lights/Lights";
import { focus, tab as studioTab } from "../src/ui/studio/state";
import { createWorkspace, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { filesOpen, pickedFile } from "../src/ui/studio/files/files-state";
import { panelMaxPx, panels, PANEL_MIN_PX } from "../src/ui/Splitter";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { FIGURES as f } from "../src/model/current";
import { FIRMWARE_GAMES, gamesFromFiles } from "../src/model/games";
import { amps } from "../src/ui/CurrentReadout";

// the module's bytes from disk, since the test environment cannot fetch them
const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = (await loadLights()) !== null;

const model = loadModel(sources);
let root: HTMLElement;
let state: State;

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
  act(() => render(<App model={model} state={state} />, root));
});

afterEach(() => {
  render(null, root);
  root.remove();
  studioTab.value = "lights";
  focus.value = null;
});

const $ = (sel: string) => root.querySelector(sel);
const click = (el: Element | null) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
  });
const svg = () => $("svg.drawing")!;

describe("the drawing", () => {
  it("fills its box", () => {
    const head = prepareSvg(sources.playfieldSvg).slice(0, 300);
    expect(head.startsWith("<svg")).toBe(true);
    expect(head).not.toMatch(/\swidth="/);
    expect(head).toContain('class="drawing"');
  });
});

describe("the views", () => {
  it("stand in the order Features, Games, Replays, Machine on the left, then Studio and the link pill on the right", () => {
    const tabs = [
      ...root.querySelectorAll(".tabs .tab"),
    ] as HTMLButtonElement[];
    expect(tabs.map((t) => t.textContent)).toEqual([
      "Features",
      "Games",
      "Replays",
      "Machine",
      "Studio",
    ]);
    expect(tabs.map((t) => t.disabled)).toEqual([false, false, false, false, false]);
    const bar = [...$(".topbar")!.children].map((c) => c.className);
    expect(bar).toEqual(["brand", "tabs", "spacer", "tabs studio-tab", "link-pill"]);
  });

  it("put the build under the title and the theme switch outside the top bar", () => {
    expect($(".brand .build")!.textContent).toMatch(/^build /);
    expect($(".topbar .theme")).toBeNull();
    expect($(".app > .theme")).not.toBeNull();
  });
});

describe("the Games view", () => {
  const circus = {
    key: "card:circus",
    id: "circus",
    source: "card" as const,
    path: "games/circus/game.yml",
    title: "Big Top Circus",
    sections: ["name", "modes"],
    text: "",
  };
  const zoo = {
    key: "card:zoo",
    id: "zoo",
    source: "card" as const,
    path: "games/zoo/game.yml",
    title: "Zoo",
    sections: [],
    text: "",
    thumbnail: "blob:zoo",
  };

  // One game of the repository and one of the loader test, so the counts do not follow what the
  // folders hold. The firmware's games, which "npm run wasm" lists, are there before any card.
  const ocean = gamesFromFiles("repo", { "games/ocean/game.yml": "format: 1\ntitle: Ocean\n" });
  const reef = gamesFromFiles("test", { "test_game-loader/reef/game.yml": "format: 1\ntitle: Reef\n" });
  const firmware = FIRMWARE_GAMES.length;
  beforeEach(() => {
    const games = { ...model, repoGames: ocean, testGames: reef };
    state = createState(games);
    act(() => render(<App model={games} state={state} />, root));
  });

  it("filters by source, each with its count, and invites to a card while no game is found", () => {
    click($('[data-view="games"]'));
    const chips = [...root.querySelectorAll(".filter-chip")];
    expect(chips.map((c) => c.getAttribute("data-filter"))).toEqual([
      "all",
      "card",
      "firmware",
      "repo",
      "folder",
      "test",
    ]);
    expect(chips.map((c) => c.querySelector(".count")!.textContent)).toEqual([
      String(firmware + 2),
      "0",
      String(firmware),
      "1",
      "0",
      "1",
    ]);
    expect(root.querySelectorAll(".cover").length).toBe(firmware + 2);
    // the card holds no game yet, so its filter shows the way to one
    click($('[data-filter="card"]'));
    expect(root.querySelectorAll(".cover").length).toBe(0);
    expect($(".game-hero.empty h1")!.textContent).toBe("No games yet");
    expect($("[data-action=open-card]")).not.toBeNull();
  });

  it("shows the picked game large, with its source, file and sections, above every game as a cover", () => {
    act(() => {
      state.cardGames.value = [circus, zoo];
    });
    click($('[data-view="games"]'));
    expect(root.querySelectorAll(".cover").length).toBe(2 + firmware + 2);
    click($('[data-game="card:circus"]'));
    const hero = $(".game-hero")!;
    expect(hero.querySelector("h1")!.textContent).toBe("Big Top Circus");
    expect(hero.querySelector(".badge")!.textContent).toBe("Memory card");
    expect(hero.textContent).toContain("games/circus/game.yml");
    expect(
      [...hero.querySelectorAll(".chip")].map((c) => c.textContent),
    ).toEqual(["name", "modes"]);
    expect($('[data-game="card:circus"]')!.classList.contains("selected")).toBe(
      true,
    );
  });

  it("shows only the games of the chosen source", () => {
    act(() => {
      state.cardGames.value = [circus];
    });
    click($('[data-view="games"]'));
    click($('[data-filter="repo"]'));
    expect([...root.querySelectorAll(".cover")].map((c) => c.getAttribute("data-game"))).toEqual(["repo:ocean"]);
    click($('[data-filter="card"]'));
    expect(root.querySelectorAll(".cover").length).toBe(1);
  });

  it("shows a game's thumbnail on its cover, and its initials where it has none", () => {
    act(() => {
      state.cardGames.value = [circus, zoo];
    });
    click($('[data-view="games"]'));
    expect(
      $('[data-game="card:zoo"] img.game-thumb')!.getAttribute("src"),
    ).toBe("blob:zoo");
    expect(
      $('[data-game="card:circus"] .game-thumb.placeholder')!.textContent,
    ).toBe("BT");
  });
});

describe("the theme", () => {
  it("switches between light and dark", () => {
    const button = () => $(".theme") as HTMLButtonElement;
    const first = button().dataset.themeSwitch!;
    click(button());
    expect(document.documentElement.dataset.theme).toBe(first);
    click(button());
    expect(document.documentElement.dataset.theme).not.toBe(first);
  });
});

describe("the Features view", () => {
  it("lists the features on the machine and the ones in the firmware", () => {
    const placed = root.querySelectorAll("ol.features .feature");
    expect(placed.length).toBe(model.features.placed.length);
    expect(placed[0].textContent).toContain("Multiball");
    expect(root.querySelectorAll("ul.features .feature").length).toBe(
      model.features.unplaced.length,
    );
  });

  it("shows the selected feature's card with the stock machine and the mod", () => {
    click($('[data-key="feature-2"]'));
    const card = $(".feature-card")!;
    expect(card.querySelector("h2")!.textContent).toBe("Scoop");
    expect(card.textContent).toContain("On the stock machine");
    expect(card.textContent).toContain("throws it out with a coil");
    expect(card.textContent!.trim()).not.toMatch(/,$/);
  });

  it("lights and labels the selected feature's parts in the drawing", () => {
    click($('[data-key="feature-2"]'));
    expect(
      svg()
        .querySelector('[id="ball-scoop"]')!
        .classList.contains("sim-reveal"),
    ).toBe(true);
    expect(
      svg().querySelector('[id="lamp-scoop"]')!.classList.contains("sim-lit"),
    ).toBe(true);
    expect(
      svg()
        .querySelector('[id="ramp-orbit-left"]')!
        .classList.contains("sim-through"),
    ).toBe(true);
    const labels = [...root.querySelectorAll(".overlay .label")].map(
      (t) => t.textContent,
    );
    expect(labels).toEqual(["Ball scoop", "IR scoop", "Diffuser scoop"]);
    expect(root.querySelectorAll(".overlay .ring").length).toBe(3);
  });

  it("lights a strip's feature and lays no darkening over the drawing", () => {
    click($('[data-key="feature-11"]'));
    expect(
      svg()
        .querySelector('[id="lights-ceiling"]')!
        .classList.contains("sim-lit"),
    ).toBe(true);
    expect(root.querySelector(".overlay mask, .overlay .dim")).toBeNull();
    expect(root.querySelectorAll(".overlay .halo").length).toBe(
      root.querySelectorAll(".overlay .ring").length,
    );
  });

  it("leaves the apron out for the parts under it and puts it back afterwards", () => {
    const apron = () =>
      svg().querySelector('[id="apron"]')!.classList.contains("sim-hidden");
    click($('[data-key="feature-1"]'));
    expect(apron()).toBe(true);
    for (const ball of ["ball-store-front", "ball-store-back"])
      expect(
        svg().querySelector(`[id="${ball}"]`)!.classList.contains("sim-reveal"),
        ball,
      ).toBe(true);
    expect($(".feature-card")!.textContent).toContain(
      "seesaw separates the two balls",
    );
    click($('[data-key="feature-12"]'));
    expect(apron()).toBe(true);
    click($('[data-key="feature-2"]'));
    expect(apron()).toBe(false);
  });

  it("clears the marks of the feature selected before", () => {
    click($('[data-key="feature-2"]'));
    click($('[data-key="feature-8"]'));
    expect(
      svg().querySelector('[id="lamp-scoop"]')!.classList.contains("sim-lit"),
    ).toBe(false);
    expect(
      [...root.querySelectorAll(".overlay .label")].map((t) => t.textContent),
    ).toEqual(["Bell top", "Bell right"]);
  });

  it("picks no feature at first and leaves the drawing as it is", () => {
    expect($(".feature-card")!.textContent).toContain("Pick a feature");
    expect(svg().classList.contains("sim-features")).toBe(false);
    expect(root.querySelectorAll(".overlay .ring").length).toBe(0);
  });

  it("hides a ramp from the switch bar over the drawing and shows it again", () => {
    const pill = () =>
      $('.ramp-switch [data-ramp="ramp-blue"]') as HTMLButtonElement;
    const hidden = () =>
      svg().querySelector('[id="ramp-blue"]')!.classList.contains("sim-hidden");
    click(pill());
    expect(hidden()).toBe(true);
    expect(pill().getAttribute("aria-pressed")).toBe("false");
    click(pill());
    expect(hidden()).toBe(false);
    click($('.ramp-switch [data-ramp="all"]'));
    for (const r of model.hw.map.ramps)
      expect(
        svg().querySelector(`[id="${r.id}"]`)!.classList.contains("sim-hidden"),
        r.id,
      ).toBe(true);
    click($('.ramp-switch [data-ramp="all"]'));
    expect(state.hiddenRamps.value).toEqual([]);
    // the bar folds into one button and opens again from it
    click($('.ramp-switch [data-action="ramps-fold"]'));
    expect($(".ramp-switch [data-ramp]")).toBeNull();
    click($('.ramp-switch [data-action="ramps-open"]'));
    expect($('.ramp-switch [data-ramp="all"]')).not.toBeNull();
  });

  it("steps to the next feature", () => {
    click($('[data-key="feature-1"]'));
    click([...root.querySelectorAll(".nav button")][1]);
    expect($(".feature-card h2")!.textContent).toBe(
      model.features.placed[1].name,
    );
  });
});

describe("standing alone", () => {
  it("links to nothing outside the app", () => {
    for (const k of model.all.map((f) => f.key)) {
      click($(`[data-key="${k}"]`));
      expect(root.querySelectorAll("a").length, k).toBe(0);
    }
    click(svg().querySelector('[id="sea-lion"]')!.firstElementChild);
    expect(root.querySelectorAll("a").length).toBe(0);
  });
});

// a part of the drawing, or its first shape where it has one, which a click lands on
const part = (id: string) =>
  svg().querySelector(`[id="${id}"]`)!.firstElementChild ??
  svg().querySelector(`[id="${id}"]`);

describe("a click into the drawing", () => {
  it("selects the feature that shows the part", () => {
    click(part("sea-lion"));
    expect($(".feature-card h2")!.textContent).toBe("Rotating sea lion");
    expect($('[data-key="feature-3"]')!.classList.contains("selected")).toBe(
      true,
    );
  });

  it("selects a feature from a lamp on its part and from any LED of its strip", () => {
    click(svg().querySelector('[id="lamp-scoop"]'));
    expect($(".feature-card h2")!.textContent).toBe("Scoop");
    click(svg().querySelector('[id="led-a-5"]'));
    expect($(".feature-card h2")!.textContent).toBe("Ambient light");
  });

  it("opens the card of a part no feature shows", () => {
    click(part("sea-lion"));
    click(part("slingshot-left"));
    expect(state.selected.value).toBe("");
    expect($(".part-card")).not.toBeNull();
    expect(state.inspected.value).toBe("slingshot-left");
  });

  it("clears the feature and the card on the cabinet", () => {
    click(part("slingshot-left"));
    click(part("cabinet"));
    expect($(".feature-card")!.textContent).toContain("Pick a feature");
    expect(state.inspected.value).toBeNull();
  });

  it("zooms with the buttons and back to the whole machine", () => {
    const zoom = () =>
      (root.querySelector(".zoom") as HTMLElement).style.transform;
    expect($('[data-action="zoom-reset"]')!.hasAttribute("disabled")).toBe(
      true,
    );
    click($('[data-action="zoom-in"]'));
    expect(zoom()).toContain("scale(1.5)");
    click($('[data-action="zoom-reset"]'));
    expect(zoom()).toContain("scale(1)");
  });
});

describe("a part's card", () => {
  it("opens from the feature card's chips, in place of the feature's card", () => {
    click($('[data-key="feature-6"]'));
    click($(".feature-card .chip"));
    const card = $(".part-card")!;
    expect($(".feature-card")).toBeNull();
    expect(card.querySelector("h2")!.textContent).toBe("Diffuser top lane 1");
    expect(card.textContent).toContain("Lamps on it");
    expect($(".overlay .inspect-ring")).not.toBeNull();
  });

  it("shows a sensor's driver and channel", () => {
    click($('[data-key="feature-5"]'));
    click(
      [...root.querySelectorAll(".feature-card .chip")].find(
        (c) => c.textContent === "IR ramp green",
      )!,
    );
    expect($(".part-card")!.textContent).toContain("IR sensing");
  });

  it("gives way to the feature's card when it closes or a part is clicked", () => {
    click($('[data-key="feature-6"]'));
    click($(".feature-card .chip"));
    click($(".part-card .close"));
    expect($(".feature-card h2")!.textContent).toBe("Top lanes");
    click($(".feature-card .chip"));
    click(part("sea-lion"));
    expect($(".feature-card h2")!.textContent).toBe("Rotating sea lion");
    expect(state.inspected.value).toBeNull();
  });
});

describe.runIf(built)("the studio", () => {
  const open = async () => {
    click($('[data-view="studio"]'));
    for (let i = 0; i < 100 && studio.status.value === "loading"; i++)
      await new Promise((r) => setTimeout(r, 10));
    await act(async () => {});
    studio.running.value = false;
    studio.selection.value = [{ kind: "playfield" }];
    click(
      [...root.querySelectorAll(".actions button")].find(
        (b) => b.textContent === "Clear",
      )!,
    );
  };
  const advance = () =>
    click(
      [...root.querySelectorAll(".pace button")].find(
        (b) => b.textContent === "+10 ms",
      )!,
    );

  it("runs the firmware's lamps and paints the playfield in the effect's color", async () => {
    await open();
    expect(studio.status.value).toBe("ready");
    expect($(".studio-controls")).not.toBeNull();
    click($('[data-kind="pulse"]'));
    advance();
    const colors = state.glow.value!;
    expect(colors.get("lamp-scoop")!.some((v) => v > 0)).toBe(true);
    expect($(".lights-files .layers")!.textContent).toContain("Pulse · Playfield");
  });

  it("picks the game it edits, with a tab for each part of a game", async () => {
    act(() => {
      state.cardGames.value = [
        {
          key: "card:circus",
          id: "circus",
          source: "card",
          path: "games/circus/game.yml",
          title: "Circus",
          sections: [],
          text: "",
        },
      ];
    });
    await open();
    expect($(".studio-game")!.textContent).toContain("Pick a game");
    click($('[data-action="pick-game"]'));
    click($('.studio-bar [data-game="card:circus"]'));
    expect($(".studio-game")!.textContent).toContain("Circus");
    expect($(".studio-bar .game-list")).toBeNull();
    click($('[data-action="pick-game"]'));
    expect($(".studio-bar .game-list")).not.toBeNull();
    act(() => {
      $(".sub-tabs")!.dispatchEvent(new Event("pointerdown", { bubbles: true }));
    });
    expect($(".studio-bar .game-list")).toBeNull();
    const tabs = [...root.querySelectorAll(".sub-tabs .tab")] as HTMLButtonElement[];
    expect(tabs.map((t) => t.textContent)).toEqual(["Rules", "Screens", "Lights", "Sounds", "Simulate"]);
    expect(tabs.map((t) => t.disabled)).toEqual([false, false, false, false, false]);
  });

  it("keeps the game's files below the left column and the picked one over the stage in every tab", async () => {
    await open();
    act(() => {
      createWorkspace("comet", { "game.yml": "title: Comet\n" });
      workspace.value = { ...workspace.value!, assets: ["audio/hit.wav"] };
      filesOpen.value = true;
    });
    click($('[data-file="audio/hit.wav"]'));
    for (const key of ["rules", "screens", "lights", "sounds", "simulate"]) {
      click($(`[data-studio-tab="${key}"]`));
      expect($(".studio-left > .files-drawer [data-file='game.yml']")).not.toBeNull();
      expect($(".studio-main > [data-preview='audio/hit.wav']")).not.toBeNull();
    }
    act(() => {
      pickedFile.value = null;
      workspace.value = null;
    });
    expect($(".files-drawer")).toBeNull();
  });

  it("shows a placeholder on the tabs still to be built, and the focus once a mode is picked", async () => {
    await open();
    click($('[data-studio-tab="sounds"]'));
    expect($("[data-placeholder] h2")!.textContent).toBe("Sounds");
    expect($("[data-focus]")).toBeNull();
    act(() => {
      focus.value = "jackpot";
    });
    expect($("[data-focus]")!.textContent).toContain("focus: mode jackpot");
    click($("[data-focus] button"));
    expect($("[data-focus]")).toBeNull();
    click($('[data-studio-tab="lights"]'));
  });

  it("shows the machine's display in place of the drawing on Screens, and the drawing again on Lights", async () => {
    await open();
    const tab = (name: string) =>
      [...root.querySelectorAll(".sub-tabs .tab")].find((t) => t.textContent === name)!;
    click(tab("Screens"));
    expect($("canvas.screen-canvas")).not.toBeNull();
    expect($(".stage-3d, svg.drawing")).toBeNull();
    expect($(".studio-controls .actions")).toBeNull();
    expect(tab("Screens").classList.contains("active")).toBe(true);
    click(tab("Lights"));
    expect($("canvas.screen-canvas")).toBeNull();
    expect($(".studio-controls .actions")).not.toBeNull();
  });

  it("shows the machine beside its dark display, the power switch and the toggle switch on Simulate, and the pages on Screens alone", async () => {
    await open();
    const tab = (name: string) =>
      [...root.querySelectorAll(".sub-tabs .tab")].find((t) => t.textContent === name)!;
    click(tab("Simulate"));
    expect($("[data-placeholder]")).toBeNull();
    expect($(".simulate-machine .stage")).not.toBeNull();
    expect($("[data-testid=screen-dark]")).not.toBeNull();
    expect($("[data-action=power]")!.textContent).toBe("Switch on");
    expect($(".screen-scenes")).toBeNull();
    expect($("[data-screen-group]")).toBeNull();
    expect($("[data-action=layout-text]")).toBeNull();
    expect($("[data-action=toggle]")).not.toBeNull();
    // the lights' brightness stays with Lights
    expect(root.textContent).not.toContain("Ambient");
    click(tab("Screens"));
    expect($(".screen-scenes")).not.toBeNull();
    click(tab("Lights"));
  });

  it("resizes a side panel by dragging its bar", async () => {
    await open();
    const before = panels.value.left;
    act(() => {
      $('[data-splitter="left"]')!.dispatchEvent(
        new MouseEvent("mousedown", { bubbles: true, clientX: 300 }),
      );
      window.dispatchEvent(new MouseEvent("mousemove", { clientX: 360 }));
      window.dispatchEvent(new MouseEvent("mouseup", {}));
    });
    expect(panels.value.left).toBe(Math.min(panelMaxPx("left"), before + 60));
    expect(
      ($(".features-view") as HTMLElement).style.gridTemplateColumns,
    ).toContain(`${panels.value.left}px`);
    act(() => {
      $('[data-splitter="left"]')!.dispatchEvent(
        new MouseEvent("mousedown", { bubbles: true, clientX: 0 }),
      );
      window.dispatchEvent(new MouseEvent("mousemove", { clientX: -2000 }));
      window.dispatchEvent(new MouseEvent("mouseup", {}));
    });
    expect(panels.value.left).toBe(PANEL_MIN_PX);
  });

  it("numbers every playfield lamp of the drawing as the firmware counts them", async () => {
    await open();
    const numbers = [...root.querySelectorAll(".lamp-numbers text")];
    expect(numbers.length).toBe(model.pf.lamps.filter((l) => model.hw.spans.has(l.id)).length);
    const scoop = numbers.find(
      (t) => t.getAttribute("data-lamp") === "lamp-scoop",
    )!;
    expect(scoop.textContent).toBe(
      String(model.hw.spans.get("lamp-scoop")!.index),
    );
    click($('[data-view="features"]'));
    expect(root.querySelectorAll(".lamp-numbers text").length).toBe(0);
  });

  it("clears the pick on a click into nothing", async () => {
    await open();
    click(svg().querySelector('[id="lamp-scoop"]'));
    expect($(".overlay .inspect-ring")).not.toBeNull();
    click(svg().querySelector('[id="cabinet"]')!.firstElementChild);
    expect(state.picked.value).toBeNull();
    expect($(".overlay .inspect-ring")).toBeNull();
    click(svg().querySelector('[id="lamp-scoop"]'));
    click($(".drawing-host"));
    expect(state.picked.value).toBeNull();
  });

  it("hides a ramp and shows it again", async () => {
    await open();
    const box = () => $('[data-ramp="ramp-blue"]') as HTMLInputElement;
    const hidden = () =>
      svg().querySelector('[id="ramp-blue"]')!.classList.contains("sim-hidden");
    click(box());
    expect(hidden()).toBe(true);
    click(box());
    expect(hidden()).toBe(false);
  });

  it("takes a lamp clicked in the drawing as the target", async () => {
    await open();
    click(svg().querySelector('[id="lamp-scoop"]'));
    expect([...root.querySelectorAll(".targets .chip")].map((c) => c.getAttribute("data-target"))).toEqual(["lamp:scoop"]);
    expect($(".studio-status")!.textContent).toContain("Lamp scoop · lamp scoop");
    click($('[data-kind="set"]'));
    expect(studio.layers.value[0].label).toBe("Set · scoop");
  });

  it("removes a layer and leaves the lamps dark", async () => {
    await open();
    click($('[data-kind="pulse"]'));
    click($(".layers .close"));
    advance();
    expect(
      [...state.glow.value!.values()].every(([r, g, b]) => r + g + b === 0),
    ).toBe(true);
    expect(studio.layers.value).toEqual([]);
  });

  it("reads the current of the frame the driver sent", async () => {
    await open();
    advance();
    // every LED of the config's lamp groups dark, at its dark draw
    const leds = Object.values(model.hw.config.groups).reduce(
      (n, g) => n + g.leds,
      0,
    );
    expect($('[data-testid="current-led"]')!.textContent).toBe(
      amps((leds * f.pm_dark.value) / f.v_rail.value),
    );
    expect($('[data-testid="current-cap"]')!.textContent).toBe("under cap");
  });

  it("marks the whole layout at full white with three coils past the 3 A adapter and inside the 6 A one", async () => {
    await open();
    const choose = (sel: string, value: string) =>
      act(() => {
        const el = $(sel) as HTMLSelectElement | HTMLInputElement;
        el.value = value;
        el.dispatchEvent(
          new Event(el instanceof HTMLSelectElement ? "change" : "input", {
            bubbles: true,
          }),
        );
      });
    const adapter = (a: number) =>
      click(
        [...root.querySelectorAll(".lights-adapter button")].find(
          (b) => b.textContent === `${a} A`,
        )!,
      );
    adapter(3);
    click($('.swatch[data-color="#ffffff"]'));
    choose('[data-field="target"]', "strip:ambient");
    click($('[data-kind="set"]'));
    // the lighting's ramp takes three frames from dark to full
    for (let frame = 0; frame < 4; frame++) advance();
    const led = () => $('[data-testid="current-led"]')!.textContent!;
    expect(led()).not.toBe(amps(0));
    expect($('[data-testid="current-cap"]')!.textContent).toBe("under cap");
    click($('[data-testid="coil-most"]'));
    expect($('[data-testid="current-coils"]')!.textContent).toBe(
      amps(f.i_coils_at_once.value),
    );
    expect($('[data-testid="current-over"]')).not.toBeNull();
    adapter(6);
    advance();
    expect($('[data-testid="current-over"]')).toBeNull();
    expect($('[data-testid="current-worst"]')!.textContent).toContain(
      amps(f.i_most_6a.value),
    );
    adapter(3);
  });

  it("goes back to the features without the firmware's colors", async () => {
    await open();
    click($('[data-view="features"]'));
    expect(state.glow.value).toBeNull();
    expect($(".feature-card")).not.toBeNull();
  });
});

describe("the playfield's zoom", () => {
  it("keeps the point under the pointer in place", () => {
    const v = zoomAt({ s: 1, x: 0, y: 0 }, 2, 300, 200, 800, 600);
    expect(v.s).toBe(2);
    // the drawing's point under the pointer maps back to the same screen point
    expect((300 - v.x) / v.s).toBe(300);
    expect((200 - v.y) / v.s).toBe(200);
  });

  it("goes no further out than the whole machine and pans no edge into view", () => {
    expect(zoomAt({ s: 2, x: -100, y: -100 }, 0.25, 0, 0, 800, 600)).toEqual({
      s: 1,
      x: 0,
      y: 0,
    });
    expect(clampView({ s: 2, x: 50, y: -900 }, 800, 600)).toEqual({
      s: 2,
      x: 0,
      y: -600,
    });
  });
});
