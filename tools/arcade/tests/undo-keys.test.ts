// The keys that ask the studio's editors for Undo and Redo.
import { describe, expect, it } from "vitest";
import { undoKeyOf } from "../src/ui/studio/undo-keys";

const press = (init: KeyboardEventInit) => undoKeyOf({ ctrlKey: false, metaKey: false, altKey: false, shiftKey: false, ...init } as KeyboardEvent);

describe("the Undo keys", () => {
  it("takes Ctrl or Cmd with Z as Undo, and with Y or Shift and Z as Redo", () => {
    expect(press({ ctrlKey: true, key: "z" })).toBe("undo");
    expect(press({ metaKey: true, key: "z" })).toBe("undo");
    expect(press({ ctrlKey: true, key: "y" })).toBe("redo");
    expect(press({ ctrlKey: true, shiftKey: true, key: "Z" })).toBe("redo");
    expect(press({ metaKey: true, shiftKey: true, key: "z" })).toBe("redo");
  });

  it("leaves every other press alone", () => {
    expect(press({ key: "z" })).toBeNull();
    expect(press({ ctrlKey: true, altKey: true, key: "z" })).toBeNull();
    expect(press({ ctrlKey: true, shiftKey: true, key: "y" })).toBeNull();
    expect(press({ ctrlKey: true, key: "s" })).toBeNull();
  });
});
