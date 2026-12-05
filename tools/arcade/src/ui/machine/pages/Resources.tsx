// The files the firmware takes from the card: how each stands there after the firmware's check,
// and the copy of the missing and outdated ones from the repository.
import { useEffect } from "preact/hooks";
import { upload } from "../../../link/card-link";
import { lfsPointer, RESOURCES } from "../../../model/resources";
import { busy, connection, progress, resourceChecks as checked, run, staleResources as stale } from "../connection";

async function check() {
  await run("Checking the card's resources…", async (c) => {
    checked.value = await c.link.check();
    const n = stale().length;
    return n === 0 ? "Every resource is on the card" : `${n} resources missing or outdated`;
  });
}

async function copyStale() {
  const todo = stale();
  await run("Copying resources…", async (c) => {
    for (const s of todo) {
      const r = RESOURCES.find((x) => x.card === s.path);
      if (!r?.url) throw new Error(`${s.path}: the checkout lacks ${r?.source ?? "its source"}`);
      const bytes = new Uint8Array(await (await fetch(r.url)).arrayBuffer());
      if (lfsPointer(bytes)) throw new Error(`${r.source} is an LFS pointer, git lfs pull fetches it`);
      await upload(c.link, s.path, bytes, (done) => progress(`${s.path}: ${Math.round((done * 100) / bytes.length)} %`));
    }
    checked.value = await c.link.check();
    return `${todo.length} resources copied`;
  });
}

export default function Resources() {
  const c = connection.value;
  // the page checks once it opens with the firmware connected
  useEffect(() => {
    if (c && checked.value === null) void check();
  }, [c]);
  const verdicts = new Map((checked.value ?? []).map((v) => [v.path, v.state]));
  const n = stale().length;
  return (
    <section class="machine-page resources" data-pane="resources">
      <div class="card-toolbar actions">
        <button data-action="check" disabled={!c || busy()} onClick={() => void check()}>
          Check
        </button>
        <button class="primary" data-action="copy-stale" disabled={!c || busy() || n === 0} onClick={() => void copyStale()}>
          Copy {n} files
        </button>
      </div>
      <div class="resource-rows">
        {RESOURCES.map((r) => {
          const state = verdicts.get(r.card);
          return (
            <div key={r.card} class="row" data-resource={r.card} data-state={state ?? "unchecked"}>
              <span class="resource-path">{r.card}</span>
              <span class={`resource-state ${state ?? "unchecked"}`}>{state ?? ""}</span>
              <span class="resource-source muted">
                {r.source}
                {r.seed ? " · seed" : ""}
              </span>
            </div>
          );
        })}
      </div>
    </section>
  );
}
