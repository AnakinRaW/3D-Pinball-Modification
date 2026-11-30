// A page of the Machine view that is still to be built: its name and what it will show.
export function Placeholder({ title, shows }: { title: string; shows: string }) {
  return (
    <section class="machine-page placeholder" data-placeholder>
      <h2>{title}</h2>
      <p class="muted">{shows}</p>
    </section>
  );
}
