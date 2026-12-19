// The events on the stage: on the left the events several modes take, each with the count of its
// modes and its mark, and on the right the picked event's stack, the modes that take it by priority,
// each with what the event does there. A cell a higher mode covers names that mode, and a click on a
// cell opens its line in the text.
import { signal } from "@preact/signals";
import { useMemo, useState } from "preact/hooks";
import { focus } from "../../state";
import { checked, shown } from "./check";
import { firmwareMode } from "./FirmwareRules";
import { Mark, severityIn } from "./Mark";
import { actionWords, eventTitle, titlesOf, type EventTitles } from "./event-names";
import { eventSummary, eventsMatching, matrixOf, SELF, stackOf, type MatrixCell, type MatrixEntry } from "./matrix";
import { openAt } from "./rules-state";
import { workspace } from "./workspace";

// the event picked in the list, kept while the view changes
export const pickedEvent = signal<string | null>(null);

// Gets an event as the list shows it, a mode's event of itself as "mode.started".
const headOf = (event: string) => event.replace(`mode.${SELF}.`, "mode.");

// An entry in words: what starts or stops the mode, whether it takes the event, its delay, whether a
// condition guards it, and its actions. The condition and the action lines stand in the tooltip.
function EntryLine({ e, t }: { e: MatrixEntry; t: EventTitles }) {
  const code = [e.condition && `{${e.condition}}`, ...e.actions].filter(Boolean).join("\n");
  const words = [...new Set(e.actions.map((a) => actionWords(a, t)))];
  return (
    <div class={`rules-ev-entry ${e.kind}`} title={code || undefined}>
      {e.kind !== "handler" && <span class="rules-ev-kind">{e.kind === "start" ? "starts" : "stops"}</span>}
      {e.take && <span class="rules-ev-kind take">take</span>}
      {e.condition && (
        <span class="rules-ev-kind if" data-condition={e.condition}>
          if
        </span>
      )}
      {e.afterMs > 0 && <span class="rules-ev-after">{e.afterMs >= 1000 ? `after ${e.afterMs / 1000}s` : `after ${e.afterMs}ms`}</span>}
      {words.length > 0 && <span class="rules-ev-actions">{words.join(" · ")}</span>}
    </div>
  );
}

function StackRow({ c, priority, t }: { c: MatrixCell; priority: number; t: EventTitles }) {
  const s = severityIn(c.findings);
  const open = () => {
    focus.value = c.mode;
    const at = c.entries.find((e) => e.at)?.at;
    if (workspace.value && at) openAt(at.file, at.line, at.column);
    else firmwareMode.value = c.mode;
  };
  return (
    <div class={`rules-ev-row${c.coveredBy.length ? " covered" : ""}${s ? ` ${s}` : ""}${focus.value === c.mode ? " focused" : ""}`} data-cell={`${c.mode}|${c.event}`} onClick={open}>
      <div class="rules-ev-mode">
        <span class="rules-pr">{priority}</span>
        <b title={c.mode}>{t.mode(c.mode)}</b>
        {s && <Mark list={c.findings} />}
      </div>
      <div class="rules-ev-does">
        {c.coveredBy.length > 0 && <div class="rules-ev-cover" data-covered-by={c.coveredBy.join(" ")}>{`↑ ${c.coveredBy.map(t.mode).join(", ")}`}</div>}
        {c.entries.map((e, i) => (
          <EntryLine key={i} e={e} t={t} />
        ))}
      </div>
    </div>
  );
}

export function EventsView() {
  const rules = checked.value?.rules;
  const findings = shown.value;
  const files = workspace.value?.files ?? null;
  const m = useMemo(() => (rules ? matrixOf(rules, findings, files) : null), [rules, findings, files]);
  const titles = useMemo(() => titlesOf(rules ?? null, files), [rules, files]);
  const [filter, setFilter] = useState("");
  const [all, setAll] = useState(false);
  const picked = pickedEvent.value;
  if (!m) return <div class="rules-events" data-events="empty" />;
  const titleOf = (e: string) => eventTitle(e, titles);
  const events = eventsMatching(m, filter, !all, titleOf);
  const event = picked && m.events.includes(picked) ? picked : (events[0] ?? null);
  const pick = (e: string) => (pickedEvent.value = e);
  const byName = new Map(m.modes.map((x) => [x.name, x.priority]));
  return (
    <div class="rules-events" data-events={events.length}>
      <div class="rules-ev-list">
        <input class="rules-ev-filter" data-filter="events" value={filter} placeholder="event" onInput={(e) => setFilter((e.currentTarget as HTMLInputElement).value)} />
        <span class="rules-seg">
          <button class={all ? "" : "on"} data-action="events-shared" onClick={() => setAll(false)}>
            Shared
          </button>
          <button class={all ? "on" : ""} data-action="events-all" onClick={() => setAll(true)}>
            All
          </button>
        </span>
        <div class="rules-ev-names">
          {events.map((e) => {
            const sum = eventSummary(m, e);
            return (
              <button key={e} class={`rules-ev-name${e === event ? " on" : ""}`} data-event={e} title={headOf(e)} onClick={() => pick(e)}>
                <span class="grow rules-ev-label">{titleOf(e)}</span>
                {sum.covered > 0 && <span class="rules-ev-covers">{`↑${sum.covered}`}</span>}
                <Mark list={sum.findings} />
                <span class="rules-ev-count">{sum.modes}</span>
              </button>
            );
          })}
        </div>
      </div>
      <div class="rules-ev-stack" data-event={event ?? ""}>
        {event && (
          <div class="rules-ev-title">
            {titleOf(event)} <code class="rules-ev-id">{headOf(event)}</code>
          </div>
        )}
        {event && stackOf(m, event).map((c) => <StackRow key={c.mode} c={c} priority={byName.get(c.mode) ?? 0} t={titles} />)}
      </div>
    </div>
  );
}
