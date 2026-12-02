// The machine's log as it lies on the card: both files in their order, split by the starts of the
// firmware, with filters, a search and a list that draws only the rows in view.
import { signal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import type { Connection } from "../../../link/web-serial";
import { filterLog, formatMs, readLog, writers, type Level, type Log, type LogFilter } from "../../../model/log";
import { connection, noCard, run, status } from "../connection";

// logging.md: the log's two files
const LOG_FILES = ["/log-a.txt", "/log-b.txt"];
const LEVELS: Level[] = ["I", "W", "D"];
const ROW_PX = 22; // the height of a row, which .log-row sets
const SPARE_ROWS = 20; // rows drawn above and below the view, so a quick scroll shows no gap

const log = signal<Log | null>(null);
const filter = signal<LogFilter>({ levels: LEVELS, who: null, start: null, search: "" });
// the connection the log was read for, so a failed read is not repeated after every other piece of work
let readFor: Connection | null = null;

const decoder = new TextDecoder();

async function readFromCard(c: Connection): Promise<string> {
  const texts: string[] = [];
  for (const path of LOG_FILES) texts.push(decoder.decode(await c.link.get(path)));
  const read = readLog(texts);
  log.value = read;
  return `${read.lines.length} log lines read, ${read.starts.length} starts`;
}

// Saves the lines in view as a text file.
async function download(lines: string) {
  const name = "machine-log.txt";
  type SavePicker = (o: { suggestedName: string }) => Promise<{ createWritable(): Promise<{ write(d: string): Promise<void>; close(): Promise<void> }> }>;
  const save = (globalThis as { showSaveFilePicker?: SavePicker }).showSaveFilePicker;
  if (save) {
    try {
      const out = await (await save({ suggestedName: name })).createWritable();
      await out.write(lines);
      await out.close();
    } catch {
      // the dialog was closed without a place
    }
    return;
  }
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([lines], { type: "text/plain" }));
  a.download = name;
  a.click();
  URL.revokeObjectURL(a.href);
}

function set(change: Partial<LogFilter>) {
  filter.value = { ...filter.value, ...change };
}

export function LogPage() {
  const c = connection.value;
  const working = status.value.kind === "busy";
  const f = filter.value;
  const all = log.value;
  // the log of the card comes in once per connection, as soon as no other work holds the card
  useEffect(() => {
    if (c && c !== readFor && !working) {
      readFor = c;
      void run("Reading the log…", readFromCard);
    }
  }, [c, working]);
  const shown = all ? filterLog(all.lines, f) : [];
  const list = useRef<HTMLDivElement>(null);
  const [scroll, setScroll] = useState({ top: 0, height: 600 });
  useEffect(() => {
    const el = list.current;
    if (!el) return;
    const measure = () => setScroll({ top: el.scrollTop, height: el.clientHeight });
    measure();
    const observer = typeof ResizeObserver !== "undefined" ? new ResizeObserver(measure) : null;
    observer?.observe(el);
    return () => observer?.disconnect();
  }, [all]);
  const rows = shown ?? [];
  const first = Math.max(0, Math.floor(scroll.top / ROW_PX) - SPARE_ROWS);
  const last = Math.min(rows.length, Math.ceil((scroll.top + scroll.height) / ROW_PX) + SPARE_ROWS);
  const text = () => rows.map((l) => `#${l.start} ${formatMs(l.ms)} ${l.level} ${l.who} ${l.text}`).join("\n") + "\n";
  return (
    <div class="card-log">
      <div class="card-toolbar actions log-toolbar">
        <button data-action="read-log" disabled={!c || working} onClick={() => void run("Reading the log…", readFromCard)}>
          Read from card
        </button>
        <nav class="seg" aria-label="Levels">
          {LEVELS.map((level) => (
            <button
              key={level}
              class={f.levels.includes(level) ? "on" : ""}
              data-level={level}
              onClick={() => set({ levels: f.levels.includes(level) ? f.levels.filter((x) => x !== level) : [...f.levels, level] })}
            >
              {level}
            </button>
          ))}
        </nav>
        <select data-filter="who" value={f.who ?? ""} onChange={(e) => set({ who: (e.target as HTMLSelectElement).value || null })}>
          <option value="">Every writer</option>
          {(all ? writers(all.lines) : []).map((w) => (
            <option key={w.who} value={w.who}>
              {w.who} ({w.count})
            </option>
          ))}
        </select>
        <select
          data-filter="start"
          value={f.start === null ? "" : String(f.start)}
          onChange={(e) => {
            const v = (e.target as HTMLSelectElement).value;
            set({ start: v === "" ? null : Number(v) });
          }}
        >
          <option value="">Every start</option>
          {(all?.starts ?? []).map((s) => (
            <option key={s.number} value={String(s.number)}>
              Start {s.number}, {s.firmware}
            </option>
          ))}
        </select>
        <input
          class={`log-search${shown === null ? " broken" : ""}`}
          data-filter="search"
          placeholder="Search, /regex/"
          value={f.search}
          onInput={(e) => set({ search: (e.target as HTMLInputElement).value })}
        />
        <span class="log-count" data-count>
          {all ? `${rows.length} of ${all.lines.length}` : ""}
        </span>
        <button data-action="save-log" disabled={rows.length === 0} onClick={() => void download(text())}>
          Download
        </button>
      </div>
      <div class="log-list" ref={list} data-log onScroll={(e) => setScroll({ top: (e.target as HTMLDivElement).scrollTop, height: scroll.height })}>
        {!all ? (
          <p class="muted pane-empty">{c ? "No log read" : noCard()}</p>
        ) : (
          <div class="log-rows" style={{ height: `${rows.length * ROW_PX}px` }}>
            {rows.slice(first, last).map((l, i) => (
              <div
                key={first + i}
                class={`log-row level-${l.level}${l.lost ? " lost" : ""}`}
                style={{ top: `${(first + i) * ROW_PX}px` }}
                data-row
              >
                <span class="log-start">#{l.start}</span>
                <span class="log-time">{formatMs(l.ms)}</span>
                <span class="log-level">{l.level}</span>
                <span class="log-who">{l.who}</span>
                <span class="log-text">{l.text}</span>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
}
