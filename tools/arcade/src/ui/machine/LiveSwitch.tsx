// The switch that plays a page's colors on the LEDs of the connected machine. It lets the LEDs go as
// the page closes.
import { useEffect } from "preact/hooks";
import { linkState } from "./connection";
import { live, liveSaid, startLive, stopLive, type LiveSource } from "./live-lights";

export function LiveSwitch({ source }: { source: LiveSource }) {
  useEffect(() => () => void stopLive(), []);
  const on = live.value !== "off";
  const works = linkState.value === "firmware";
  return (
    <div class="live-switch">
      <button
        data-action="live"
        class={live.value}
        aria-pressed={on}
        disabled={!on && !works}
        title={works ? "" : "Connect the Teensy to use this"}
        onClick={() => void (on ? stopLive() : startLive(source))}
      >
        <i /> Live on the machine
      </button>
      {liveSaid.value && (
        <p class="current-dimmed" data-testid="live-said">
          {liveSaid.value}
        </p>
      )}
    </div>
  );
}
