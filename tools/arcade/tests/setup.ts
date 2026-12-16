// jsdom draws no canvas: its getContext() returns null and logs a line for every call. The stand-in returns the
// same null without the line. A test that needs a context spies on it with a context of its own.
if (typeof HTMLCanvasElement !== "undefined") {
  HTMLCanvasElement.prototype.getContext = (() => null) as typeof HTMLCanvasElement.prototype.getContext;
}
