// The size of the text in the studio's text editors, which Ctrl and the wheel change over an editor
// in place of the page's zoom. Ctrl+0 there puts it back.
import { signal } from "@preact/signals";
import type { RefObject } from "preact";
import { useEffect } from "preact/hooks";

export const EDITOR_PX = 13; // the size the editors start at, as .config-editor .cm-editor sets it
const MIN_PX = 9;
const MAX_PX = 28;

export const editorPx = signal(EDITOR_PX);

// Gets a text size inside the editors' limits.
export const editorSize = (px: number) => Math.min(MAX_PX, Math.max(MIN_PX, Math.round(px)));

// Changes the text size of an editor with Ctrl and the wheel, and with Ctrl and +, − or 0.
export function useEditorZoom(host: RefObject<HTMLElement>): void {
  useEffect(() => {
    const el = host.current;
    if (!el) return;
    const wheel = (e: WheelEvent) => {
      if (!(e.ctrlKey || e.metaKey) || e.deltaY === 0) return;
      e.preventDefault();
      editorPx.value = editorSize(editorPx.value + (e.deltaY < 0 ? 1 : -1));
    };
    const key = (e: KeyboardEvent) => {
      if (!(e.ctrlKey || e.metaKey) || e.altKey) return;
      const by = e.key === "+" || e.key === "=" ? 1 : e.key === "-" ? -1 : e.key === "0" ? 0 : null;
      if (by === null) return;
      e.preventDefault();
      editorPx.value = by === 0 ? EDITOR_PX : editorSize(editorPx.value + by);
    };
    // the page scrolls with a wheel unless the listener says it may refuse the scroll
    el.addEventListener("wheel", wheel, { passive: false });
    el.addEventListener("keydown", key);
    return () => {
      el.removeEventListener("wheel", wheel);
      el.removeEventListener("keydown", key);
    };
  }, [host]);
}
