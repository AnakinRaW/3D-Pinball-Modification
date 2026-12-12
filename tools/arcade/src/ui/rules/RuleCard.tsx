// A game's rule card in the look of a machine's apron card: the title on a red band over marquee
// bulbs, the balls and the players, and a line for each feature behind a dot in its color, with no number,
// since the features have no order. The line under the pointer
// is the focus, which lights its shots on the playfield. A line whose mode has steps carries Explore.
import { cardHeading, type RuleCard } from "../../model/rule-card";

export function RuleCardPanel({
  card,
  focus,
  onFocus,
  onExplore,
}: {
  card: RuleCard;
  focus: number | null;
  onFocus: (line: number | null) => void;
  onExplore?: (mode: string) => void;
}) {
  return (
    <section class="rule-card" data-rule-card>
      <header class="rule-card-band">
        <h2>{card.title.toUpperCase()}</h2>
        <div class="bulbs" aria-hidden="true" />
      </header>
      <p class="rule-heading">{cardHeading(card)}</p>
      <ul class="rule-lines">
        {card.lines.map((l) => (
          <li
            key={l.number}
            class={`rule-line${focus === l.number ? " focus" : ""}`}
            data-line={l.number}
            onMouseEnter={() => onFocus(l.number)}
            onMouseLeave={() => onFocus(null)}
          >
            <span class="rule-dot" style={{ background: l.color }} />
            <div class="rule-words">
              <h3>{l.title}</h3>
              {l.text && <p>{l.text}</p>}
            </div>
            {l.explore && onExplore && (
              <button class="plate violet rule-explore" data-explore={l.explore} onClick={() => onExplore(l.explore!)}>
                Explore ›
              </button>
            )}
          </li>
        ))}
      </ul>
    </section>
  );
}
