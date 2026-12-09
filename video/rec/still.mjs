// Rysunek płytki z opisem przycisków do README (docs/img/board-buttons.jpg), z tej samej animacji co film.
//   node video/rec/still.mjs
import path from "node:path";
import fs from "node:fs";
import { launch, ffmpeg, WORK } from "./cdp.mjs";

const ROOT = path.resolve(import.meta.dirname, "../..");
const OUT = path.join(ROOT, "docs", "img", "board-buttons.jpg");
const lab = (o) => ({ t: 0, label: { x: 1110, ...o } });
const scene = {
  dur: 10000, fadeIn: 0, fadeOut: 0,
  ev: [
    { t: 0, leds: { k: "mode", m: "rainbow" } },
    lab({ pt: { x: 720, y: 182 }, y: 95, text: "USB-C · power" }),
    lab({ key: "RESET", y: 175, text: "RESET · restart (settings are kept)" }),
    lab({ key: "BOOT", y: 255, text: "BOOT · next light mode · hold 3 s: Wi-Fi setup", color: "#cfe3ff" }),
    lab({ key: "K3", y: 335, text: "K3/- · volume down · hold: previous station", color: "#8cc4ff" }),
    lab({ key: "K2", y: 415, text: "K2/SET · play/stop · double: favourite · hold: LEDs off", color: "#8cc4ff" }),
    lab({ key: "K1", y: 495, text: "K1/+ · volume up · hold: next station", color: "#8cc4ff" }),
    lab({ a: 110, r: 392, y: 640, text: "7 RGB LEDs · status and light modes" }),
  ],
};

const c = await launch({ width: 1920, height: 1080, scale: 1, port: 9337, profileName: "chrome-still" });
try {
  await c.goto("file:///" + path.resolve(import.meta.dirname, "device.html").replace(/\\/g, "/"));
  await c.eval(`setScene(${JSON.stringify(scene)})`);
  const tmp = path.join(WORK, "still.jpg");
  fs.writeFileSync(tmp, Buffer.from(await c.eval("frame(2600)"), "base64"));
  // przycięcie do płytki i podpisów, 1600 px szerokości
  ffmpeg(["-i", tmp, "-vf", "crop=1600:1000:320:40,scale=1600:-2", "-q:v", "3", OUT]);
  console.log(OUT, fs.statSync(OUT).size, "B");
} finally { c.close(); }
