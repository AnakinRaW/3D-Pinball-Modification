// The lines of the program that runs on the Teensy as they arrive, and a field that sends a line
// back. The card service's answers stay out of them.
import { signal } from "@preact/signals";
import { useLayoutEffect, useRef } from "preact/hooks";
import type { PortLine } from "../../../link/port-lines";
import { clearLines, linesVersion, port, portLines, sendLine } from "../connection";

const draft = signal("");

// The time of day a line crossed, to the millisecond.
export function formatTime(t: number): string {
  const d = new Date(t);
  const two = (n: number) => String(n).padStart(2, "0");
  return `${two(d.getHours())}:${two(d.getMinutes())}:${two(d.getSeconds())}.${String(d.getMilliseconds()).padStart(3, "0")}`;
}

function Row({ line }: { line: PortLine }) {
  return (
    <div class={`port-row ${line.dir}`} data-line={line.dir}>
      <span class="log-time">{formatTime(line.t)}</span>
      <span class="port-dir">{line.dir === "in" ? "‹" : "›"}</span>
      <span class="port-text">{line.text}</span>
    </div>
  );
}

export function SerialMonitorPage() {
  linesVersion.value;
  const open = !!port.value;
  const list = useRef<HTMLDivElement>(null);
  // the list follows new lines while it is scrolled to its end
  const atEnd = useRef(true);
  useLayoutEffect(() => {
    const el = list.current;
    if (el && atEnd.current) el.scrollTop = el.scrollHeight;
  });
  const submit = async () => {
    const text = draft.value;
    draft.value = "";
    await sendLine(text);
  };
  return (
    <div class="card-lines">
      <div class="card-toolbar actions">
        <span class="log-count" data-count>
          {portLines.length} lines
        </span>
        <button data-action="clear-lines" disabled={portLines.length === 0} onClick={clearLines}>
          Clear
        </button>
      </div>
      <div
        class="port-list"
        ref={list}
        data-lines
        onScroll={(e) => {
          const el = e.target as HTMLDivElement;
          atEnd.current = el.scrollTop + el.clientHeight >= el.scrollHeight - 4;
        }}
      >
        {portLines.length === 0 ? (
          <p class="muted pane-empty">{open ? "No line yet" : "Not connected"}</p>
        ) : (
          portLines.map((l) => <Row key={l.n} line={l} />)
        )}
      </div>
      <form
        class="port-send actions"
        onSubmit={(e) => {
          e.preventDefault();
          void submit();
        }}
      >
        <input
          class="log-search"
          data-input="send"
          placeholder={open ? "A line for the program, sent with Enter" : "Not connected"}
          disabled={!open}
          value={draft.value}
          onInput={(e) => (draft.value = (e.target as HTMLInputElement).value)}
        />
        <button class="primary" type="submit" data-action="send" disabled={!open}>
          Send
        </button>
      </form>
    </div>
  );
}
