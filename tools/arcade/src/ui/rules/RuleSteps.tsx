// One rule of a game as a short run of steps: its title, its sentence and the steps with their figures
// filled, each with its count and its time. The picked step draws its arrow on the playfield. Back and
// Next move one step, and Play lays down the whole chain and loops.
import type { ExploredRule } from "../../model/rule-steps";

export function RuleStepsPanel({
  rule,
  picked,
  playing,
  drawing,
  onPick,
  onPlay,
  onCard,
}: {
  rule: ExploredRule;
  picked: number;
  playing: boolean;
  drawing: number | null; // the step whose arrow Play lays down, null once the chain stands whole
  onPick: (step: number) => void;
  onPlay: (on: boolean) => void;
  onCard: () => void;
}) {
  const last = rule.steps.length - 1;
  const lit = (i: number) => (playing ? drawing === null || drawing === i : picked === i);
  return (
    <section class="rule-card rule-steps" data-rule-steps={rule.mode}>
      <header class="rule-card-band">
        <h2>{rule.title.toUpperCase()}</h2>
        <div class="bulbs" aria-hidden="true" />
      </header>
      {rule.about && <p class="rule-about">{rule.about}</p>}
      <ol class="rule-lines">
        {rule.steps.map((s, i) => (
          <li
            key={s.number}
            class={`rule-line${lit(i) ? " focus" : ""}${!playing && i < picked ? " done" : ""}`}
            data-step={s.number}
            onClick={() => {
              onPlay(false);
              onPick(i);
            }}
          >
            <span class="rule-number">{s.number}</span>
            <div class="rule-words">
              <p>{s.text}</p>
              {(s.count !== null || s.time) && (
                <p class="rule-figures-line">{[s.count !== null && `×${s.count}`, s.time].filter(Boolean).join(" · ")}</p>
              )}
            </div>
          </li>
        ))}
      </ol>
      <nav class="rule-step-nav">
        <button class="plate violet" data-action="rule-card" onClick={onCard}>
          ‹ Rule card
        </button>
        <button class="plate" data-action="step-back" disabled={playing || picked === 0} onClick={() => onPick(picked - 1)}>
          Back
        </button>
        <button class="plate" data-action="step-next" disabled={playing || picked === last} onClick={() => onPick(picked + 1)}>
          Next
        </button>
        <button class={`plate${playing ? " gold" : ""}`} data-action="step-play" onClick={() => onPlay(!playing)}>
          {playing ? "Stop" : "Play"}
        </button>
      </nav>
    </section>
  );
}
