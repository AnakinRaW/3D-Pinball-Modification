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

// A field and the text editor answer the keys with the history of what is typed into them.
const answersItself = (target: EventTarget | null) =>
  target instanceof Element && !!target.closest("input, textarea, select, [contenteditable], .cm-editor");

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
    document.addEventListener("keydown", onKey);
    return () => document.removeEventListener("keydown", onKey);
  }, []);
}
