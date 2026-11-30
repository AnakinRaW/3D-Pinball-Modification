// Reads the machine's log as the firmware's logger writes it onto the card: lines such as
// "73021 W lamps no lamp 12" in two files of which each opens with a line such as
// "0 I logger file 7", and a banner at every start of the firmware.

export type Level = "I" | "W" | "D";

export interface LogLine {
  ms: number; // the milliseconds since the start that wrote it
  level: Level;
  who: string; // the writer's name, such as "lamps"
  text: string;
  start: number; // the start it belongs to, counted from 1; 0 before the first banner
  lost: boolean; // a notice of lines the logger had to drop
}

export interface LogStart {
  number: number; // counted from 1 in the log's order
  firmware: string; // such as "0.1.0 debug build"
}

export interface Log {
  lines: LogLine[];
  starts: LogStart[];
  unread: number; // lines that are no log line, such as a line cut off at the end of a file
}

const LINE = /^(\d+) ([IWD]) (\S+) ?(.*)$/;
const HEAD = /^\d+ I logger file (\d+)$/;
const RULE = /^=+$/;
const FIRMWARE = /^firmware (.+)$/;
const LOST = /^\d+ lines lost$/;

// The number in a file's head line, or null for a file without one.
function fileNumber(text: string): number | null {
  const head = HEAD.exec(text.split("\n", 1)[0].trim());
  return head ? Number(head[1]) : null;
}

// Reads the log files, the older file first. A file's head line gives its order, and a file
// without one goes first.
export function readLog(files: string[]): Log {
  const ordered = files
    .filter((text) => text.length > 0)
    .map((text) => ({ text, number: fileNumber(text) ?? -1 }))
    .sort((a, b) => a.number - b.number);
  const lines: LogLine[] = [];
  const starts: LogStart[] = [];
  let unread = 0;
  for (const { text } of ordered) {
    const raw = text.replace(/\r/g, "").split("\n");
    for (let i = 0; i < raw.length; i++) {
      const line = raw[i];
      if (line === "") continue;
      if (HEAD.test(line)) continue;
      const m = LINE.exec(line);
      if (!m) {
        unread++;
        continue;
      }
      const [, ms, level, who, body] = m;
      // A banner is a rule, the machine's name, the firmware and a rule, each from the logger.
      if (who === "logger" && RULE.test(body)) {
        const firmware = FIRMWARE.exec(LINE.exec(raw[i + 2] ?? "")?.[4] ?? "");
        if (firmware && RULE.test(LINE.exec(raw[i + 3] ?? "")?.[4] ?? "")) {
          starts.push({ number: starts.length + 1, firmware: firmware[1] });
          i += 3;
          continue;
        }
      }
      lines.push({
        ms: Number(ms),
        level: level as Level,
        who,
        text: body,
        start: starts.length,
        lost: who === "logger" && LOST.test(body),
      });
    }
  }
  return { lines, starts, unread };
}

// The time since the start, such as "1:02:03.456" or "2:03.456".
export function formatMs(ms: number): string {
  const h = Math.floor(ms / 3600000);
  const m = Math.floor(ms / 60000) % 60;
  const s = Math.floor(ms / 1000) % 60;
  const rest = String(ms % 1000).padStart(3, "0");
  const ss = String(s).padStart(2, "0");
  return h > 0 ? `${h}:${String(m).padStart(2, "0")}:${ss}.${rest}` : `${m}:${ss}.${rest}`;
}

export interface LogFilter {
  levels: Level[]; // the levels shown
  who: string | null; // the writer shown, null for every writer
  start: number | null; // the start shown, null for every start
  search: string; // text a line holds, any case; /…/ for a regular expression
}

// Gets the test a search sets, or null for a regular expression that does not compile.
function matcher(search: string): ((text: string) => boolean) | null {
  const regex = /^\/(.+)\/([a-z]*)$/.exec(search);
  if (regex) {
    try {
      const r = new RegExp(regex[1], regex[2].includes("i") ? regex[2] : `${regex[2]}i`);
      return (text) => r.test(text);
    } catch {
      return null;
    }
  }
  const lower = search.toLowerCase();
  return (text) => text.toLowerCase().includes(lower);
}

// Gets the lines the filter lets through, or null where the search is a broken expression.
export function filterLog(lines: LogLine[], f: LogFilter): LogLine[] | null {
  const matches = matcher(f.search);
  if (!matches) return null;
  return lines.filter(
    (l) =>
      f.levels.includes(l.level) &&
      (f.who === null || l.who === f.who) &&
      (f.start === null || l.start === f.start) &&
      (f.search === "" || matches(`${l.who} ${l.text}`)),
  );
}

// Gets every writer of the log with the count of its lines, most lines first.
export function writers(lines: LogLine[]): { who: string; count: number }[] {
  const counts = new Map<string, number>();
  for (const l of lines) counts.set(l.who, (counts.get(l.who) ?? 0) + 1);
  return [...counts].map(([who, count]) => ({ who, count })).sort((a, b) => b.count - a.count || a.who.localeCompare(b.who));
}
