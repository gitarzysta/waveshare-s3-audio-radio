// Ujęcia panelu WWW: prawdziwa strona radia w osobnym Chrome bez okna, nagrywana do work/clips/<id>.mp4.
// Długość ujęcia = wypowiedź lektora (work/narration/timings.json) + LEAD + TAIL.
// Na stronie: prosty pasek adresu (własny rysunek) i sztuczny kursor; prywatne dane z /api/* podmienione (mask.mjs).
// Radio naprawdę gra i zmienia stację; zapisów (Wi-Fi, budzik, stacje) skrypt nie wysyła, a na końcu przywraca
// stację, głośność i tryb diod sprzed nagrania.
//   node video/rec/panel.mjs [id ...]      bez id = wszystkie ujęcia panelu
import fs from "node:fs";
import path from "node:path";
import { launch, sleep, WORK } from "./cdp.mjs";
import { makeMask } from "./mask.mjs";

export const LEAD = 0.4, TAIL = 0.15;
const RADIO = process.env.RADIO || "http://radio";
const CLIPS = path.join(WORK, "clips");
fs.mkdirSync(CLIPS, { recursive: true });
const timings = JSON.parse(fs.readFileSync(path.join(WORK, "narration", "timings.json"), "utf8"));
export const len = id => timings[id] + LEAD + TAIL;

// Pasek adresu wstrzykiwany do każdej strony (ponad treścią, 44 px). __bar(adres, pisz=true) wpisuje adres literami.
const BAR = `(()=>{const mk=()=>{if(document.getElementById('__bar'))return;
  const b=document.createElement('div');b.id='__bar';
  b.innerHTML='<span class=nav>‹ › ⟳</span><div class=u><span class=i>ⓘ</span><span id=__url></span><span id=__caret>|</span></div>';
  const st=document.createElement('style');st.textContent='#__bar{position:fixed;left:0;right:0;top:0;height:44px;z-index:2147483640;background:#1d2027;border-bottom:1px solid #2c313b;display:flex;align-items:center;gap:14px;padding:0 14px;font:15px Segoe UI,system-ui;color:#c9d1dc}#__bar .nav{letter-spacing:10px;color:#7d8796;font-size:17px}#__bar .u{flex:1;max-width:760px;height:30px;border-radius:15px;background:#2a2f38;display:flex;align-items:center;padding:0 14px;gap:9px}#__bar .i{color:#8a94a3;font-size:13px}#__caret{opacity:0;margin-left:-6px;color:#9cc7ff}#__bar.typing #__caret{animation:__bl 1s steps(1) infinite}@keyframes __bl{50%{opacity:1}}html{scroll-padding-top:60px}body{margin-top:44px!important}';
  document.head.appendChild(st);document.documentElement.appendChild(b);
  document.getElementById('__url').textContent=window.name||'';};
  window.__bar=async(u,typing)=>{mk();const el=document.getElementById('__url'),bar=document.getElementById('__bar');window.name=u;
    if(!typing){el.textContent=u;return}bar.classList.add('typing');el.textContent='';
    for(const ch of u){el.textContent+=ch;await new Promise(r=>setTimeout(r,85))}await new Promise(r=>setTimeout(r,250));bar.classList.remove('typing')};
  if(document.readyState==='loading')addEventListener('DOMContentLoaded',mk);else mk();})()`;

async function open(opts = {}) {
  const c = await launch(opts);
  await c.mask(makeMask());
  await c.send("Page.addScriptToEvaluateOnNewDocument", { source: BAR });
  return c;
}

// Start ujęcia na zakładce: bez przeładowania, gdy strona radia już jest otwarta (przeładowanie w trakcie
// kliknięcia zakładki potrafiło wrócić do #radio).
async function start(c, hash) {
  const cur = await c.eval("location.href").catch(() => "");
  if (cur.startsWith(RADIO) && await c.eval("document.readyState==='complete'")) {
    await c.eval(`location.hash=${JSON.stringify(hash)};scrollTo(0,0)`);
    await sleep(1200);
  } else {
    await c.goto(`${RADIO}/${hash}`);
    await c.eval(`new Promise(r=>{const f=()=>document.readyState==='complete'?r():setTimeout(f,100);f()})`);
    await sleep(1500);
  }
  await c.eval(`__bar('radio.local')`);
}

