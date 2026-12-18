// The rule card on the stage: each line a feature in the player's words, numbered as the card counts
// them. A line names the mode whose rules build the feature under explore, and a line without one
// stands as not built. A click on a line opens it in game.yml, a click on its mode opens the mode.
import { focus } from "../../state";
import { openEntry, openFile, openPath } from "./rules-state";
import { modePill } from "./Rules";
import { setFile, workspace } from "./workspace";
import { setIn, valueOf } from "./yaml-edit";

interface Line {
  title: string;
  text: string;
  explore: string | null;
  shots: string[];
}

// Gets the card's lines as game.yml writes them.
export function cardLines(gameYml: string): Line[] {
  const card = valueOf(gameYml, ["card"]);
  if (!Array.isArray(card)) return [];
  return card.map((l: unknown) => {
    const o = (l && typeof l === "object" ? l : {}) as Record<string, unknown>;
    const shots = Array.isArray(o.shots) ? o.shots.map(String) : typeof o.shots === "string" ? [o.shots] : [];
    return { title: String(o.title ?? ""), text: String(o.text ?? ""), explore: typeof o.explore === "string" ? o.explore : null, shots };
  });
}

export function CardView() {
  const w = workspace.value!;
  const game = w.files["game.yml"] ?? "";
  const lines = cardLines(game);
  const picked = openPath.value === "game.yml" && openEntry.value[0] === "card" ? openEntry.value[1] : null;
  const add = () => {
    const next = [...((valueOf(game, ["card"]) as unknown[]) ?? []), { title: "FEATURE", text: "One sentence on it." }];
    setFile("game.yml", setIn(game, ["card"], next));
    openFile("game.yml", ["card", next.length - 1]);
  };
  return (
    <div class="rules-card">
      {lines.map((l, i) => {
        const modeText = l.explore ? w.files[`modes/${l.explore}.yml`] : undefined;
        return (
          <div key={i} class={`rules-cline${picked === i ? " selected" : ""}`} data-line={i + 1} onClick={() => openFile("game.yml", ["card", i])}>
            <span class="n">{i + 1}</span>
            <div>
              <b>{l.title}</b>
              <p>{l.text}</p>
              <div class="links">
                {modeText !== undefined ? (
                  <button
                    class="rules-tag"
                    data-explore={l.explore}
                    onClick={(e) => {
                      e.stopPropagation();
                      openFile(`modes/${l.explore}.yml`);
                      focus.value = l.explore;
                    }}
                  >
                    <span class="rules-pr">{modePill(modeText)}</span>
                    {l.explore}
                  </button>
                ) : (
                  <span class="rules-nb">not built</span>
                )}
              </div>
            </div>
          </div>
        );
      })}
      <div>
        <button class="small" data-action="add-line" onClick={add}>
          + Line
        </button>
      </div>
    </div>
  );
}
