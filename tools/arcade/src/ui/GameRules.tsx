// A game's rules as the firmware reads them from its files: the players and the balls, the variables,
// the intro and Post-game, the modes as a stack from the highest priority down with what starts and
// stops each, its lamps, its objects and its handlers, and the shots and groups no mode holds.
import { duration } from "../model/rule-steps";
import type { GameRules, RuleHandler, RuleMode, RuleObject, RulePhase } from "../sim/game-check";

export { duration };

// What an object does, in the words of its keys.
export function objectSummary(o: RuleObject): string {
  const events = o.texts.join(", ");
  switch (o.kind) {
    case "timer":
      return o.tickMs > 0 ? `${o.msLine ?? duration(o.ms)}, tick ${duration(o.tickMs)}` : (o.msLine ?? duration(o.ms));
    case "counter":
      return `${events} × ${o.line ?? o.target}${o.repeat ? ", repeats" : ""}`;
    case "accrual":
      return `${events}${o.repeat ? ", repeats" : ""}`;
    case "sequence":
      return [
        `${o.texts.join(o.flag ? " → " : " + ")}${o.ms > 0 ? ` within ${duration(o.ms)}` : ""}`,
        o.breaks.length > 0 && `broken by ${o.breaks.join(", ")}`,
        o.repeat && "repeats",
      ]
        .filter(Boolean)
        .join(", ");
    case "shot":
      return [o.event, o.lamp && `lamp ${o.lamp}`, o.flag && "stays lit"].filter(Boolean).join(", ");
    case "group":
      return events;
    case "awards":
      return [
        `${o.target} awards, ${o.order}${o.weights.length > 0 ? ` ${o.weights.join(":")}` : ""}`,
        ...o.conditions.map((c, i) => c && `${i} if ${c}`),
      ]
        .filter(Boolean)
        .join(", ");
    case "hurry":
      return `${o.line ?? o.from} → ${o.toLine ?? o.to} over ${o.msLine ?? duration(o.ms)}`;
    case "combo":
      return `${o.texts.join(o.flag ? " → " : " + ")} within ${duration(o.ms)}`;
    case "choice":
      return [
        o.texts.map((t, i) => (o.conditions[i] ? `${t} if ${o.conditions[i]}` : t)).join(" | "),
        o.event && `default ${o.event}`,
        o.ms > 0 && `within ${duration(o.ms)}`,
      ]
        .filter(Boolean)
        .join(", ");
  }
}

function Events({ list }: { list: string[] }) {
  return (
    <>
      {list.map((e) => (
        <code key={e} class="rule-event">
          {e}
        </code>
      ))}
    </>
  );
}

function Objects({ list }: { list: RuleObject[] }) {
  if (list.length === 0) return null;
  return (
    <ul class="rule-objects">
      {list.map((o) => (
        <li key={`${o.kind}.${o.name}`} data-object={`${o.kind}.${o.name}`}>
          <span class="rule-kind">{o.kind}</span>
          <b>{o.name}</b>
          <span class="rule-what">{objectSummary(o)}</span>
        </li>
      ))}
    </ul>
  );
}

function Handler({ h }: { h: RuleHandler }) {
  return (
    <li class="rule-handler">
      <span class="rule-on">
        <code class="rule-event">{h.event}</code>
        {h.afterMs > 0 && <span class="rule-tag">after {duration(h.afterMs)}</span>}
        {h.take && <span class="rule-tag">take</span>}
      </span>
      <span class="rule-actions">
        {h.actions.map((a, i) => (
          <code key={i}>{a}</code>
        ))}
      </span>
    </li>
  );
}

function Phase({ name, phase }: { name: string; phase: RulePhase }) {
  if (phase.actions.length === 0 && !phase.doneWhen) return null;
  return (
    <div class="rule-phase" data-phase={name}>
      <h4>{name}</h4>
      <span class="rule-actions">
        {phase.actions.map((a, i) => (
          <code key={i}>{a}</code>
        ))}
      </span>
      {phase.doneWhen && (
        <span class="rule-row">
          <span class="rule-label">done when</span>
          <code>{phase.doneWhen}</code>
        </span>
      )}
    </div>
  );
}

