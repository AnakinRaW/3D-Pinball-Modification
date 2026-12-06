// The keys that take an edit back and do it again, as editors know them: Ctrl+Z, Ctrl+Y and
// Ctrl+Shift+Z, with Cmd in place of Ctrl on a Mac.
import { useEffect, useRef } from "preact/hooks";

export type UndoKey = "undo" | "redo";

// Gets whether a key press asks for Undo or Redo, null where it asks for neither.
export function undoKeyOf(e: KeyboardEvent): UndoKey | null {
  if (!(e.ctrlKey || e.metaKey) || e.altKey) return null;
  const key = e.key.toLowerCase();
  if (key === "z") return e.shiftKey ? "redo" : "undo";
  if (key === "y" && !e.shiftKey) return "redo";
  return null;
}

// The fields that hold typing their change has not taken yet. A field of a panel takes what is
// typed on its change, which enters the tab's history, so the field's history covers only the
// typing before it.
const typing = new WeakSet<EventTarget>();
const typed = (e: Event) => e.target && typing.add(e.target);
const taken = (e: Event) => e.target && typing.delete(e.target);

// The text editor answers the keys with its history, and a field with the history of what is typed
// into it until its change takes it.
const answersItself = (target: EventTarget | null) =>
  target instanceof Element &&
  (!!target.closest("[contenteditable], .cm-editor") || (!!target.closest("input, textarea, select") && typing.has(target)));

// Takes Undo and Redo from the keys anywhere on the page while the component that calls it shows.
export function useUndoKeys(undo: () => void, redo: () => void): void {
  const latest = useRef({ undo, redo });
  latest.current = { undo, redo };
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      const asked = undoKeyOf(e);
      if (!asked || answersItself(e.target)) return;
      e.preventDefault();
      latest.current[asked]();
    };
    document.addEventListener("input", typed, true);
    document.addEventListener("change", taken, true);
    document.addEventListener("keydown", onKey);
    return () => {
      document.removeEventListener("input", typed, true);
      document.removeEventListener("change", taken, true);
      document.removeEventListener("keydown", onKey);
    };
  }, []);
}
