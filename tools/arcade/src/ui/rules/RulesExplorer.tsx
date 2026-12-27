// The rules explorer of the Games view: the playfield on the left, as the drawing or the machine in
// 3D, and the game's rule card on the right. Each line's number stands as a badge at its shots, and
// the line under the pointer lights its shots while the rest of the playfield dims. Explore opens a
// rule as its steps: the picked step's arrow lays itself down from the flipper to the shot and starts
// again, the steps done stand faint, and Play lays down the whole chain in order and loops.
import { useSignal } from "@preact/signals";
import { lazy, Suspense } from "preact/compat";
import { useEffect, useMemo, useState } from "preact/hooks";
import type { GameEntry } from "../../model/games";
import type { Playfield } from "../../model/playfield";
import { badgesOf, ruleCard, wordsOf } from "../../model/rule-card";
import { arrowsOf, coversOf, exploreOf, stepBadges, trailAt, type Arrow, type ExploredRule } from "../../model/rule-steps";
import type { GameRules } from "../../sim/game-check";
import type { Model, State } from "../../state";
import { Drawing, type RuleMarks } from "../Drawing";
import { RuleCardPanel } from "./RuleCard";
import { RuleStepsPanel } from "./RuleSteps";

// the 3D view and three.js load once the explorer shows the machine in 3D
const View3D = lazy(() => import("../View3D").then((m) => ({ default: m.View3D })));

const TICK_MS = 16; // how often the clock moves the trails, about once a frame

// What the playfield shows of a rule: the arrows and badges of the steps done and the picked one, or
// of every step while Play runs. moving names the arrows the clock lays down, which the others stand.
export function stepMarks(rule: ExploredRule, pf: Playfield, picked: number, playing: boolean) {
  const all = arrowsOf(rule, pf, playing ? 0 : picked);
  const arrows: Arrow[] = playing ? all : all.filter((a) => a.step <= picked + 1);
  const moving = arrows.map((a) => playing || a.step === picked + 1);
  const badges = rule.steps
    .filter((s) => playing || s.number <= picked + 1)
    .flatMap((s) =>
      stepBadges(s).map((b) => {
        const i = arrows.findIndex((a) => a.step === s.number && a.ids[a.ids.length - 1] === b.id);
        return i >= 0 && moving[i] ? { ...b, arrow: i } : b;
      }),
    );
  return { arrows, moving, badges };
}

export function RulesExplorer({
  model,
  state,
  game,
  rules,
  onClose,
}: {
  model: Model;
  state: State;
  game: GameEntry;
  rules: GameRules;
  onClose: () => void;
}) {
  const words = useMemo(() => wordsOf(game.files, model.hw.config.shots), [game, model.hw.config.shots]);
  const card = useMemo(() => ruleCard(game.title, rules, words, model.pf), [game, rules, words, model.pf]);
  const [focus, setFocus] = useState<number | null>(null);
  const [explored, setExplored] = useState<string | null>(null);
  const [picked, setPicked] = useState(0);
  const [playing, setPlaying] = useState(false);
  const rule = useMemo(
    () => (explored ? exploreOf(rules, words, model.pf, explored) : null),
    [explored, rules, words, model.pf],
  );
  const steps = useMemo(
    () => (rule ? stepMarks(rule, model.pf, picked, playing) : null),
    [rule, model.pf, picked, playing],
  );
  const shown = useSignal<number[]>([]);

  // the clock: the moving arrows lay themselves down one after another, the others stand whole
  useEffect(() => {
    if (!steps) return;
    const full = steps.arrows.map((a) => a.chevrons.length);
    const counts = steps.arrows.filter((_, i) => steps.moving[i]).map((a) => a.chevrons.length);
    const start = Date.now();
    const tick = () => {
      const laid = trailAt(Date.now() - start, counts);
      let k = 0;
      shown.value = full.map((n, i) => (steps.moving[i] ? laid[k++]! : n));
    };
    tick();
    const timer = setInterval(tick, TICK_MS);
    return () => clearInterval(timer);
  }, [steps]);

  // the step whose arrow Play lays down, null once the chain stands whole
  const drawing = (() => {
    if (!steps || !playing) return null;
    const i = steps.arrows.findIndex((a, j) => (shown.value[j] ?? 0) < a.chevrons.length);
    return i < 0 ? null : steps.arrows[i]!.step - 1;
  })();

  const explore = (mode: string) => {
    setExplored(mode);
    setPicked(0);
    setPlaying(false);
    setFocus(null);
  };
  const firstExplore = card.lines.find((l) => l.explore)?.explore ?? null;
  const marks: RuleMarks = steps
    ? { badges: steps.badges, focus: null, arrows: steps.arrows, shown, covers: coversOf(steps.arrows, model.pf, new Set(model.hw.map.ramps.map((r) => r.id))) }
    : { badges: badgesOf(card), focus };

  return (
    <div class="rules-explorer" data-explorer={game.key}>
      <div class="rules-bar">
        <button class="plate" data-action="close-rules" onClick={onClose}>
          ‹ {game.title}
        </button>
        <h2>Rules</h2>
        <nav class="rules-switch">
          <button class={rule ? undefined : "on"} data-rules-level="card" onClick={() => setExplored(null)}>
            Rule card
          </button>
          <button
            class={rule ? "on" : undefined}
            data-rules-level="explore"
            disabled={!firstExplore}
            onClick={() => !rule && firstExplore && explore(firstExplore)}
          >
            Explore
          </button>
        </nav>
      </div>
      <div class="rules-body">
        <div class="rules-stage">
          {state.threeD.value ? (
            <Suspense fallback={<div class="stage" />}>
              <View3D model={model} state={state} onClose={() => (state.threeD.value = false)} rules={marks} />
            </Suspense>
          ) : (
            <Drawing model={model} state={state} rules={marks} />
          )}
        </div>
        {rule ? (
          <RuleStepsPanel
            rule={rule}
            picked={picked}
            playing={playing}
            drawing={drawing}
            onPick={setPicked}
            onPlay={setPlaying}
            onCard={() => setExplored(null)}
          />
        ) : (
          <RuleCardPanel card={card} focus={focus} onFocus={setFocus} onExplore={explore} />
        )}
      </div>
    </div>
  );
}
