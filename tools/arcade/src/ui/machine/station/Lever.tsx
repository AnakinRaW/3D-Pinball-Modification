// The toggle switch drawn in its position, 1 up and 0 down, for the Toggle page and its tile on the
// Devices page.
export function Lever({ position }: { position: number | null }) {
  const up = position === 1;
  return (
    <svg class={`station-lever${position === null ? " off" : ""}`} viewBox="0 0 80 120" data-lever={position ?? "none"}>
      <text class="mark" x="40" y="12">
        1
      </text>
      <rect class="plate" x="20" y="20" width="40" height="80" rx="8" />
      <line class="stick" x1="40" y1="60" x2="40" y2={up ? 28 : 92} />
      <circle class="knob" cx="40" cy={up ? 28 : 92} r="9" />
      <circle class="pivot" cx="40" cy="60" r="6" />
      <text class="mark" x="40" y="116">
        0
      </text>
    </svg>
  );
}
