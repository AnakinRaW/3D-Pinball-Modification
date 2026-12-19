// A picture of the screen, of the card or of a game's folder, drawn at twice its size over a checkerboard that shows
// its transparency, with its size and color format.
import { useEffect, useRef } from "preact/hooks";
import { decodeLvglImage, type Picture } from "../../media/lvgl-image";

export function PictureView({ bytes }: { bytes: Uint8Array }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  let picture: Picture | null = null;
  let error = "";
  try {
    picture = decodeLvglImage(bytes);
  } catch (e) {
    error = (e as Error).message;
  }
  useEffect(() => {
    const c = canvas.current;
    if (!c || !picture) return;
    c.width = picture.width;
    c.height = picture.height;
    c.getContext("2d")?.putImageData(new ImageData(picture.rgba, picture.width, picture.height), 0, 0);
  }, [bytes]);
  if (!picture)
    return (
      <p class="file-failed" data-failed>
        {error}
      </p>
    );
  return (
    <div class="file-picture" data-view="picture">
      <canvas ref={canvas} style={{ width: `${picture.width * 2}px`, height: `${picture.height * 2}px` }} />
      <dl class="file-figures">
        <dt>Size</dt>
        <dd data-figure="size">
          {picture.width} × {picture.height}
        </dd>
        <dt>Format</dt>
        <dd data-figure="format">{picture.format}</dd>
      </dl>
    </div>
  );
}
