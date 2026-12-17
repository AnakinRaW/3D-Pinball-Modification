// The flippers' pivots in the drawing, mm, as the trailer's physics.py: FLIPPER. The ball's physics
// turns the bats about them, and a run's ball track shows the bats turned about them.
export const FLIPPER_PIVOTS = { left: [74.77, 363.97], right: [142.305, 363.97] } as const;
// How long a bat takes from rest to its stop and back down, s, and how far it turns up, rad, as the
// trailer's physics.py: FLIPPER.
export const FLIPPER_STROKE = { up: 0.028, down: 0.08, angle: (64 * Math.PI) / 180 } as const;
