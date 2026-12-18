import { render } from "preact";
import { App } from "./app";
import { loadFolderGames } from "./model/folder-games";
import { sources } from "./sources";
import { createState, loadModel } from "./state";
import "./styles.css";
import { startRelay } from "./ui/machine/connection";
import { applyTheme, storedTheme } from "./ui/theme";

applyTheme(storedTheme());
// the dev server's relay of the Teensy's lines, which a built page goes without
startRelay(import.meta.hot);

const model = loadModel(sources);
void loadFolderGames();
render(<App model={model} state={createState(model)} />, document.getElementById("app")!);