async function tab(c, name) {
  await c.click(`a[href="#${name}"]`, { pause: 900 });
}

// Stan radia przed nagraniem i powrót do niego na końcu.
async function radioState() { return (await fetch(`${RADIO}/api/status`)).json(); }
async function restore(s) {
  const post = (p) => fetch(`${RADIO}${p}`, { method: "POST" }).catch(() => { });
  await post(`/api/play?i=${s.station}`);  // stacja sprzed nagrania
  await sleep(1500);
  if (!s.playing) await post("/api/stop");
  await post(`/api/volume?v=${s.volume}`);
  await post(`/api/led?mode=${s.led.mode}&color=${encodeURIComponent(s.led.color)}&brightness=${s.led.brightness}`);
}

// ---------- ujęcia ----------
const SCENES = {
  "panel-open": async c => {
    await c.goto("about:blank");
    await c.eval(BAR); await c.eval(`document.body.style.background='#15171c'`);
    await c.startRec();
    await sleep(LEAD * 1000 + 300);
    await c.eval(`__bar('radio.local',true)`);
    await c.goto(`${RADIO}/#radio`);
    await c.eval(`__bar('radio.local')`);
    await sleep(1200); await c.moveTo({ x: 700, y: 470 });
    return c.stopRec(path.join(CLIPS, "panel-open.mp4"), len("panel-open"));
  },
  "panel-address": async c => {
    await start(c, "#radio");
    // Bez prawdziwego przeładowania (strona radia ładuje się ok. 1 s i byłaby pusta): pasek adresu i krótkie przygaszenie.
    const fakeLoad = `document.body.style.transition='opacity .25s';document.body.style.opacity=.35;setTimeout(()=>document.body.style.opacity=1,450)`;
    await c.startRec();
    await sleep(LEAD * 1000 + 600);
    await c.eval(`__bar('radio',true)`); await c.eval(fakeLoad); await sleep(1600);
    await c.eval(`__bar('192.168.1.50',true)`); await c.eval(fakeLoad); await sleep(1000);
    return c.stopRec(path.join(CLIPS, "panel-address.mp4"), len("panel-address"));
  },

  "panel-language": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await c.moveTo("#langSw", 700);
    // Lista natywnego <select> nie trafia do zrzutu ekranu, więc rysuję ją sam pod globusem.
    await c.eval(`(()=>{const sw=document.getElementById('langSw'),q=sw.getBoundingClientRect();const d=document.createElement('div');d.id='__lang';
      d.style.cssText='position:fixed;z-index:2147483600;left:'+(q.right-170)+'px;top:'+(q.bottom+6)+'px;width:170px;background:#20242c;border:1px solid #3a404b;border-radius:10px;padding:6px;font:15px Segoe UI,system-ui;color:#e5e9f0;box-shadow:0 8px 24px rgba(0,0,0,.5)';
      d.innerHTML='<div style="padding:7px 10px;border-radius:6px;background:#2f6fde">✓ English</div><div style="padding:7px 10px">Polski</div>';document.body.appendChild(d)})()`);
    await sleep(2300);
    await c.eval(`document.getElementById('__lang').remove()`);
    return c.stopRec(path.join(CLIPS, "panel-language.mp4"), len("panel-language"));
  },

  "tab-radio": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await c.moveTo("text:Now", 800);
    await c.click("text:Play", { pause: 1200 });
    await c.moveTo("text:⏭", 700);
    await c.moveTo("input[type=range]", 900);
    await c.moveTo("text:Favourites", 900);
    return c.stopRec(path.join(CLIPS, "tab-radio.mp4"), len("tab-radio"));
  },
  "tab-radio-more": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await c.moveTo("text:Sleep timer", 900);
    await c.scrollTo("text:Recently played", "start"); await sleep(700);
    await c.scrollTo("text:Tone", "start"); await c.moveTo("text:Bass", 900);
    await c.scrollTo("text:Clap control", "start"); await c.moveTo("text:Clap control", 900);
    return c.stopRec(path.join(CLIPS, "tab-radio-more.mp4"), len("tab-radio-more"));
  },
  "tab-stations-list": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "stacje");
    await c.scrollBy(260);
    const li = await c.eval(`(()=>{const l=[...document.querySelectorAll('#manage li')].find(l=>/Sunshine Live/.test(l.innerText));if(!l)return null;l.scrollIntoView({block:'center',behavior:'smooth'});return true})()`);
    await sleep(900);
    const pos = await c.eval(`(()=>{const l=[...document.querySelectorAll('#manage li')].find(l=>/Sunshine Live/.test(l.innerText));const q=l.getBoundingClientRect();const s=[...l.querySelectorAll('button')].find(b=>/[★☆]/.test(b.textContent)).getBoundingClientRect();return {name:{x:q.left+140,y:q.top+q.height/2},star:{x:s.left+s.width/2,y:s.top+s.height/2}}})()`);
    await c.click(pos.name, { pause: 1800 });
    await c.moveTo(pos.star, 1400);
    return c.stopRec(path.join(CLIPS, "tab-stations-list.mp4"), len("tab-stations-list"));
  },
  "tab-stations-search": async c => {
    await start(c, "#stacje");
    await c.scrollTo("text:Find a station", "start");
    await c.startRec(); await sleep(LEAD * 1000);
    const input = await c.eval(`(()=>{const h=[...document.querySelectorAll('h2')].find(e=>e.textContent.trim()==='Find a station');const i=h.parentElement.querySelector('input[type=search],input[type=text],input:not([type])');i.id=i.id||'__q';return '#'+i.id})()`);
    await c.click(input, { pause: 200 });
    await c.type("jazz");
    await c.click("text:Search", { pause: 2500 });
    await c.scrollBy(300);
    const btn = await c.eval(`(()=>{const b=[...document.querySelectorAll('button')].filter(b=>b.offsetParent&&b.textContent.trim()==='▶')[0];if(!b)return null;const q=b.getBoundingClientRect();return {x:q.left+q.width/2,y:q.top+q.height/2}})()`);
    if (btn) await c.moveTo(btn, 1300);
    const add = await c.eval(`(()=>{const b=[...document.querySelectorAll('button')].filter(b=>b.offsetParent&&b.textContent.trim()==='Add')[0];if(!b)return null;const q=b.getBoundingClientRect();return {x:q.left+q.width/2,y:q.top+q.height/2}})()`);
    if (add) await c.moveTo(add, 1300);
    return c.stopRec(path.join(CLIPS, "tab-stations-search.mp4"), len("tab-stations-search"));
  },
  "tab-stations-add": async c => {
    await start(c, "#stacje");
    await c.scrollTo("text:Add a station", "start");
    await c.startRec(); await sleep(LEAD * 1000);
    const ids = await c.eval(`(()=>{const h=[...document.querySelectorAll('h2')].find(e=>e.textContent.trim()==='Add a station');const ins=[...h.parentElement.querySelectorAll('input')];ins.forEach((x,i)=>x.id=x.id||'__a'+i);return ins.map(x=>'#'+x.id)})()`);
    if (ids[0]) { await c.click(ids[0], { pause: 200 }); await c.type("My Jazz Station", 55); }
    if (ids[1]) { await c.click(ids[1], { pause: 200 }); await c.type("https://example.com/jazz.mp3", 45); }
    await c.moveTo("text:Add", 1200);
    return c.stopRec(path.join(CLIPS, "tab-stations-add.mp4"), len("tab-stations-add"));
  },
  "tab-alarm": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "budzik");
    await c.moveTo("input[type=time]", 1300);
    await c.moveTo("text:Mo", 1100);
    await c.moveTo("#alStation", 1200);
    return c.stopRec(path.join(CLIPS, "tab-alarm.mp4"), len("tab-alarm"));
  },
  "tab-alarm-beep": async c => {
    await start(c, "#budzik");
    await c.startRec(); await sleep(LEAD * 1000);
    await c.scrollTo("text:How it wakes you", "start");
    await c.moveTo("text:How it wakes you", 2500);
    await c.scrollBy(200);
    return c.stopRec(path.join(CLIPS, "tab-alarm-beep.mp4"), len("tab-alarm-beep"));
  },
  "tab-lights": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "swiatlo");
    const rb = await c.eval(`(()=>{const e=[...document.querySelectorAll('button,label,option')].find(e=>e.offsetParent&&/^Breathe$/.test(e.textContent.trim()));if(!e)return null;const q=e.getBoundingClientRect();return {x:q.left+q.width/2,y:q.top+q.height/2}})()`);
    if (rb) await c.click(rb, { pause: 900 });
    await c.scrollTo("h2:Colour and brightness", "start");
    await c.moveTo("text:Brightness", 1000);
    await c.scrollTo("h2:Special signals", "start");
    await c.moveTo("h2:Special signals", 1200);
    return c.stopRec(path.join(CLIPS, "tab-lights.mp4"), len("tab-lights"));
  },
  "tab-wifi": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "wifi");
    await c.moveTo("text:Connection", 900);
    await c.scrollTo("text:Saved networks", "start"); await sleep(1300);
    await c.scrollTo("text:Connect to a network", "start"); await sleep(1500);
    await c.scrollTo("text:IP address", "start"); await sleep(1300);
    await c.scrollTo("text:Device name", "start"); await c.moveTo("text:Device name", 1000);
    return c.stopRec(path.join(CLIPS, "tab-wifi.mp4"), len("tab-wifi"));
  },
  "tab-status": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "stan");
    await c.scrollTo("h2:Stream", "start"); await sleep(800);
    await c.scrollTo("h2:Wi-Fi", "start"); await sleep(700);
    await c.scrollTo("h2:Sound levels", "start"); await sleep(1300);
    return c.stopRec(path.join(CLIPS, "tab-status.mp4"), len("tab-status"));
  },
  "tab-status-updates": async c => {
    await start(c, "#stan");
    await c.scrollTo("h2:Updates", "start");
    await c.startRec(); await sleep(LEAD * 1000);
    await c.click("text:Check for versions", { pause: 500 });
    await c.moveTo({ x: 1000, y: 520 }, 1500);
    return c.stopRec(path.join(CLIPS, "tab-status-updates.mp4"), len("tab-status-updates"));
  },

  "tab-help": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "pomoc");
    await c.moveTo("text:K1/+", 1000);
    return c.stopRec(path.join(CLIPS, "tab-help.mp4"), len("tab-help"));
  },
  "tab-halloween": async c => {
    await start(c, "#radio");
    await c.startRec(); await sleep(LEAD * 1000);
    await tab(c, "halloween");
    await c.scrollTo("text:Sensitivity", "start"); await sleep(1500);
    await c.scrollTo("text:Eyes", "start"); await c.moveTo("text:Eyes", 1200);
    return c.stopRec(path.join(CLIPS, "tab-halloween.mp4"), len("tab-halloween"));
  },
  "outro-github": async c => {
    // Lista wydań (opisy commitów na stronie głównej repozytorium są po polsku).
    await c.goto("https://github.com/sewep/waveshare-s3-audio-radio/releases"); await c.eval(`__bar('github.com/sewep/waveshare-s3-audio-radio/releases')`); await sleep(2500);
    await c.startRec(); await sleep(LEAD * 1000 + 1000);
    await c.scrollBy(220); await sleep(500);
    const a = await c.eval(`(()=>{const a=[...document.querySelectorAll('a')].find(a=>/radio-full\.bin$/.test(a.getAttribute('href')||'')&&a.offsetParent);if(!a)return null;const q=a.getBoundingClientRect();return {x:q.left+q.width/2,y:q.top+q.height/2}})()`);
    if (a) await c.moveTo(a, 1200);
    return c.stopRec(path.join(CLIPS, "outro-github.mp4"), len("outro-github"));
  },

};
export const PANEL_IDS = Object.keys(SCENES);

if (import.meta.url === `file:///${process.argv[1].replace(/\\/g, "/")}` || process.argv[1].endsWith("panel.mjs")) {
  const want = process.argv.slice(2).length ? process.argv.slice(2) : PANEL_IDS;
  const before = await radioState();
  const c = await open({ width: 1280, height: 720, scale: 1.5 });
  try {
    for (const id of want) {
      if (!SCENES[id]) { console.log("nie ma ujęcia", id); continue; }
      try {
        const d = await SCENES[id](c);
        console.log(`${id}: ${d.toFixed(1)} s (lektor ${timings[id]} s)`);
      } catch (e) {
        console.log(`${id}: BŁĄD ${e.message}`);
        try { await c.send("Page.stopScreencast"); } catch { }
        c.frames = null;
      }
    }
  } finally {
    c.close();
    await restore(before);
  }
}
