// The bar over a page that edits the machine config: the text from the card, the repository's defaults,
// the way back onto the card and, on the dev server, the way into the repository.
import { CONFIG_PATH } from "../../link/card-link";
import { config, defaultsSaid, isDefault, loadDefaults, problems, readConfig, saveDefaults, writeToCard } from "./config-text";
import { connection, status } from "./connection";

// refused keeps the text off the card for a reason the page shows
export function ConfigToolbar({ refused = false }: { refused?: boolean }) {
  const c = connection.value;
  const working = status.value.kind === "busy";
  const broken = refused || problems.value.some((p) => p.broken);
  return (
    <div class="card-toolbar actions">
      <span class="card-path">{CONFIG_PATH}</span>
      <button data-action="read" disabled={!c || working} onClick={() => void readConfig()}>
        Read from card
      </button>
      <button data-action="defaults" disabled={working} onClick={loadDefaults}>
        Load defaults
      </button>
      <button class="primary" data-action="write" disabled={!c || working || broken} onClick={() => void writeToCard()}>
        Write to card
      </button>
      {import.meta.env.DEV && (
        <button data-action="save-defaults" title="firmware/src/resources/config.yml" disabled={broken || isDefault.value || !config.value} onClick={() => void saveDefaults()}>
          Save as defaults
        </button>
      )}
      {defaultsSaid.value && (
        <span class="muted" data-testid="defaults-said">
          {defaultsSaid.value}
        </span>
      )}
    </div>
  );
}
