// A page or a tab still to be built: its name and what it will show.
export function Placeholder({ title, shows }: { title: string; shows: string }) {
  return (
    <section class="placeholder" data-placeholder>
      <h2>{title}</h2>
      <p class="muted">{shows}</p>
    </section>
  );
}
