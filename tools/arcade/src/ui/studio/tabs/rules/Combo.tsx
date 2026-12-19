// A field with a short list of the names it takes below it. Typing narrows the list to the names that
// hold the text, the arrow keys walk it, Enter or a click takes a name, and Escape closes it. A field
// of several names, such as a mode's start_on, separates them with commas and completes the last one.
// The text writes into the file once Enter or leaving the field ends the typing.
import { useEffect, useRef, useState } from "preact/hooks";

// the room the list keeps below the field before it opens above it, px
const BELOW_MIN_PX = 160;
// the list's least width, px
const LIST_MIN_PX = 220;

const tokens = (text: string) => text.split(",").map((t) => t.trim());

// Gets the names a field's list shows: every name before the typing, the names holding the typed
// text after it, the names that start with it first.
export function namesFor(options: string[], typed: string | null): string[] {
  if (!typed) return options;
  const t = typed.toLowerCase();
  const hits = options.filter((o) => o.toLowerCase().includes(t));
  return [...hits.filter((o) => o.toLowerCase().startsWith(t)), ...hits.filter((o) => !o.toLowerCase().startsWith(t))];
}

export function Combo({ value, options, onSet, multi = false, code = false, cls = "rules-in" }: { value: string; options: string[]; onSet: (v: string) => void; multi?: boolean; code?: boolean; cls?: string }) {
  const [text, setText] = useState(value);
  // the text typed since the field took the focus, which narrows the list
  const [typed, setTyped] = useState<string | null>(null);
  const [open, setOpen] = useState(false);
  const [hi, setHi] = useState(-1);
  const [rect, setRect] = useState<DOMRect | null>(null);
  const input = useRef<HTMLInputElement>(null);
  const list = useRef<HTMLDivElement>(null);
  // the field wrote or let go of its text since the last keystroke, so leaving it writes nothing more
  const settled = useRef(false);
  useEffect(() => setText(value), [value]);
  const shown = namesFor(options, typed);
  useEffect(() => {
    list.current?.querySelector(".hi")?.scrollIntoView?.({ block: "nearest" });
  }, [hi]);
  const place = () => setRect(input.current?.getBoundingClientRect() ?? null);
  const commit = (v: string) => {
    settled.current = true;
    setOpen(false);
    setTyped(null);
    setHi(-1);
    if (v !== value) onSet(v);
  };
  const pick = (name: string) => {
    const v = multi ? [...tokens(text).slice(0, -1).filter(Boolean), name].join(", ") : name;
    setText(v);
    commit(v);
  };
  const below = rect ? window.innerHeight - rect.bottom : 0;
  const up = below < BELOW_MIN_PX && rect !== null && rect.top > below;
  return (
    <>
      <input
        ref={input}
        class={`${cls}${code ? " code" : ""}`}
        value={text}
        data-combo
        onFocus={() => {
          settled.current = false;
          place();
          setOpen(true);
        }}
        onInput={(e) => {
          const v = (e.target as HTMLInputElement).value;
          settled.current = false;
          setText(v);
          setTyped(multi ? (tokens(v).at(-1) ?? "") : v.trim());
          setHi(0);
          setOpen(true);
          place();
        }}
        onBlur={() => !settled.current && commit(text)}
        onKeyDown={(e) => {
          if (e.key === "ArrowDown" || e.key === "ArrowUp") {
            e.preventDefault();
            setOpen(true);
            const step = e.key === "ArrowDown" ? 1 : -1;
            setHi((h) => Math.max(0, Math.min(shown.length - 1, h + step)));
          } else if (e.key === "Enter") {
            e.preventDefault();
            if (open && hi >= 0 && shown[hi]) pick(shown[hi]!);
            else commit(text);
            input.current?.blur();
          } else if (e.key === "Escape") {
            settled.current = true;
            setText(value);
            setOpen(false);
            setTyped(null);
            input.current?.blur();
          }
        }}
      />
      {open && rect && shown.length > 0 && (
        <div
          ref={list}
          class="rules-combo"
          data-combo-list
          style={{
            left: `${rect.left}px`,
            width: `${Math.max(rect.width, LIST_MIN_PX)}px`,
            ...(up ? { bottom: `${window.innerHeight - rect.top + 2}px` } : { top: `${rect.bottom + 2}px` }),
          }}
        >
          {shown.map((name, i) => (
            <button
              key={name}
              class={`rules-combo-item${i === hi ? " hi" : ""}${name === text ? " on" : ""}`}
              data-name={name}
              onMouseDown={(e) => e.preventDefault()}
              onMouseEnter={() => setHi(i)}
              onClick={() => pick(name)}
            >
              {name}
            </button>
          ))}
        </div>
      )}
    </>
  );
}
