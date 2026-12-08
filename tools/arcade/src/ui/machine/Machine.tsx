// The Machine view: the real machine on the USB cable, its pages in the rail at the left in the
// groups of the machine's SETTINGS menu, and the open page beside it. The link itself is the pill in
// the top bar.
import { signal } from "@preact/signals";
import { Suspense } from "preact/compat";
import { useEffect } from "preact/hooks";
import type { Model } from "../../state";
import { connection, linkState, loadChecker, port, status } from "./connection";
import { machineModel } from "./drawing";
import type { LinkState } from "./connection";
import { GROUPS, SECTIONS, section } from "./sections";

// the open page, by its key
export const open = signal("devices");
// whether the view itself opened the serial monitor, for a program that showed no card service at first
let monitorForProgram = false;

// What a page that does not work with the link needs: the Teensy on the cable, or the pinball
// firmware on it.
function needs(link: LinkState): string {
  return link === "other" ? "This page needs the pinball firmware on the Teensy." : "Connect the Teensy to use this page.";
}

export function MachineView({ model }: { model?: Model }) {
  useEffect(loadChecker, []);
  // the pages that draw the machine take its drawing from here
  if (model && machineModel.peek() !== model) machineModel.value = model;
  const link = linkState.value;
  const c = connection.value;
  const p = port.value;
  const s = status.value;
  const working = s.kind === "busy";
  // a program without the card service shows its lines, and a card service that answers later
  // brings the files back
  useEffect(() => {
    if (p && !c && !working && open.value !== "serial-monitor") {
      open.value = "serial-monitor";
      monitorForProgram = true;
    } else if (c && monitorForProgram) {
      if (open.value === "serial-monitor") open.value = "devices";
      monitorForProgram = false;
    }
  }, [p, c, working]);
  // every page opens; one that does not work with the link shows with its controls disabled
  const current = section(open.value) ?? SECTIONS[0];
  const Page = current.page;
  const works = current.works(link);
  return (
    <main class="machine-view">
      <nav class="list machine-rail" aria-label="Machine">
        {GROUPS.map((g) => (
          <div key={g} class="rail-group">
            <h3>{g}</h3>
            {SECTIONS.filter((x) => x.group === g).map((x) => {
              const badge = x.badge?.();
              return (
                <button
                  key={x.key}
                  class={`rail-entry${x.key === current.key ? " on" : ""}`}
                  data-section={x.key}
                  data-off={x.works(link) ? undefined : ""}
                  aria-current={x.key === current.key ? "page" : undefined}
                  onClick={() => (open.value = x.key)}
                >
                  <span>{x.label}</span>
                  {badge && <span class={`rail-badge ${badge.tone}`}>{badge.text}</span>}
                </button>
              );
            })}
          </div>
        ))}
        <p class={`card-status ${s.kind}`} data-status={s.kind}>
          {working && <span class="spinner" aria-hidden="true" data-spinner />}
          {s.kind === "off" ? "Not connected" : s.text}
        </p>
      </nav>
      <Suspense fallback={<div class="machine-page" />}>
        {works ? (
          // a page mounts again once its link comes, so it starts its work then
          <Page key="works" />
        ) : (
          <div class="machine-off" data-off-page>
            <p class="machine-needs" data-needs>
              {needs(link)}
            </p>
            <fieldset class="machine-locked" disabled>
              <Page key="off" />
            </fieldset>
          </div>
        )}
      </Suspense>
    </main>
  );
}
