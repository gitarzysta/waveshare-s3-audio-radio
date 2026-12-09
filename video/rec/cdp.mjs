// Nagrywanie strony przez Chrome DevTools Protocol: osobny Chrome bez okna (własny profil w video/work),
// klatki z Page.startScreencast, sztuczny kursor wstrzyknięty w stronę i podmiana prywatnych danych
// w odpowiedziach /api/* (nazwa sieci, adresy IP, MAC), zanim zobaczy je strona. Radio niczego nie traci.
import { spawn, execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

export const WORK = path.resolve(import.meta.dirname, "..", "work");
const CHROME = process.env.CHROME || "C:/Program Files/Google/Chrome/Application/chrome.exe";

export async function launch({ width = 1280, height = 720, scale = 1.5, port = 9333, mobile = false, profileName = "chrome-profile" } = {}) {
  const profile = path.join(WORK, profileName);
  fs.mkdirSync(profile, { recursive: true });
  const proc = spawn(CHROME, [
    "--headless=new", `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, "--lang=en-US",
    "--hide-scrollbars", "--mute-audio", "--no-first-run", "--no-default-browser-check",
    "--disable-features=Translate", `--window-size=${width},${height}`, "about:blank",
  ], { stdio: "ignore" });
  let tabs;
  for (let i = 0; i < 50 && !tabs; i++) {
    await sleep(200);
    try { tabs = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json(); } catch { }
  }
  const page = tabs.find(t => t.type === "page");
  const c = new Client(page.webSocketDebuggerUrl, proc);
  await c.open();
  await c.send("Page.enable");
  await c.send("Runtime.enable");
  await c.metrics({ width, height, scale, mobile });
  return c;
}

export const sleep = ms => new Promise(r => setTimeout(r, ms));

class Client {
  constructor(url, proc) { this.url = url; this.proc = proc; this.id = 0; this.pending = new Map(); this.handlers = new Map(); }
  open() {
    this.ws = new WebSocket(this.url);
    this.ws.onmessage = e => {
      const m = JSON.parse(e.data);
      if (m.id && this.pending.has(m.id)) {
        const { res, rej } = this.pending.get(m.id); this.pending.delete(m.id);
        m.error ? rej(new Error(m.error.message)) : res(m.result);
      } else if (m.method) (this.handlers.get(m.method) || []).forEach(h => h(m.params));
    };
    return new Promise(r => (this.ws.onopen = r));
  }
  send(method, params = {}) {
    const id = ++this.id;
    this.ws.send(JSON.stringify({ id, method, params }));
    return new Promise((res, rej) => this.pending.set(id, { res, rej }));
  }
  on(method, h) { (this.handlers.get(method) || this.handlers.set(method, []).get(method)).push(h); }
  async metrics({ width, height, scale, mobile }) {
    this.size = { width, height, scale };
    await this.send("Emulation.setDeviceMetricsOverride", { width, height, deviceScaleFactor: scale, mobile });
    if (mobile) await this.send("Emulation.setTouchEmulationEnabled", { enabled: false });
  }
  async eval(expr) {
    const r = await this.send("Runtime.evaluate", { expression: expr, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text);
    return r.result.value;
  }
  async goto(url) {
    // Ten sam adres (albo różnica tylko w #) nie przeładowuje strony i nie daje loadEventFired: wtedy reload.
    let resolve;
    const loaded = new Promise(r => (resolve = r));
    this.waitLoad = resolve;
    if (!this.loadHook) { this.loadHook = true; this.on("Page.loadEventFired", () => this.waitLoad && this.waitLoad()); }
    const cur = await this.eval("location.href").catch(() => "");
    if (cur.split("#")[0] === url.split("#")[0] && cur !== "about:blank") {
      if (cur !== url) await this.eval(`history.replaceState(null,'',${JSON.stringify(url)})`);
      await this.send("Page.reload", { ignoreCache: false });
    } else await this.send("Page.navigate", { url });
    await Promise.race([loaded, sleep(10000)]);
    this.waitLoad = null;
  }
  close() { try { this.ws.close(); } catch { } this.proc.kill(); }

  // --- podmiana prywatnych danych w /api/* ---
  async mask(rules) {
    this.on("Fetch.requestPaused", async p => {
      try {
        const body = await this.send("Fetch.getResponseBody", { requestId: p.requestId });
        let text = body.base64Encoded ? Buffer.from(body.body, "base64").toString("utf8") : body.body;
        text = rules(p.request.url, text);
        await this.send("Fetch.fulfillRequest", {
          requestId: p.requestId, responseCode: p.responseStatusCode || 200,
          responseHeaders: (p.responseHeaders || []).filter(h => !/^content-length$/i.test(h.name)),
          body: Buffer.from(text, "utf8").toString("base64"),
        });
      } catch (e) { try { await this.send("Fetch.continueRequest", { requestId: p.requestId }); } catch { } }
    });
    await this.send("Fetch.enable", { patterns: [{ urlPattern: "*/api/*", requestStage: "Response" }] });
  }

  // --- nagrywanie: klatki JPEG ze znacznikiem czasu ---
  async startRec() {
    this.frames = [];
    if (!this.recHandler) {
      this.recHandler = true;
      this.on("Page.screencastFrame", p => {
        if (this.frames) this.frames.push({ t: p.metadata.timestamp, recv: Date.now() / 1000, data: p.data });
        this.send("Page.screencastFrameAck", { sessionId: p.sessionId }).catch(() => { });
      });
    }
    const { width, height, scale } = this.size;
    await this.send("Page.startScreencast", { format: "jpeg", quality: 92, maxWidth: Math.round(width * scale), maxHeight: Math.round(height * scale), everyNthFrame: 1 });
    this.recStart = Date.now() / 1000;
  }
  // Zapisuje klip MP4 (30 kl./s) o długości co najmniej minSeconds.
  async stopRec(out, minSeconds = 0, vf = "fps=30,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:(ow-iw)/2:(oh-ih)/2:color=0x101216,format=yuv420p") {
    const end = Date.now() / 1000;
    await this.send("Page.stopScreencast");
    const frames = this.frames; this.frames = null;
    if (!frames.length) throw new Error("brak klatek");
    const dir = out + ".frames"; fs.rmSync(dir, { recursive: true, force: true }); fs.mkdirSync(dir, { recursive: true });
    // Znaczniki klatek mają własny zegar: przesunięcie względem Date.now() = najmniejsza różnica odbioru i znacznika.
    const off = Math.min(...frames.map(f => f.recv - f.t));
    const t0 = this.recStart - off;
    frames.forEach(f => { if (f.t < t0) f.t = t0; });
    const stop = Math.max(end - off, t0 + minSeconds, frames[frames.length - 1].t + 1 / 30);
    // Klatki wyjściowe równo co 1/30 s: każda to ostatnia przechwycona klatka sprzed tej chwili.
    const n = Math.round((stop - t0) * 30);
    let k = 0, last = -1;
    for (let i = 0; i < n; i++) {
      const t = t0 + i / 30;
      while (k + 1 < frames.length && frames[k + 1].t <= t) k++;
      const name = path.join(dir, `o${String(i).padStart(5, "0")}.jpg`);
      if (k !== last) { fs.writeFileSync(name, Buffer.from(frames[k].data, "base64")); last = k; }
      else fs.copyFileSync(path.join(dir, `o${String(i - 1).padStart(5, "0")}.jpg`), name);
    }
    ffmpeg(["-framerate", "30", "-i", path.join(dir, "o%05d.jpg"), "-vf", vf.replace(/^fps=30,/, ""),
      "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-r", "30", out]);
    fs.rmSync(dir, { recursive: true, force: true });
    return stop - t0;
  }

  // --- sztuczny kursor ---
  async cursor() {
    await this.eval(`(()=>{if(document.getElementById('__cur'))return;
      const c=document.createElement('div');c.id='__cur';
      c.innerHTML='<svg width="26" height="26" viewBox="0 0 26 26"><path d="M3 2 L3 21 L8 16.5 L11.5 24 L15 22.5 L11.6 15 L18 15 Z" fill="#fff" stroke="#111" stroke-width="1.6" stroke-linejoin="round"/></svg>';
      c.style.cssText='position:fixed;left:0;top:0;z-index:2147483647;pointer-events:none;transition:transform .7s cubic-bezier(.45,.05,.25,1);transform:translate(${Math.round(this.size.width * 0.6)}px,${Math.round(this.size.height * 0.7)}px);filter:drop-shadow(0 2px 3px rgba(0,0,0,.35))';
      document.documentElement.appendChild(c);
      const st=document.createElement('style');st.textContent='@keyframes __rip{from{transform:translate(-50%,-50%) scale(.2);opacity:.65}to{transform:translate(-50%,-50%) scale(1);opacity:0}}';document.head.appendChild(st);})()`);
  }
  // Środek elementu (selektor CSS albo tekst przycisku) w układzie strony.
  async center(sel, { scroll = true } = {}) {
    return this.eval(`(()=>{const el=${findExpr(sel)};if(!el)throw new Error('nie ma: '+${JSON.stringify(String(sel))});
      ${scroll ? "const r0=el.getBoundingClientRect();if(r0.top<70||r0.bottom>innerHeight-40)el.scrollIntoView({block:'center',behavior:'smooth'});" : ""}
      return true})()`).then(async () => {
      await sleep(scroll ? 700 : 0);
      return this.eval(`(()=>{const r=(${findExpr(sel)}).getBoundingClientRect();return {x:r.left+r.width/2,y:r.top+r.height/2}})()`);
    });
  }
  async moveTo(sel, ms = 750) {
    const p = typeof sel === "object" ? sel : await this.center(sel);
    await this.cursor();
    await this.eval(`document.getElementById('__cur').style.transform='translate(${p.x - 3}px,${p.y - 2}px)'`);
    await sleep(ms);
    return p;
  }
  async click(sel, { pause = 350 } = {}) {
    const p = await this.moveTo(sel);
    await this.eval(`(()=>{const d=document.createElement('div');d.style.cssText='position:fixed;left:${p.x}px;top:${p.y}px;width:46px;height:46px;border-radius:50%;background:rgba(80,160,255,.55);z-index:2147483646;pointer-events:none;animation:__rip .5s ease-out forwards';document.documentElement.appendChild(d);setTimeout(()=>d.remove(),600)})()`);
    for (const type of ["mousePressed", "mouseReleased"])
      await this.send("Input.dispatchMouseEvent", { type, x: p.x, y: p.y, button: "left", clickCount: 1 });
    await sleep(pause);
  }
  async type(text, delay = 70) {
    for (const ch of text) { await this.send("Input.insertText", { text: ch }); await sleep(delay); }
  }
  async scrollTo(sel, block = "start") {
    await this.eval(`(${findExpr(sel)}).scrollIntoView({block:'${block}',behavior:'smooth'})`);
    await sleep(900);
  }
  async scrollBy(dy) { await this.eval(`scrollBy({top:${dy},behavior:'smooth'})`); await sleep(900); }
}

// Selektor: "css:..." albo zwykły CSS, "text:Napis" = najmniejszy widoczny element z tym tekstem.
function findExpr(sel) {
  sel = String(sel);
  if (sel.startsWith("h2:")) {  // nagłówek karty w widocznej zakładce
    const t = JSON.stringify(sel.slice(3));
    return `([...document.querySelectorAll('h2')].find(e=>e.offsetParent&&e.innerText.trim()===${t}))`;
  }
  if (sel.startsWith("text:")) {
    const t = JSON.stringify(sel.slice(5));
    return `([...document.querySelectorAll('button,a,label,h2,td,th,span,div,option,summary,input')].filter(e=>e.offsetParent&&(e.innerText||e.value||'').trim()===${t}).sort((a,b)=>a.innerText.length-b.innerText.length)[0])`;
  }
  return `document.querySelector(${JSON.stringify(sel)})`;
}

export function ffmpeg(args) {
  execFileSync("ffmpeg", ["-v", "error", "-nostdin", "-y", ...args], { stdio: ["ignore", "inherit", "inherit"] });
}
