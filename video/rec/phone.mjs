// Ujęcia telefonu (pierwsze ustawienie Wi-Fi): ekran 390×844 nagrywany w osobnym Chrome i wstawiany w rysunek telefonu.
// Strona ustawień to prawdziwa strona radia, ale /api/wifi, /api/scan i zapis sieci obsługuje ten skrypt
// (tryb hotspotu, przykładowe sieci) — nic z tych ujęć nie trafia do radia.
//   node video/rec/phone.mjs [id ...]
import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { launch, sleep, WORK, ffmpeg } from "./cdp.mjs";
import { makeMask } from "./mask.mjs";

const LEAD = 0.4, TAIL = 0.15;
const RADIO = process.env.RADIO || "http://radio";
const CLIPS = path.join(WORK, "clips");
const timings = JSON.parse(fs.readFileSync(path.join(WORK, "narration", "timings.json"), "utf8"));
const len = id => timings[id] + LEAD + TAIL;
const W = 390, H = 844, SCALE = 2;

const AP_WIFI = {
  ap: true, name: "radio", connected: "", saved: [], max: 8, scanned: true, choice: "", connectMs: 0, rssiAvg: 0,
  failed: "", hotspot: "Radio-3F2A", reason: "none", static: false, ip: "192.168.4.1", mask: "255.255.255.0", gw: "192.168.4.1", dns: "192.168.4.1",
};
const SCAN = [
  { ssid: "Home-WiFi", rssi: -48, lock: true }, { ssid: "Neighbour-5G", rssi: -71, lock: true },
  { ssid: "Office-Guest", rssi: -79, lock: true }, { ssid: "Cafe-Free", rssi: -84, lock: false },
];

// Pasek adresu przeglądarki telefonu i ukryty kursor (dotyk pokazuje tylko kółko).
const PHONE_CSS = `(()=>{const add=()=>{if(location.protocol==='file:'||document.getElementById('__pc'))return;const s=document.createElement('style');s.id='__pc';
  s.textContent='#__cur{display:none!important}#__mbar{position:fixed;left:0;right:0;top:0;height:58px;z-index:2147483640;background:#1d2027;display:flex;align-items:flex-end;padding:0 12px 8px;font:15px Segoe UI,system-ui}#__mbar div{flex:1;height:36px;border-radius:18px;background:#2a2f38;color:#c9d1dc;display:flex;align-items:center;padding:0 14px;gap:8px}body{margin-top:58px!important}';
  document.head.appendChild(s);const b=document.createElement('div');b.id='__mbar';b.innerHTML='<div><span style="color:#8a94a3">ⓘ</span>192.168.4.1</div>';document.documentElement.appendChild(b)};
  if(document.readyState==='loading')addEventListener('DOMContentLoaded',add);else add()})()`;

async function open() {
  const c = await launch({ width: W, height: H, scale: SCALE, port: 9336, mobile: true, profileName: "chrome-phone" });
  const mask = makeMask();
  c.on("Fetch.requestPaused", async p => {
    const u = new URL(p.request.url), json = o => c.send("Fetch.fulfillRequest", {
      requestId: p.requestId, responseCode: 200, responseHeaders: [{ name: "Content-Type", value: "application/json" }],
      body: Buffer.from(JSON.stringify(o)).toString("base64"),
    });
    try {
      if (p.responseStatusCode === undefined) {  // etap żądania
        if (u.pathname === "/api/wifi" && p.request.method === "GET") return await json(AP_WIFI);
        if (u.pathname === "/api/scan") return await json(SCAN);
        if (p.request.method !== "GET") return await json({ ok: true });  // żaden zapis nie idzie do radia
        return await c.send("Fetch.continueRequest", { requestId: p.requestId });
      }
      const body = await c.send("Fetch.getResponseBody", { requestId: p.requestId });
      const text = mask(p.request.url, body.base64Encoded ? Buffer.from(body.body, "base64").toString("utf8") : body.body);
      await c.send("Fetch.fulfillRequest", {
        requestId: p.requestId, responseCode: p.responseStatusCode,
        responseHeaders: (p.responseHeaders || []).filter(h => !/^content-length$/i.test(h.name)), body: Buffer.from(text).toString("base64"),
      });
    } catch { try { await c.send("Fetch.continueRequest", { requestId: p.requestId }); } catch { } }
  });
  await c.send("Fetch.enable", { patterns: [{ urlPattern: "*/api/*", requestStage: "Request" }, { urlPattern: "*/api/*", requestStage: "Response" }] });
  return c;
}

