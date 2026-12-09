// Ujęcia „kamery”: animowana płytka (rec/device.html) renderowana klatka po klatce (30 kl./s) do work/clips/<id>.mp4.
// Czasy zdarzeń w sekundach od początku ujęcia; lektor zaczyna się po LEAD.
//   node video/rec/device.mjs [id ...]
import fs from "node:fs";
import path from "node:path";
import { launch, WORK, ffmpeg } from "./cdp.mjs";

const LEAD = 0.4, TAIL = 0.15, FPS = 30;
const CLIPS = path.join(WORK, "clips");
const timings = JSON.parse(fs.readFileSync(path.join(WORK, "narration", "timings.json"), "utf8"));
const len = id => timings[id] + LEAD + TAIL;

// Pomocnicze: zdarzenia w sekundach.
const at = (s, o) => {
  if (o.label && o.label.until !== undefined) o = { ...o, label: { ...o.label, until: Math.round(o.label.until * 1000) } };
  return { t: Math.round(s * 1000), ...o };
};
const vu = { k: "mode", m: "vu" };
const BLUE = 0x0040FF, ORANGE = 0xFF5000;
const playing = (vol = 8, station = 23, extra = {}) => ({ hud: { playing: true, vol, station, ...extra } });
const stopped = (vol = 8, station = 23, extra = {}) => ({ hud: { playing: false, vol, station, ...extra } });
const BTN_ZOOM = { x: 985, y: 330, s: 1.75 };
const zoomIn = (s, ms = 1000) => at(s, { zoom: { to: BTN_ZOOM, ms } });
const zoomOut = s => at(s, { zoom: { from: BTN_ZOOM, to: { x: 720, y: 560, s: 1 }, ms: 900 } });

