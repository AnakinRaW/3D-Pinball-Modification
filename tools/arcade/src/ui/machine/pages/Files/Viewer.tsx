// The open file of the card beside the list: its name, how much of it has arrived and how fast,
// and the file itself in the view its kind opens in.
import { formatBytes } from "../../../../link/card-link";
import { MediaView } from "../../../viewer/MediaView";
import { closeFile, opened } from "./opened";
import { PictureView } from "../../../viewer/PictureView";
import { TextView } from "./TextView";

export function Viewer() {
  const file = opened.value;
  if (!file) return null;
  const total = file.buffer?.length ?? file.bytes;
  const streams = file.kind === "audio" || file.kind === "video";
  return (
    <section class="pane file-view" data-pane="file" data-kind={file.kind}>
      <header class="pane-head">
        <h2 class="file-name" data-figure="name">
          {file.name}
        </h2>
        <span class="file-figure" data-figure="received">
          {file.done ? formatBytes(total) : `${formatBytes(file.arrived)} of ${formatBytes(total)}`}
        </span>
        {!file.done && file.rate > 0 && (
          <span class="file-figure" data-figure="rate">
            {formatBytes(file.rate)}/s
          </span>
        )}
        <button class="small" data-action="close" onClick={closeFile}>
          Close
        </button>
      </header>
      {!file.done && <progress class="file-progress" max={total || 1} value={file.arrived} />}
      <div class="file-body">
        {file.error && (
          <p class="file-failed" data-failed>
            {file.error}
          </p>
        )}
        {streams && file.buffer && file.arrived > 0 ? (
          // A sound or a video plays what arrived before a failed get.
          <MediaView file={file} latest={() => opened.peek()} />
        ) : file.error || !file.done ? null : file.kind === "text" && file.buffer ? (
          <TextView path={file.path} name={file.name} bytes={file.buffer} />
        ) : file.kind === "picture" && file.buffer ? (
          <PictureView bytes={file.buffer} />
        ) : (
          <p class="muted pane-empty" data-figure="unread">
            {formatBytes(file.bytes)}
          </p>
        )}
      </div>
    </section>
  );
}
