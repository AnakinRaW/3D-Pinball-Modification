// The mark of a part's mistakes and warnings: ✖ where one is a mistake, ▲ where all are warnings. A
// pointer over it lists them, and a click opens the first one in the text.
import { useState } from "preact/hooks";
import { severityOf, type Finding, type Severity } from "./check";
import { openAt } from "./rules-state";

// the findings a mark lists before it counts the rest
const LISTED = 8;

export const severityIn = (list: Finding[]): Severity | null =>
  list.some((p) => severityOf(p) === "error") ? "error" : list.length ? "warning" : null;

export function Mark({ list, cls = "rules-mark" }: { list: Finding[]; cls?: string }) {
  const [at, setAt] = useState<{ x: number; y: number } | null>(null);
  const s = severityIn(list);
  if (!s) return null;
  // the mistakes first, then the warnings, each in the order of the files
  const sorted = [...list].sort((a, b) => (severityOf(a) === severityOf(b) ? 0 : severityOf(a) === "error" ? -1 : 1));
  const first = sorted[0]!;
  return (
    <span
      class={`${cls} ${s}`}
      data-mark={s}
      onMouseEnter={(e) => {
        const r = (e.currentTarget as HTMLElement).getBoundingClientRect();
        setAt({ x: r.right + 6, y: r.top });
      }}
      onMouseLeave={() => setAt(null)}
      onClick={(e) => {
        e.stopPropagation();
        setAt(null);
        openAt(first.file, Math.max(first.line, 1), Math.max(first.column, 1));
      }}
    >
      {s === "error" ? "✖" : "▲"}
      {at && (
        <span class="rules-tip" data-tip style={{ left: `${Math.min(at.x, window.innerWidth - 380)}px`, top: `${at.y}px` }}>
          {sorted.slice(0, LISTED).map((p, i) => (
            <span key={i} class={`rules-tip-line ${severityOf(p)}`}>
              <span class="mono muted">{p.line > 0 ? `${p.file}:${p.line}` : p.file}</span>
              {p.text}
            </span>
          ))}
          {sorted.length > LISTED && <span class="muted">+{sorted.length - LISTED}</span>}
        </span>
      )}
    </span>
  );
}