const SCENES = {
  "intro-hook": () => [at(0, { leds: { k: "mode", m: "rainbow" } }), at(0, playing()), at(5.5, { leds: vu })],
  "intro-plan": () => [at(0, { leds: vu }), at(0, playing(6))],
  "board-tour": () => [
    at(0, { leds: { k: "mode", m: "rainbow" } }),
    at(1.6, { label: { pt: { x: 720, y: 560 }, x: 1150, y: 560, text: "Speaker (underneath)", until: 6 } }),
    at(2.6, { label: { a: 97, r: 392, x: 1150, y: 640, text: "7 colour LEDs", until: 6 } }),
    at(3.6, { label: { a: 145, r: 340, x: 1150, y: 760, text: "Microphones", until: 6 } }),
    at(3.6, { label: { a: 215, r: 340, x: 1150, y: 760, text: "Microphones", until: 6 } }),
  ],
  "board-buttons": () => [
    at(0, { leds: vu }), zoomIn(0.3),
    at(2.6, { label: { key: "K1", text: "K1/+", color: "#8cc4ff", until: 8.5 } }),
    at(3.6, { label: { key: "K2", text: "K2/SET", color: "#8cc4ff", until: 8.5 } }),
    at(4.6, { label: { key: "K3", text: "K3/-", color: "#8cc4ff", until: 8.5 } }),
    at(6.3, { label: { key: "BOOT", text: "BOOT", until: 9.6 } }),
    at(7.1, { label: { key: "RESET", text: "RESET", until: 9.6 } }),
  ],
  "power-on": () => [at(0, { leds: { k: "off" } }), at(0.5, { cable: { plug: true } }), at(1.6, { leds: { k: "boot" } }), at(3.8, { leds: { k: "comet", c: BLUE } })],
  "first-start-hotspot": () => [at(0, { cable: { plug: true } }), at(0, { leds: { k: "comet", c: BLUE } }), at(3.0, { leds: { k: "breathe" } }), at(3.6, { tag: { text: "Hotspot  Radio-3F2A", color: "#8cc4ff" } })],
  "connect-comet": () => [at(0, { cable: { plug: true } }), at(0, { leds: { k: "comet", c: BLUE } }), at(3.2, { leds: vu }), at(3.2, playing())],
  "remembers-last": () => [
    at(0, { cable: { plug: true } }), at(0, { leds: vu }), at(0, playing()),
    at(0.9, { cable: { plug: false } }), at(0.9, { leds: { k: "off" } }), at(0.9, { hud: null }),
    at(2.4, { cable: { plug: true } }), at(3.0, { leds: { k: "boot" } }), at(5.2, { leds: { k: "comet", c: BLUE } }),
    at(6.2, { leds: vu }), at(6.2, playing()),
  ],
  "keys-layout": () => [
    at(0, { leds: vu }), zoomIn(0.2),
    at(2.6, { label: { key: "K2", text: "play / stop", color: "#8cc4ff", until: 8.8 } }),
    at(4.6, { label: { key: "K1", text: "+  volume  ·  hold: station", color: "#8cc4ff", until: 8.8 } }),
    at(5.0, { label: { key: "K3", text: "−  volume  ·  hold: station", color: "#8cc4ff", until: 8.8 } }),
  ],
  "key2-play": () => [
    at(0, { leds: vu }), at(0, playing()),
    at(1.2, { press: { key: "K2" } }), at(1.3, { leds: { k: "off" } }), at(1.3, stopped()),
    at(2.8, { press: { key: "K2" } }), at(2.9, { leds: { k: "comet", c: BLUE } }), at(3.6, { leds: vu }), at(3.6, playing()),
  ],
  "key-volume": () => [
    at(0, { leds: vu }), at(0, playing(8)),
    at(0.9, { press: { key: "K1" } }), at(1.0, playing(9)), at(1.4, { press: { key: "K1" } }), at(1.5, playing(10)),
    at(1.9, { press: { key: "K1" } }), at(2.0, playing(11)),
    at(3.4, { press: { key: "K3" } }), at(3.5, playing(10)), at(3.9, { press: { key: "K3" } }), at(4.0, playing(9)),
    at(4.4, { press: { key: "K3" } }), at(4.5, playing(8)),
  ],
  "key-station": () => [
    at(0, { leds: vu }), at(0, playing(8, 23)),
    at(0.8, { press: { key: "K1", kind: "hold", dur: 1000 } }), at(1.8, { leds: { k: "comet", c: BLUE } }), at(1.8, playing(8, 24)), at(3.2, { leds: vu }),
    at(4.2, { press: { key: "K3", kind: "hold", dur: 1000 } }), at(5.2, { leds: { k: "comet", c: BLUE } }), at(5.2, playing(8, 23)), at(7.2, { leds: vu }),
  ],
  "key2-favourite": () => [
    at(0, { leds: vu }), at(0, playing(8, 23)),
    at(1.0, { press: { key: "K2", kind: "double" } }), at(1.5, { leds: { k: "comet", c: BLUE } }), at(1.5, playing(8, 1, { extra: "★ favourite" })), at(2.8, { leds: vu }),
    at(4.4, { press: { key: "K2", kind: "double" } }), at(4.9, { ind: { n: 1, c: 0xFF0000, ms: 800 } }), at(4.9, playing(8, 1, { extra: "no favourites → one red LED" })),
  ],
  "key2-dark": () => [
    at(0, { leds: vu }), at(0, playing()),
    at(0.6, { press: { key: "K2", kind: "hold", dur: 1000 } }), at(1.6, { leds: { k: "off" } }),
    at(3.4, { press: { key: "K2", kind: "hold", dur: 1000 } }), at(4.4, { leds: vu }),
  ],
  "key-sleep-timer": () => [
    at(0, { leds: vu }), at(0, playing()),
    at(1.0, { press: { key: ["K1", "K3"], text: "press together" } }), at(1.2, { ind: { n: 2, c: 0x8040FF, ms: 2500 } }), at(1.2, playing(8, 23, { sleep: 30 })),
    at(4.2, { press: { key: ["K1", "K3"], text: "press together" } }), at(4.4, { ind: { n: 4, c: 0x8040FF, ms: 2500 } }), at(4.4, playing(8, 23, { sleep: 60 })),
    at(7.4, { press: { key: ["K1", "K3"], text: "press together" } }), at(7.6, { ind: { n: 6, c: 0x8040FF, ms: 2500 } }), at(7.6, playing(8, 23, { sleep: 90 })),
    at(11.0, { press: { key: ["K1", "K3"], text: "press together" } }), at(11.2, { ind: { n: 1, c: 0xFF0000, ms: 1000 } }), at(11.2, playing(8, 23)),
  ],
  "sleep-fade": () => {
    const ev = [at(0, { leds: vu })];
    for (let i = 0; i <= 8; i++) ev.push(at(0.3 + i * 0.35, { hud: { playing: i < 8, vol: 8 - i, station: 23, extra: "Sleep timer: last minute" } }));
    return ev;
  },
  "boot-short": () => [
    at(0, { leds: { k: "mode", m: "breathe", c: 0xFF6A00 } }), at(0, playing()),
    at(0.7, { press: { key: "BOOT" } }), at(0.8, { leds: { k: "mode", m: "rainbow" } }),
    at(1.7, { press: { key: "BOOT" } }), at(1.8, { leds: { k: "mode", m: "comet", c: 0xFF6A00 } }),
    at(2.7, { press: { key: "BOOT" } }), at(2.8, { leds: vu }),
  ],
  "boot-hold": () => [
    at(0, { leds: vu }), at(0, playing()),
    at(0.5, { press: { key: "BOOT", kind: "hold3", dur: 3000 } }), at(3.5, { leds: { k: "boot" } }), at(3.5, { hud: null }), at(5.7, { leds: { k: "breathe" } }),
    at(5.7, { tag: { text: "Wi-Fi setup", color: "#8cc4ff" } }),
    at(5.9, { press: { key: "BOOT", kind: "hold3", dur: 3000 } }), at(8.9, { tag: null }), at(8.9, { leds: { k: "boot" } }),
  ],
  "setup-timeout": () => [at(0, { leds: { k: "breathe" } }), at(0.4, { tag: { text: "Hotspot  ·  no one connects for 5 min", color: "#8cc4ff" } }), at(4.3, { tag: null }), at(4.3, { leds: { k: "comet", c: BLUE } })],
  "reset-button": () => [at(0, { leds: vu }), at(0, playing()), at(0.6, { press: { key: "RESET" } }), at(0.8, { leds: { k: "boot" } }), at(0.8, { hud: null }), at(3.0, { leds: { k: "comet", c: BLUE } }), at(3.8, { leds: vu }), at(3.8, playing())],
  "alarm-silence": () => [
    at(0, { leds: { k: "sunrise", from: 1, to: 1, dur: 1 } }), at(0, stopped(8, 23, { extra: "⏰  Alarm: beeping" })),
    at(1.8, { press: { key: "K2" } }), at(1.9, { leds: { k: "off" } }), at(1.9, stopped(8, 23)),
  ],
  "clap": () => [
    at(0, { leds: { k: "stop" } }), at(0, stopped()),
    at(1.0, { clap: 1 }), at(1.45, { clap: 1 }), at(1.8, { leds: { k: "comet", c: BLUE } }), at(2.7, { leds: vu }), at(2.7, playing()),
    at(5.6, { clap: 1 }), at(6.05, { clap: 1 }), at(6.4, { leds: { k: "stop" } }), at(6.4, stopped()),
  ],
  "lights-intro": () => [at(0, { leds: vu }), at(0, playing()), at(2.6, { leds: { k: "boot" } }), at(2.6, { hud: null }), at(4.8, { leds: { k: "comet", c: BLUE } })],
  "light-orange": () => [at(0, { leds: { k: "comet", c: ORANGE } }), at(0.6, { tag: { text: "Stream trouble", color: "#ffad66" } }), at(0, playing(8, 23, { extra: "Reconnecting…" }))],
  "light-blue-breathing": () => [at(0, { leds: { k: "breathe" } }), at(0.4, { tag: { text: "Wi-Fi setup", color: "#8cc4ff" } })],
  "light-red-pulse": () => [at(0, { leds: { k: "battery" } }), at(0.4, { tag: { text: "Battery below 10%", color: "#ff8080" } })],
  "light-sunrise": () => [at(0, { leds: { k: "sunrise", from: 0, to: 1, dur: len("light-sunrise") * 1000 - 300 } }), at(0.4, { tag: { text: "Alarm sunrise", color: "#ffc27a" } })],
  "light-modes": () => {
    const seq = [["color", "Solid colour", 0xFF6A00], ["breathe", "Breathe", 0x3080FF], ["rainbow", "Rainbow"], ["vu", "VU meter"], ["spectrum", "Spectrum"],
      ["fire", "Fire"], ["aurora", "Aurora"], ["wave", "Wave", 0x00C8A0], ["comet", "Comet", 0xFF3080], ["rainbow", "Show"]];
    const step = (len("light-modes") - 1.2) / seq.length;
    const ev = [at(0, playing())];
    seq.forEach(([m, name, c], i) => { ev.push(at(0.4 + i * step, { leds: { k: "mode", m, c } })); ev.push(at(0.4 + i * step, { tag: { text: name } })); });
    return ev;
  },
  "light-off": () => [at(0, { leds: { k: "off" } }), at(0, playing()), at(0.3, { tag: { text: "Off" } }), at(2.6, { leds: { k: "boot" } }), at(2.6, { tag: { text: "Start-up animation" } }), at(4.8, { leds: { k: "off" } }), at(4.8, { tag: { text: "Off" } })],
  "outro-thanks": () => [at(0, { leds: { k: "mode", m: "rainbow" } }), at(0, playing())],
};
export const DEVICE_IDS = Object.keys(SCENES);

