import { useEffect, useRef } from "preact/hooks";

// preact/compat, which the app loads for the 3D view, turns onChange of a text, number or color field
// into onInput. A field here takes the browser's change event instead, so a value enters the text
// once the field loses the focus or takes Enter, as one step of Undo. The field holds what is typed
// and starts again from the file's value whenever that value changes.
export function useChange<T extends HTMLInputElement>(value: unknown, handler: (el: T) => void) {
  const ref = useRef<T>(null);
  const latest = useRef(handler);
  latest.current = handler;
  useEffect(() => {
    const el = ref.current;
    if (!el) return;
    const on = () => latest.current(el);
    el.addEventListener("change", on);
    return () => el.removeEventListener("change", on);
  }, [value]);
  return ref;
}