// Rysunek telefonu z przezroczystym ekranem (Pillow), raz.
const SCR = { w: 436, h: 944 }, FR = path.join(WORK, "phone-frame.png");
const POS = { x: Math.round((1920 - SCR.w) / 2), y: Math.round((1080 - SCR.h) / 2) };
function frame() {
  if (fs.existsSync(FR)) return;
  const py = `
from PIL import Image, ImageDraw, ImageFilter
W,H=1920,1080; sx,sy,sw,sh=${POS.x},${POS.y},${SCR.w},${SCR.h}
bg=Image.new('RGB',(W,H),(16,18,22)); g=Image.new('L',(W,H),0); ImageDraw.Draw(g).ellipse((W/2-700,H/2-520,W/2+700,H/2+520),fill=60)
g=g.filter(ImageFilter.GaussianBlur(160)); bg=Image.composite(Image.new('RGB',(W,H),(38,52,78)),bg,g)
im=bg.convert('RGBA'); d=ImageDraw.Draw(im); b=18
sh_=Image.new('L',(W,H),0); ImageDraw.Draw(sh_).rounded_rectangle((sx-b+14,sy-b+24,sx+sw+b+14,sy+sh+b+24),radius=70,fill=140)
im=Image.composite(Image.new('RGBA',(W,H),(0,0,0,255)),im,sh_.filter(ImageFilter.GaussianBlur(30))); d=ImageDraw.Draw(im)
d.rounded_rectangle((sx-b,sy-b,sx+sw+b,sy+sh+b),radius=70,fill=(28,31,37),outline=(70,76,88),width=3)
d.rounded_rectangle((sx+sw+b-2,sy+190,sx+sw+b+5,sy+290),radius=3,fill=(60,65,75))
m=Image.new('L',(W,H),0); ImageDraw.Draw(m).rounded_rectangle((sx,sy,sx+sw,sy+sh),radius=54,fill=255)
im.putalpha(Image.eval(m,lambda v:255-v))
d=ImageDraw.Draw(im); d.ellipse((sx+sw/2-9,sy+12,sx+sw/2+9,sy+30),fill=(8,9,11,255))
im.save(r'${FR}')`;
  execFileSync("python", ["-c", py]);
}

// Nagranie ekranu → klip 1920×1080 z telefonem.
async function finish(c, id) {
  const raw = path.join(CLIPS, id + ".screen.mp4");
  const d = await c.stopRec(raw, len(id), "fps=30,format=yuv420p");
  frame();
  ffmpeg(["-i", raw, "-loop", "1", "-i", FR, "-filter_complex",
    `color=c=0x101216:s=1920x1080:r=30[bg];[0:v]scale=${SCR.w}:${SCR.h}[s];[bg][s]overlay=${POS.x}:${POS.y}:shortest=1[a];[a][1:v]overlay=0:0:shortest=1,format=yuv420p`,
    "-t", d.toFixed(3), "-c:v", "libx264", "-crf", "18", "-preset", "medium", path.join(CLIPS, id + ".mp4")]);
  fs.rmSync(raw, { force: true });
  return d;
}