async function render(c, id) {
  const dur = len(id), frames = Math.ceil(dur * FPS);
  const scene = { dur: dur * 1000, fadeIn: 250, fadeOut: id === "outro-thanks" ? 1500 : 250, ev: SCENES[id]().filter(e => e) };
  // hud:null ukrywa stan radia, tag:null zdejmuje podpis
  await c.eval(`setScene(${JSON.stringify(scene)})`);
  const dir = path.join(CLIPS, id + ".frames");
  fs.rmSync(dir, { recursive: true, force: true }); fs.mkdirSync(dir, { recursive: true });
  for (let i = 0; i < frames; i++) {
    const b64 = await c.eval(`frame(${(i * 1000 / FPS).toFixed(1)})`);
    fs.writeFileSync(path.join(dir, `f${String(i).padStart(5, "0")}.jpg`), Buffer.from(b64, "base64"));
  }
  ffmpeg(["-framerate", String(FPS), "-i", path.join(dir, "f%05d.jpg"), "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p", path.join(CLIPS, id + ".mp4")]);
  fs.rmSync(dir, { recursive: true, force: true });
  return dur;
}

if (process.argv[1].endsWith("device.mjs")) {
  const want = process.argv.slice(2).length ? process.argv.slice(2) : DEVICE_IDS;
  const c = await launch({ width: 1920, height: 1080, scale: 1, port: 9334, profileName: "chrome-device" });
  await c.goto("file:///" + path.resolve(import.meta.dirname, "device.html").replace(/\\/g, "/"));
  try {
    for (const id of want) {
      if (!SCENES[id]) { console.log("nie ma ujęcia", id); continue; }
      const d = await render(c, id);
      console.log(`${id}: ${d.toFixed(1)} s`);
    }
  } finally { c.close(); }
}
