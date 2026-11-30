// The link to the Teensy as a pill at the right of the top bar, in every view: what runs on the
// Teensy, and a menu with the restart and the disconnect. Without a link a click connects.
import { signal } from "@preact/signals";
import { webSerialAvailable } from "../../link/web-serial";
import { connect, disconnect, firmware, linkState, released, restartMachine, status, type LinkState } from "./connection";

const menuOpen = signal(false);

function label(link: LinkState): string {
  switch (link) {
    case "off":
      return "Not connected · Connect";
    case "connecting":
      return "Connecting…";
    case "firmware":
      return firmware.value ? `Pinball firmware ${firmware.value}` : "Pinball firmware";
    case "other":
      return "Other program";
    case "away":
      return "Teensy away · reconnects";
    case "lent":
      return `Port with ${released.value}`;
  }
}

export function LinkPill({ openMachine }: { openMachine: () => void }) {
  // read before anything else, so the pill draws again whenever the link changes
  const link = linkState.value;
  const s = status.value;
  if (!webSerialAvailable()) {
    return (
      <span class="link-pill" data-link="unavailable">
        <span class="link-dot off" />
        Needs Chrome or Edge
      </span>
    );
  }
  const working = s.kind === "busy";
  const failed = s.kind === "failed";
  const choose = (act: () => void) => () => {
    menuOpen.value = false;
    act();
  };
  return (
    <span class="link-wrap">
      <button
        class="link-pill"
        data-link={link}
        title={s.kind === "off" ? "Not connected" : s.text}
        aria-expanded={link === "off" ? undefined : menuOpen.value}
        disabled={link === "connecting"}
        onClick={() => (link === "off" ? void connect() : (menuOpen.value = !menuOpen.value))}
      >
        <span class={`link-dot ${failed ? "failed" : link}`} />
        {label(link)}
        {link !== "off" && <span class="link-caret">{menuOpen.value ? "▴" : "▾"}</span>}
      </button>
      {menuOpen.value && link !== "off" && (
        <div class="link-menu" role="menu">
          <p class="muted">{s.kind === "off" ? "Not connected" : s.text}</p>
          <button role="menuitem" data-action="open-machine" onClick={choose(openMachine)}>
            Open Machine
          </button>
          <button role="menuitem" data-action="restart" disabled={working || link !== "firmware"} onClick={choose(() => void restartMachine())}>
            Restart the Teensy
          </button>
          <button role="menuitem" data-action="disconnect" disabled={working} onClick={choose(() => void disconnect())}>
            Disconnect
          </button>
        </div>
      )}
    </span>
  );
}
