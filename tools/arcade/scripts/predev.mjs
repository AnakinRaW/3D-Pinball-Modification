// Brings the Arcade up to date before npm run dev starts Vite: npm install where node_modules is
// missing or older than package.json and package-lock.json, and npm run wasm where the WebAssembly
// module is missing or was built from other firmware sources. Each test compares a hash of content,
// since a checkout or a merge resets the files' times. Without Emscripten, or where the module's
// build fails, one line says so and Vite starts anyway, so everything but the module still works.
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { builtHash, findEmsdk, inputsHash, out } from "./wasm-inputs.mjs";

const arcade = join(dirname(fileURLToPath(import.meta.url)), "..");
const say = (line) => console.log(`npm run dev: ${line}`);

// Runs npm with arguments in the Arcade's folder. Gets whether it succeeded.
function npm(...args) {
  // npm hands its script the path of its command line program, which node runs on every platform.
  const execPath = process.env.npm_execpath;
  const result = execPath
    ? spawnSync(process.execPath, [execPath, ...args], { cwd: arcade, stdio: "inherit" })
    : spawnSync("npm", args, { cwd: arcade, stdio: "inherit", shell: process.platform === "win32" });
  return result.status === 0;
}

// The dependencies: npm install records the hash of package.json and package-lock.json it installed
// from in node_modules, which a later start compares. npm writes the lock file with LF line ends and
// Git may check it out with CRLF, so the hash takes LF.
const installed = join(arcade, "node_modules", ".arcade-installed");
const text = (file) => (existsSync(join(arcade, file)) ? readFileSync(join(arcade, file), "utf8").replace(/\r\n/g, "\n") : "");
const manifests = () => createHash("sha256").update(text("package.json")).update("\0").update(text("package-lock.json")).digest("hex");
const recorded = existsSync(installed) ? readFileSync(installed, "utf8").trim() : null;
if (recorded !== manifests()) {
  say(recorded === null ? "installing the dependencies" : "package.json or package-lock.json changed, installing the dependencies");
  if (!npm("install")) {
    console.error("npm run dev: npm install failed, see above");
    process.exit(1);
  }
  // npm install may rewrite the lock file, so the hash is taken after it.
  writeFileSync(installed, manifests() + "\n");
}

// The WebAssembly module.
const wasm = join(out, "simulator.wasm");
const inputs = inputsHash();
const reason = !existsSync(wasm)
  ? "the WebAssembly module is missing"
  : inputs === null
    ? null
    : builtHash() !== inputs
      ? "the firmware sources changed since the WebAssembly module was built"
      : null;
if (reason) {
  const emsdk = findEmsdk();
  if (emsdk.missing) {
    say(`${reason}, and it cannot be built: ${emsdk.missing}. Vite starts without a current module.`);
  } else {
    say(`${reason}, building it with npm run wasm, which takes some minutes`);
    if (!npm("run", "wasm")) say("npm run wasm failed, see above. Vite starts without a current module.");
  }
}