// Dotknięcie: kółko w miejscu palca i kliknięcie, bez przesuwania kursora.
const tap = async (c, sel, pause = 400) => {
  const p = await c.eval(`(()=>{const e=document.querySelector(${JSON.stringify(sel)});const q=e.getBoundingClientRect();const x=q.left+Math.min(q.width/2,120),y=q.top+q.height/2;
    const d=document.createElement('div');d.style.cssText='position:fixed;left:'+(x-24)+'px;top:'+(y-24)+'px;width:48px;height:48px;border-radius:50%;background:rgba(255,255,255,.35);z-index:2147483646;pointer-events:none;transition:transform .45s,opacity .45s';
    document.documentElement.appendChild(d);requestAnimationFrame(()=>{d.style.transform='scale(1.6)';d.style.opacity='0'});setTimeout(()=>d.remove(),600);return {x,y}})()`);
  for (const type of ["mousePressed", "mouseReleased"]) await c.send("Input.dispatchMouseEvent", { type, x: p.x, y: p.y, button: "left", clickCount: 1 });
  await sleep(pause);
};
const WIFI_PAGE = "file:///" + path.resolve(import.meta.dirname, "phone-wifi.html").replace(/\\/g, "/");

const SCENES = {
  "setup-phone-join": async c => {
    await c.goto(WIFI_PAGE);
    await c.startRec(); await sleep(LEAD * 1000 + 1200);
    await c.eval("tap('Radio-3F2A')"); await tap(c, '[data-n="Radio-3F2A"]', 300); await c.eval("join('Radio-3F2A')");
    await sleep(2200); await c.eval("notify()");
    return finish(c, "setup-phone-join");
  },
  "setup-page": async c => {
    await c.goto(WIFI_PAGE); await c.eval("join('Radio-3F2A');notify()"); await sleep(1500);
    await c.startRec(); await sleep(LEAD * 1000 + 500);
    await c.eval("tapNotif()"); await tap(c, "#notif", 300);
    await c.goto(`${RADIO}/#wifi`); await c.eval(PHONE_CSS); await sleep(1500);
    return finish(c, "setup-page");
  },
  "setup-save": async c => {
    await c.goto(`${RADIO}/#wifi`); await sleep(1500);
    // Lista sieci gotowa przed ujęciem (lektor mówi już o wyborze sieci).
    await c.eval(`document.getElementById('scan').click()`); await sleep(1500);
    await c.eval(`(()=>{document.getElementById('scan').scrollIntoView({block:'start'});scrollBy(0,-90)})()`); await sleep(300);
    const T0 = Date.now(), log = m => console.log(`  ${((Date.now() - T0) / 1000).toFixed(1)} ${m}`);
    await c.startRec(); await sleep(LEAD * 1000);
    await tap(c, '#nets li[data-ssid="Home-WiFi"]', 500); log("sieć");
    await tap(c, "#passIn", 250); await c.type("xxxxxxxxxx", 40); log("hasło");
    const save = await c.eval(`(()=>{const b=document.querySelector('#wifiForm button[type=submit],#wifiForm button.primary');b.id=b.id||'__save';return '#'+b.id})()`);
    await sleep(200); await tap(c, save, 1500); log("zapis");
    return finish(c, "setup-save");
  },

};
export const PHONE_IDS = Object.keys(SCENES);

if (process.argv[1].endsWith("phone.mjs")) {
  const want = process.argv.slice(2).length ? process.argv.slice(2) : PHONE_IDS;
  const c = await open();
  await c.send("Page.addScriptToEvaluateOnNewDocument", { source: PHONE_CSS });
  await c.send("Page.addScriptToEvaluateOnNewDocument", { source: `addEventListener('DOMContentLoaded',()=>{const s=document.createElement('style');s.textContent='#__cur{display:none!important}';document.head.appendChild(s)})` });
  try {
    for (const id of want) {
      try { console.log(`${id}: ${(await SCENES[id](c)).toFixed(1)} s (lektor ${timings[id]} s)`); }
      catch (e) { console.log(`${id}: BŁĄD ${e.message}`); try { await c.send("Page.stopScreencast"); } catch { } c.frames = null; }
    }
  } finally { c.close(); }
}