function Mode({ mode }: { mode: RuleMode }) {
  const tags = [
    mode.priority === 0 && "base",
    mode.bonus && "bonus",
    mode.runsPlay && "runs play",
    mode.once && "once a game",
    mode.group && `group ${mode.group}`,
  ].filter((t): t is string => !!t);
  return (
    <article class={`rule-mode${mode.priority === 0 ? " base" : ""}`} data-mode={mode.name}>
      <span class="rule-priority" title="priority">
        {mode.priority}
      </span>
      <div class="rule-body">
        <h4>
          {mode.name}
          {tags.map((t) => (
            <span key={t} class="rule-tag">
              {t}
            </span>
          ))}
        </h4>
        {mode.startOn.length > 0 && (
          <span class="rule-row">
            <span class="rule-label">start on</span>
            <Events list={mode.startOn} />
          </span>
        )}
        {mode.stopOn.length > 0 && (
          <span class="rule-row">
            <span class="rule-label">stop on</span>
            <Events list={mode.stopOn} />
          </span>
        )}
        {(mode.timeoutMs > 0 || mode.timeoutLine) && (
          <span class="rule-row">
            <span class="rule-label">timeout</span>
            {mode.timeoutLine ?? duration(mode.timeoutMs)}
          </span>
        )}
        {mode.doneWhen && (
          <span class="rule-row">
            <span class="rule-label">done when</span>
            <code>{mode.doneWhen}</code>
          </span>
        )}
        {(mode.slide || mode.lights) && (
          <span class="rule-row">
            {mode.slide && (
              <>
                <span class="rule-label">slide</span>
                <code>{mode.slide}</code>
              </>
            )}
            {mode.lights && (
              <>
                <span class="rule-label">lights</span>
                <code>{mode.lights}</code>
              </>
            )}
          </span>
        )}
        {mode.lamps.length > 0 && (
          <span class="rule-row">
            <span class="rule-label">lamps</span>
            {mode.lamps.map((l) => (
              <span key={l.lamp} class="rule-lamp" data-color={l.color}>
                {l.lamp} {l.color}
                {l.effect !== "steady" && ` ${l.effect}${l.with ? ` with ${l.with}` : ""}`}
              </span>
            ))}
          </span>
        )}
        <Objects list={mode.objects} />
        {mode.handlers.length > 0 && (
          <ul class="rule-handlers">
            {mode.handlers.map((h, i) => (
              <Handler key={i} h={h} />
            ))}
          </ul>
        )}
      </div>
    </article>
  );
}

// The rules of one game.
export function GameRulesView({ rules }: { rules: GameRules }) {
  const modes = [...rules.modes].sort((a, b) => b.priority - a.priority);
  return (
    <section class="game-rules" aria-label="Rules">
      <div class="rule-figures">
        <span>
          <b>{rules.players}</b> players
        </span>
        <span>
          <b>{rules.balls}</b> balls
        </span>
        <span>
          <b>{rules.modes.length}</b> modes
        </span>
      </div>
      {rules.variables.length > 0 && (
        <table class="rule-variables">
          <tbody>
            {rules.variables.map((v) => (
              <tr key={v.name} data-variable={v.name}>
                <td>
                  <b>{v.name}</b>
                  {v.size > 1 && `[${v.size}]`}
                </td>
                <td>{v.scope}</td>
                <td>{v.starts.length > 0 ? v.starts.join(", ") : v.start}</td>
                <td>{[v.times && `× ${v.times}`, v.champion && `champion: ${v.champion}`].filter(Boolean).join(", ")}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
      <Phase name="intro" phase={rules.intro} />
      <div class="rule-stack">
        {modes.map((m) => (
          <Mode key={m.name} mode={m} />
        ))}
      </div>
      <Phase name="post-game" phase={rules.postGame} />
      <Objects list={rules.objects} />
    </section>
  );
}
