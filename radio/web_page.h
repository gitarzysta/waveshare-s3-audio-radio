#pragma once

// Ikona strony: stare radio z anteną w kolorze akcentu panelu. Serwowana jako /favicon.svg
// i /favicon.ico (przeglądarki pytają o ten adres same z siebie).
static const char FAVICON_SVG[] PROGMEM = R"SVG(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="14" fill="#2563eb"/><path d="M22 23 44 11" stroke="#fff" stroke-width="4" stroke-linecap="round"/><rect x="10" y="23" width="44" height="31" rx="7" fill="#fff"/><circle cx="24" cy="38.5" r="8" fill="#2563eb"/><circle cx="24" cy="38.5" r="3" fill="#fff"/><rect x="37" y="31" width="11" height="4" rx="2" fill="#2563eb"/><rect x="37" y="37" width="11" height="4" rx="2" fill="#2563eb"/><rect x="37" y="43" width="11" height="4" rx="2" fill="#2563eb"/></svg>)SVG";

// Strona radia, ta sama w trybie normalnym i w trybie konfiguracji (hotspot). Język wybiera się z listy
// pod globusem w nagłówku; tłumaczenia opisuje początek głównego skryptu. Zakładki: Radio,
// Stacje, Budzik, Światło, Wi-Fi, Stan, Pomoc i Halloween (dynia); aktywna zakładka jest w adresie
// (#radio, #stacje, #budzik, #swiatlo, #wifi, #stan, #pomoc, #halloween). Zakładki Stan i Halloween
// pytają o poziomy mikrofonów co 150 ms, tylko gdy są otwarte. Zakładka Stan pyta o poziomy dźwięku co 150 ms i o resztę co 2 s, tylko
// gdy jest otwarta. Sekcje mają data-tab, a nie id, żeby przeglądarka nie przewijała do nich pod
// przyklejony pasek zakładek. W trybie konfiguracji (/api/wifi zwraca "ap":true) widać tylko Wi-Fi.
//
// Nagłówek to rysunek radia na tle nocnego nieba: wyświetlacz pokazuje numer i nazwę stacji,
// wskazówka skali i gałki idą za stacją i głośnością, a pierścień 7 diod wokół głośnika
// w przybliżeniu naśladuje wybrany efekt diod na płytce.
static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Radio</title>
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<meta name="theme-color" content="#0b1026">
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--muted:#6b7280;--accent:#2563eb;--line:#e5e7eb;--danger:#dc2626;--warn:#b45309}
@media (prefers-color-scheme:dark){:root{--bg:#111318;--card:#1b1e25;--fg:#e8eaf0;--muted:#9aa1ad;--accent:#60a5fa;--line:#2b2f38;--danger:#f87171;--warn:#fbbf24}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.45 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:16px 16px 32px}
nav{position:sticky;top:0;z-index:1;background:var(--bg);display:flex;gap:2px;max-width:560px;margin:0 auto;padding:8px 16px;border-bottom:1px solid var(--line);overflow-x:auto;scrollbar-width:none}
nav a{flex:1 0 auto;text-align:center;padding:8px 6px;border-radius:8px;color:var(--muted);text-decoration:none;font-size:14px;font-weight:600}
nav a.on{background:var(--card);color:var(--accent);box-shadow:0 0 0 1px var(--line)}
section{display:none}section.on{display:block}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:16px}
h2{font-size:17px;margin:0 0 8px}
p{margin:6px 0}
.muted{color:var(--muted);font-size:14px}
.warn{color:var(--warn);font-size:14px}
.now{font-size:20px;font-weight:600;margin:4px 0 2px}
.title{min-height:1.4em}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
button{font:inherit;border:1px solid var(--line);background:var(--card);color:var(--fg);border-radius:8px;padding:8px 12px;cursor:pointer}
button:disabled{opacity:.5;cursor:default}
button.primary{background:var(--accent);border-color:var(--accent);color:#fff}
#joinLink[hidden]{display:none}
section.joined>:not(#wifiDone){display:none!important}
#joinLink{display:block;margin:10px 0 14px;padding:14px 10px;border-radius:12px;background:var(--accent);color:#fff;text-align:center;font-size:1.5em;font-weight:700;text-decoration:none;word-break:break-all}
button.small{padding:4px 8px;font-size:13px}
button.del{color:var(--danger);border-color:transparent;background:none;padding:8px}
input[type=range]{flex:1;min-width:120px}
input[type=text],input[type=url],input[type=password]{font:inherit;width:100%;padding:8px;border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--fg)}
input[type=color]{width:44px;height:36px;padding:0;border:1px solid var(--line);border-radius:8px;background:none}
ul{list-style:none;margin:0;padding:0}
li{display:flex;align-items:center;gap:8px;border-top:1px solid var(--line);padding:4px 0}
li:first-child{border-top:none}
li .name{flex:1;padding:8px 0;cursor:pointer;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
li.on .name{color:var(--accent);font-weight:600}
li .url{flex:1;min-width:0}
li .url small{display:block;color:var(--muted);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#nets li{cursor:pointer}
.badge{font-size:12px;color:var(--muted);border:1px solid var(--line);border-radius:999px;padding:1px 8px;white-space:nowrap}
.badge.on{color:var(--accent);border-color:var(--accent)}
.bars{fill:var(--accent);flex:none;vertical-align:-2px}
.lock{fill:none;stroke:var(--muted);stroke-width:1.6;vertical-align:-1px}
.pw{display:flex;gap:8px}
form{display:grid;gap:8px}
.chips{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0}
.chips button.on{background:var(--accent);border-color:var(--accent);color:#fff}
table{width:100%;border-collapse:collapse;font-size:15px}
th,td{text-align:left;vertical-align:top;padding:8px 6px;border-top:1px solid var(--line)}
th{font-size:13px;color:var(--muted);font-weight:600;border-top:none}
td:first-child{font-weight:600;white-space:nowrap}
ol,ul.dots{margin:6px 0;padding-left:20px}
ul.dots{list-style:disc}ol li,ul.dots li{display:list-item;border:none;padding:2px 0}
code{background:var(--bg);border:1px solid var(--line);border-radius:4px;padding:0 4px;font-size:14px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.grid2 label{font-size:13px;color:var(--muted);display:grid;gap:2px}
.grid2 label input{color:var(--fg)}
fieldset{border:none;margin:0;padding:0;display:grid;gap:4px}
.meter{display:grid;grid-template-columns:6.2em 1fr 5.4em;gap:8px;align-items:center;margin:8px 0;font-size:14px}
.meter .db{text-align:right;color:var(--muted);font-variant-numeric:tabular-nums;font-size:13px}
.bar{position:relative;height:14px;border-radius:7px;background:var(--bg);border:1px solid var(--line);overflow:hidden}
.bar i{position:absolute;inset:0;background:linear-gradient(90deg,#22c55e 0,#22c55e 62%,#eab308 82%,#ef4444 100%);clip-path:inset(0 100% 0 0);transition:clip-path .12s linear}
.bar b{position:absolute;top:0;bottom:0;width:2px;left:0;background:var(--fg);opacity:.7;transition:left .12s linear}
.bar.buf i{background:var(--accent);opacity:.75}
.scale{display:grid;grid-template-columns:6.2em 1fr 5.4em;gap:8px;font-size:11px;color:var(--muted)}
.scale div{display:flex;justify-content:space-between}
li .star{border:none;background:none;padding:8px;font-size:18px;line-height:1;color:var(--muted)}
li .star.on{color:#f59e0b}
.tone{display:grid;grid-template-columns:5.5em 1fr 4em;gap:8px;align-items:center;margin:6px 0}
.tone span:last-child{text-align:right;color:var(--muted);font-variant-numeric:tabular-nums;font-size:14px}
.hist li{display:block;padding:6px 0}
.hist .t{display:flex;gap:8px;align-items:baseline}
.hist .t b{flex:1;font-weight:500;overflow-wrap:anywhere}
.hist .t a{font-size:13px;color:var(--accent);white-space:nowrap}
.hist small{color:var(--muted);font-size:13px}
.clock{font-size:34px;font-weight:700;font-variant-numeric:tabular-nums;line-height:1.1}
.days{display:flex;gap:4px;flex-wrap:wrap;margin:8px 0}
.days button{min-width:42px;padding:6px 4px}
.days button.on{background:var(--accent);border-color:var(--accent);color:#fff}
.field{display:grid;grid-template-columns:9em 1fr;gap:8px;align-items:center;margin:8px 0;font-size:15px}
.field select,input[type=time]{font:inherit;padding:6px 8px;border:1px solid var(--line);border-radius:8px;background:var(--bg);color:var(--fg);min-width:0}
input[type=time]{font-size:22px;font-weight:600}
.bar u{position:absolute;top:0;bottom:0;width:3px;margin-left:-1px;background:var(--danger)}
#apInfo{display:none}
body.ap #apInfo{display:block}
body.ap nav,body.ap .sta{display:none}

/* nagłówek: radio pod nocnym niebem */
.hero{position:relative;background:linear-gradient(180deg,#070b1f 0%,#131c46 62%,#24306b 100%)}
.hero svg{display:block;width:100%;max-width:560px;height:auto;margin:0 auto}
.hero .led{transition:fill .5s;animation-delay:calc(var(--i) * var(--d,.143s) * -1)}
.hero .tw{animation:tw 4s ease-in-out infinite}
@keyframes tw{0%,100%{opacity:.25}50%{opacity:1}}
.hero .wv{opacity:.18}
.hero.air .wv{animation:wv 2.4s ease-out infinite}
.hero.air .wv:nth-of-type(2){animation-delay:.4s}.hero.air .wv:nth-of-type(3){animation-delay:.8s}
@keyframes wv{0%{opacity:0}25%{opacity:.95}100%{opacity:0}}
.hero .note{opacity:0}
.hero.playing .note{animation:note 3.2s ease-out infinite}
.hero.playing .note+.note{animation-delay:1.6s}
@keyframes note{0%{opacity:0;transform:translate(0,6px)}20%{opacity:1}100%{opacity:0;transform:translate(10px,-34px) rotate(12deg)}}
.hero .cone{transform-box:fill-box;transform-origin:center}
.hero.playing .cone{animation:thump .42s ease-in-out infinite alternate}
@keyframes thump{to{transform:scale(1.3)}}
#ringHue.hue{animation:hue 6s linear infinite}
@keyframes hue{to{filter:hue-rotate(360deg)}}
#ring.spin .led{animation:spin 1s linear infinite}
#ring.wave .led{--d:.343s;animation:spin 2.4s ease-in-out infinite}
#ring.bounce .led{animation:spin 1.2s linear infinite alternate}
@keyframes spin{0%{opacity:1}65%,100%{opacity:.08}}
#ring.breathe .led{animation:breathe 3s ease-in-out infinite}
@keyframes breathe{0%,100%{opacity:.12}50%{opacity:1}}
#ring.beat .led{--d:.21s;animation:breathe calc(.45s + var(--r) * .5s) ease-in-out infinite}
#ring.pulse .led{animation:pulse .5s ease-out infinite}
@keyframes pulse{0%{opacity:1}100%{opacity:.1}}
#ring.twinkle .led{animation:twinkle 1.8s ease-out infinite;animation-delay:calc(var(--r) * -1.8s)}
@keyframes twinkle{0%{opacity:1}35%,100%{opacity:.12}}
#ring.flicker .led{animation:flicker calc(.3s + var(--r) * .4s) steps(4) infinite alternate}
@keyframes flicker{0%{opacity:.45}100%{opacity:1}}
#ring.police .led{animation:police .7s steps(1) infinite}
#ring.police .led:nth-child(-n+3){animation-delay:-.35s}
@keyframes police{0%{opacity:1}50%{opacity:.06}}
#ring.aurora .led{--d:.5s;animation:breathe 3.5s ease-in-out infinite}
.hero:not(.playing) #ring:is(.beat,.pulse) .led{animation:none;opacity:.3}
#hName.marq{animation:marq 8s ease-in-out infinite alternate}
@keyframes marq{0%,20%{transform:translateX(0)}80%,100%{transform:translateX(var(--dx))}}
@media (prefers-reduced-motion:reduce){.hero *{animation:none!important}}
/* wybór języka: widać globus i kod języka, a niewidoczny <select> na wierzchu otwiera listę systemową */
#langSw{position:absolute;top:8px;right:max(8px,calc(50% - 272px));display:flex;align-items:center;gap:4px;padding:4px 7px;border-radius:8px;
  background:rgba(0,0,0,.4);color:#e2e8f0;font-size:12px;font-weight:700;letter-spacing:.5px;cursor:pointer}
#langSw:hover,#langSw:focus-within{background:rgba(0,0,0,.6);color:#fff}
#langSw:focus-within{outline:2px solid #93c5fd;outline-offset:1px}
#langSw svg{fill:none;stroke:currentColor;stroke-width:1.5;stroke-linecap:round}
#langSel{position:absolute;inset:0;width:100%;opacity:0;cursor:pointer;font:inherit;font-size:16px}
html.i18n body{visibility:hidden}
</style>
<script>
// Języki strony: kod i nazwa w tym języku (tak są na liście pod globusem). Angielski jest w stronie,
// słownik każdego innego w firmware (radio/i18n_<kod>.h, lista w radio/i18n.h).
const LANGS=[['en','English'],['pl','Polski']],hasLang=c=>LANGS.some(x=>x[0]===c);
// Wybór z listy (localStorage, osobno w każdej przeglądarce), bez wyboru pierwszy język przeglądarki
// z LANGS, inaczej angielski.
const LANG=(()=>{let l='';try{l=localStorage.getItem('lang')||''}catch(e){}
  if(hasLang(l))return l;
  for(const b of navigator.languages||[navigator.language||'']){const c=b.slice(0,2).toLowerCase();if(hasLang(c))return c}
  return'en'})();
document.documentElement.lang=LANG;
// Słownik pobiera się od razu, równolegle z resztą strony; do tego czasu strona jest ukryta
// (najwyżej 3 s, potem zostaje po angielsku).
const DICT=LANG==='en'?null:Promise.race([fetch(`/i18n/${LANG}.json`).then(r=>r.ok?r.json():{}),
  new Promise(f=>setTimeout(()=>f({}),3000))]).catch(()=>({}));
if(DICT)document.documentElement.classList.add('i18n');
</script></head><body>
<header class="hero" id="hero">
<svg id="heroSvg" viewBox="0 0 560 172" role="img" aria-label="Smart speaker radio drawing">
  <defs>
    <linearGradient id="wood" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#c2531a"/><stop offset=".55" stop-color="#93360f"/><stop offset="1" stop-color="#5f2109"/></linearGradient>
    <linearGradient id="brass" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fde68a"/><stop offset="1" stop-color="#a16207"/></linearGradient>
    <radialGradient id="grille"><stop offset="0" stop-color="#2b2420"/><stop offset="1" stop-color="#0c0a09"/></radialGradient>
    <filter id="glow" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="2.6" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>
    <filter id="soft" x="-20%" y="-50%" width="140%" height="200%"><feGaussianBlur stdDeviation="1.1" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>
    <mask id="moonCut"><rect width="560" height="172" fill="#fff"/><circle cx="80" cy="33" r="15" fill="#000"/></mask>
    <clipPath id="dispClip"><rect x="288" y="79" width="104" height="31"/></clipPath>
  </defs>
  <g fill="#fff">
    <circle cx="28" cy="22" r="1.1" class="tw"/><circle cx="118" cy="16" r="1.3" class="tw" style="animation-delay:-1.3s"/>
    <circle cx="40" cy="78" r=".9"/><circle cx="104" cy="66" r="1.2" class="tw" style="animation-delay:-2.1s"/>
    <circle cx="16" cy="128" r="1"/><circle cx="62" cy="112" r="1.4" class="tw" style="animation-delay:-.6s"/>
    <circle cx="186" cy="18" r="1"/><circle cx="246" cy="30" r="1.2" class="tw" style="animation-delay:-3s"/>
    <circle cx="318" cy="14" r="1.1" class="tw" style="animation-delay:-1.8s"/><circle cx="372" cy="34" r=".9"/>
    <circle cx="502" cy="20" r="1.3" class="tw" style="animation-delay:-2.6s"/><circle cx="540" cy="58" r="1"/>
    <circle cx="512" cy="102" r="1.2" class="tw" style="animation-delay:-.9s"/><circle cx="546" cy="140" r=".9"/>
    <circle cx="478" cy="132" r="1.1"/>
  </g>
  <circle cx="70" cy="40" r="16" fill="#fef3c7" mask="url(#moonCut)" filter="url(#soft)"/>
  <ellipse cx="280" cy="165" rx="150" ry="5" fill="#000" opacity=".35"/>

  <!-- fale radiowe z anteny -->
  <g fill="none" stroke="#93c5fd" stroke-width="2.5" stroke-linecap="round">
    <path class="wv" d="M453.7 12.8A12 12 0 0 1 455.2 29.7"/>
    <path class="wv" d="M460.1 5.2A22 22 0 0 1 462.9 36.1"/>
    <path class="wv" d="M466.6 -2.5A32 32 0 0 1 470.5 42.6"/>
  </g>
  <rect x="385" y="49" width="14" height="7" rx="2" fill="#44403c"/>
  <path d="M392 52 446 22" stroke="#a8a29e" stroke-width="3" stroke-linecap="round"/>
  <circle cx="446" cy="22" r="4" fill="#fb7185" filter="url(#glow)"/>

  <!-- obudowa -->
  <rect x="170" y="156" width="26" height="10" rx="3" fill="#3b1606"/>
  <rect x="364" y="156" width="26" height="10" rx="3" fill="#3b1606"/>
  <rect x="140" y="54" width="280" height="106" rx="20" fill="url(#wood)"/>
  <g fill="none" stroke="#fff" stroke-opacity=".07" stroke-width="1.2">
    <path d="M150 60q70-5 130 0t130 0"/><path d="M146 154q80 4 140 0t126 0"/><path d="M144 104q4 20 2 44"/><path d="M416 70q3 30 0 60"/>
  </g>
  <rect x="140.5" y="54.5" width="279" height="105" rx="19.5" fill="none" stroke="#fff" stroke-opacity=".14"/>
  <rect x="152" y="66" width="256" height="84" rx="12" fill="#17110d"/>

  <!-- głośnik z pierścieniem diod -->
  <circle cx="200" cy="108" r="35" fill="none" stroke="#241b16" stroke-width="11"/>
  <circle cx="200" cy="108" r="28" fill="url(#grille)"/>
  <g fill="none" stroke="#3f3631" stroke-width="1.2"><circle cx="200" cy="108" r="22"/><circle cx="200" cy="108" r="16"/><circle cx="200" cy="108" r="10.5"/></g>
  <circle class="cone" cx="200" cy="108" r="6" fill="#4a403a"/>
  <g id="ringHue"><g filter="url(#glow)"><g id="ring">
    <circle class="led" style="--i:0;--r:0" cx="200" cy="73" r="4.2"/>
    <circle class="led" style="--i:1;--r:.57" cx="227.4" cy="86.2" r="4.2"/>
    <circle class="led" style="--i:2;--r:.29" cx="234.1" cy="115.8" r="4.2"/>
    <circle class="led" style="--i:3;--r:.86" cx="215.2" cy="139.5" r="4.2"/>
    <circle class="led" style="--i:4;--r:.14" cx="184.8" cy="139.5" r="4.2"/>
    <circle class="led" style="--i:5;--r:.71" cx="165.9" cy="115.8" r="4.2"/>
    <circle class="led" style="--i:6;--r:.43" cx="172.6" cy="86.2" r="4.2"/>
  </g></g></g>

  <!-- wyświetlacz ze skalą -->
  <rect x="250" y="74" width="146" height="46" rx="6" fill="#03171b" stroke="#0f3d44"/>
  <g fill="#5eead4" font-family="ui-monospace,Menlo,Consolas,monospace" filter="url(#soft)">
    <text id="hNum" x="270" y="103" text-anchor="middle" font-size="22" font-weight="700">--</text>
    <g clip-path="url(#dispClip)"><text id="hName" x="290" y="93" font-size="11">RADIO</text></g>
    <text id="hState" x="290" y="106" font-size="8" fill-opacity=".75"></text>
  </g>
  <path d="M256 117v-4M264 117v-2M272 117v-2M280 117v-2M288 117v-4M296 117v-2M304 117v-2M312 117v-2M320 117v-4M328 117v-2M336 117v-2M344 117v-2M352 117v-4M360 117v-2M368 117v-2M376 117v-2M384 117v-4M390 117v-2" stroke="#2dd4bf" stroke-opacity=".45"/>
  <rect id="needle" x="255" y="110" width="2" height="9" rx="1" fill="#fb7185" filter="url(#soft)"/>

  <!-- gałki i tabliczka -->
  <circle cx="266" cy="135" r="9.5" fill="url(#brass)" stroke="#713f12"/>
  <path id="knobSt" d="M266 135v-7" stroke="#451a03" stroke-width="2" stroke-linecap="round"/>
  <circle cx="380" cy="135" r="9.5" fill="url(#brass)" stroke="#713f12"/>
  <path id="knobVol" d="M380 135v-7" stroke="#451a03" stroke-width="2" stroke-linecap="round"/>
  <text x="323" y="137.6" text-anchor="middle" font-family="system-ui,sans-serif" font-size="7" font-weight="700" letter-spacing="1.1" fill="#e7b35a" data-i="hero.brand">SMART SPEAKER</text>

  <!-- nutki, gdy gra -->
  <g fill="#fcd34d">
    <g class="note"><g transform="translate(176 50)"><ellipse rx="4.2" ry="3.2" transform="rotate(-20)"/><path d="M3.6-1V-17q5 2 6.5 7" fill="none" stroke="#fcd34d" stroke-width="1.6"/></g></g>
    <g class="note"><g transform="translate(226 46)"><ellipse rx="4.2" ry="3.2" transform="rotate(-20)"/><path d="M3.6-1V-17q5 2 6.5 7" fill="none" stroke="#fcd34d" stroke-width="1.6"/></g></g>
  </g>
</svg>
<label id="langSw" title="Language"><svg viewBox="0 0 16 16" width="15" height="15" aria-hidden="true"><circle cx="8" cy="8" r="6.5"/><path d="M1.5 8h13M8 1.5c-3.5 3.6-3.5 9.4 0 13M8 1.5c3.5 3.6 3.5 9.4 0 13"/></svg><span id="langCur">EN</span><svg viewBox="0 0 10 10" width="9" height="9" aria-hidden="true"><path d="M2 3.5 5 6.5 8 3.5"/></svg><select id="langSel" aria-label="Language"></select></label>
</header>
<nav>
  <a href="#radio" data-i="nav.radio">Radio</a><a href="#stacje" data-i="nav.stations">Stations</a><a href="#budzik" data-i="nav.alarm">Alarm</a><a href="#swiatlo" data-i="nav.lights">Lights</a><a href="#wifi">Wi-Fi</a><a href="#stan" data-i="nav.status">Status</a><a href="#pomoc" data-i="nav.help">Help</a><a href="#halloween" title="Halloween">🎃</a>
</nav>
<main>

<section data-tab="radio">
  <div class="card">
    <div class="muted" data-i="radio.now">Now</div>
    <div class="now" id="station">—</div>
    <div class="muted title" id="title"></div>
    <div class="row" style="margin-top:12px">
      <button id="prev" title="Previous station" data-i-title="radio.prev">⏮</button>
      <button id="toggle" class="primary">Play</button>
      <button id="next" title="Next station" data-i-title="radio.next">⏭</button>
    </div>
    <div class="row" style="margin-top:12px">
      <span class="muted" data-i="volume">Volume</span>
      <input type="range" id="vol" min="0" max="21">
      <span id="volv" class="muted" style="width:2ch"></span>
    </div>
    <div id="favBox">
      <div class="muted" style="margin-top:12px" data-i="radio.favs">Favourites</div>
      <div class="chips" id="favs"></div>
    </div>
    <div class="muted" style="margin-top:12px"><span data-i="radio.sleep">Sleep timer</span> <span id="sleepLeft"></span></div>
    <div class="chips" id="sleepChips"></div>
  </div>
  <div class="card">
    <h2 data-i="radio.hist">Recently played</h2>
    <ul class="hist" id="hist"></ul>
    <button class="small" id="histMore" hidden></button>
  </div>
  <div class="card">
    <h2 data-i="tone.h">Tone</h2>
    <div class="tone"><span data-i="tone.bass">Bass</span><input type="range" id="toneB" min="-12" max="12"><span id="toneBv"></span></div>
    <div class="tone"><span data-i="tone.mid">Mid</span><input type="range" id="toneM" min="-12" max="12"><span id="toneMv"></span></div>
    <div class="tone"><span data-i="tone.treble">Treble</span><input type="range" id="toneT" min="-12" max="12"><span id="toneTv"></span></div>
    <div class="chips" id="tonePresets"></div>
    <p class="muted" data-i="tone.info">Bass below about 500 Hz, mid around 1.8 kHz, treble above 6 kHz. Boosting one band lowers the others by the same amount so the sound does not clip, so after a boost you may need more volume.</p>
  </div>
  <div class="card">
    <h2 data-i="clap.h">Clap control</h2>
    <label class="row"><input type="checkbox" id="clapOn"> <span data-i="clap.on">Two claps start and stop the radio</span></label>
    <div class="row" style="margin-top:8px"><span class="muted" data-i="sensitivity">Sensitivity</span><div class="chips" id="clapSens" style="margin:0"></div></div>
    <p class="muted" data-i="clap.info">Clap twice, 0.15 to 0.8 s apart. Music from the speaker raises the threshold, so when it plays loud, clap closer to the radio or louder.</p>
    <p class="muted" id="clapTest"></p>
  </div>
  <div class="card">
    <h2 data-i="nav.stations">Stations</h2>
    <ul id="quick"></ul>
  </div>
</section>

<section data-tab="stacje">
  <div class="card">
    <h2 data-i="st.list">Station list</h2>
    <p class="muted" data-i="st.list.info">A station's number is its place on the list; holding K1 or K3 steps through the stations in this order.</p>
    <ul id="manage"></ul>
  </div>
  <div class="card">
    <h2 data-i="st.ann">Number announcement</h2>
    <label class="row"><input type="checkbox" id="announce"> <span data-i="st.ann.on">Say the station number at start-up and when the station changes</span></label>
    <label class="row"><span data-i="st.ann.lang">Announcement language</span> <select id="annLang"></select></label>
    <div class="row"><button id="annFind" data-i="st.ann.find">Find more languages</button></div>
    <p class="muted" id="annMsg"></p>
    <div class="bar buf" id="annBar" hidden><i></i></div>
    <p class="muted" data-i="st.ann.info">Numbers 1 to 40 are spoken; one language is built into the radio and works without internet, other languages are downloaded from the project's releases on GitHub (the radio goes quiet for a moment). Stations from no. 41 on (the list holds 99) play without an announcement.</p>
  </div>
  <div class="card">
    <form id="find">
      <h2 data-i="st.find">Find a station</h2>
      <input type="text" id="fName" placeholder="Name, e.g. BBC, Jazz, Classic FM" data-i-ph="st.find.ph" maxlength="60" autocapitalize="off" autocorrect="off" spellcheck="false">
      <div class="field" style="margin:0"><span data-i="st.country">Country</span><select id="fCountry"></select></div>
      <div class="field" style="margin:0"><span data-i="st.genre">Genre</span><select id="fTag"></select></div>
      <button class="primary" data-i="search">Search</button>
    </form>
    <p class="muted" id="fInfo"></p>
    <ul id="found"></ul>
    <p class="muted" data-i="st.find.info">Directory <a href="https://www.radio-browser.info/" target="_blank" rel="noopener">radio-browser.info</a>, most listened first. The ▶ button plays the station on this phone or computer, not on the radio; “Add” appends it to the end of the radio's station list.</p>
  </div>
  <div class="card">
    <form id="add">
      <h2 data-i="st.add">Add a station</h2>
      <input type="text" name="name" placeholder="Name, e.g. Jazz FM" data-i-ph="st.add.name" required maxlength="40">
      <input type="url" name="url" placeholder="Stream address, e.g. https://…/stream.mp3" data-i-ph="st.add.url" required>
      <button class="primary" data-i="add">Add</button>
      <p class="muted" data-i="st.add.info">The radio plays MP3, AAC, FLAC, Opus and Vorbis streams over http or https. For stations not in the directory, take the address from the <code>.m3u</code> / <code>.pls</code> playlists on the broadcaster's website.</p>
    </form>
  </div>
  <div class="card">
    <h2 data-i="st.def">Default list</h2>
    <p class="muted" data-i="st.def.info">Restores the station list built into the firmware. Stations you added will be removed.</p>
    <button id="reset" data-i="st.def.btn">Restore default stations</button>
  </div>
</section>

<section data-tab="budzik">
  <div class="card">
    <div class="muted" data-i="al.clock">Radio time</div>
    <div class="clock" id="clock">--:--</div>
    <div class="muted" id="clockDay"></div>
  </div>
  <div class="card">
    <h2 data-i="tz.title">Time zone</h2>
    <div class="field"><span data-i="tz.zone">Zone</span><select id="tzSel"></select></div>
    <div class="row" style="margin-top:12px"><button class="primary" id="tzSave" data-i="save">Save</button><button id="tzHere" data-i="tz.here">Same as this device</button><button id="tzDetect" data-i="tz.detect">Detect from location</button><span class="muted" id="tzSaved"></span></div>
    <p class="muted" id="tzNote"></p>
  </div>
  <div class="card">
    <h2 data-i="nav.alarm">Alarm</h2>
    <label class="row"><input type="checkbox" id="alOn"> <span data-i="enabled">On</span></label>
    <div class="field"><span data-i="al.time">Time</span><input type="time" id="alTime" value="07:00"></div>
    <div class="muted" data-i="al.days">Days (none = once only)</div>
    <div class="days" id="alDays"></div>
    <div class="field"><span data-i="al.station">Station</span><select id="alStation"></select></div>
    <div class="field"><span data-i="volume">Volume</span><div class="row"><input type="range" id="alVol" min="1" max="21"><span id="alVolv" class="muted" style="width:2ch"></span></div></div>
    <div class="field"><span data-i="al.ramp">Fade-in</span><select id="alRamp"></select></div>
    <div class="field"><span data-i="al.sun">LED sunrise</span><select id="alSun"></select></div>
    <div class="row" style="margin-top:12px"><button class="primary" id="alSave" data-i="save">Save</button><button id="alTest" data-i="al.test">Try it now</button><span class="muted" id="alSaved"></span></div>
    <p id="alNext" style="margin-top:12px"></p>
  </div>
  <div class="card">
    <h2 data-i="al.how">How it wakes you</h2>
    <ul class="dots">
      <li data-i="al.how1">Before the alarm the LEDs slowly brighten from deep red to warm white, regardless of the mode and brightness set in the Lights tab.</li>
      <li data-i="al.how2">At the set time the radio starts the station and the volume rises from 1 to the chosen level.</li>
      <li data-i="al.how3">If the station does not start within 30 s (e.g. no internet), the radio beeps.</li>
      <li data-i="al.how4">Any button, any change on this page or a clap ends the fade-in and the sunrise. Key2 or any other button silences the beeping.</li>
      <li data-i="al.how5">An untouched alarm plays for at most an hour (beeping for 10 minutes). If the radio is already playing, the alarm does not change the station.</li>
      <li data-i="al.how6">The radio gets the time from the internet, in the time zone set above (with daylight saving where it applies). After a power cut the alarm works again as soon as the radio connects to Wi-Fi.</li>
    </ul>
  </div>
</section>

<section data-tab="swiatlo">
  <div class="card">
    <h2 data-i="led.mode">Mode</h2>
    <div class="chips" id="modes"></div>
    <p class="muted" id="modeDesc"></p>
    <div class="row" id="autoRow"><span class="muted" data-i="led.auto">Change every</span><input type="range" id="ledAuto" min="5" max="60"><span id="ledAutov"></span></div>
    <label class="row"><input type="checkbox" id="ledDark"> <span data-i="led.dark">Turn the LEDs off while music plays</span></label>
    <p class="muted" data-i="led.dark.info">Station loading, Wi-Fi, battery and stop are still shown. Holding Key2 toggles the same setting.</p>
    <p class="muted" data-i="led.boot">A short press of BOOT on the board switches to the next mode in the list (and cancels the turn-off so you can see the change).</p>
  </div>
  <div class="card">
    <h2 data-i="led.cb">Colour and brightness</h2>
    <div class="row">
      <span class="muted" data-i="colour">Colour</span><input type="color" id="ledColor">
      <span class="muted" data-i="led.bright">Brightness</span><input type="range" id="ledBright" min="5" max="255">
    </div>
    <p class="muted" data-i="led.cb.info">The colour applies to the Solid colour, Breathe, Comet, Wave and Sparkle modes (also within the Show). Brightness applies to all modes.</p>
  </div>
  <div class="card">
    <h2 data-i="led.sig">Special signals</h2>
    <table>
      <tr><th data-i="led.sig.light">Light</th><th data-i="led.sig.mean">Meaning</th></tr>
      <tr><td data-i="led.sig1">Rainbow and R-G-B flashes</td><td data-i="led.sig1d">The radio has just been powered on.</td></tr>
      <tr><td data-i="led.sig2">Blue comet</td><td data-i="led.sig2d">Connecting to Wi-Fi or loading a station (from the number announcement to the first sounds). Then the chosen mode returns.</td></tr>
      <tr><td data-i="led.sig3">Orange comet</td><td data-i="led.sig3d">Stream trouble: loading takes over 8 s, the stream dropped and the radio is reconnecting, or the buffer ran empty and the music stutters.</td></tr>
      <tr><td data-i="led.sig4">Blue breathing</td><td data-i="led.sig4d">Wi-Fi setup mode (hotspot <code class="apName">Radio …</code>).</td></tr>
      <tr><td data-i="led.sig5">Red pulsing</td><td data-i="led.sig5d">Battery below 10% (only when battery measurement is wired up).</td></tr>
    </table>
    <p class="muted" data-i="led.sig.off">In the Off mode these signals are off too, except the power-on animation.</p>
  </div>
</section>

<section data-tab="wifi">
  <div class="card" id="apInfo">
    <h2 data-i="ap.h">Wi-Fi setup</h2>
    <p id="apReason"></p>
    <button id="apCancel" data-i="ap.cancel">Go back without changes</button>
  </div>
  <div class="card sta">
    <h2 data-i="wifi.conn">Connection</h2>
    <table id="wifiNow"></table>
    <p class="warn" id="wifiWarn" hidden></p>
  </div>
  <div class="card sta">
    <h2 data-i="wifi.ip">IP address</h2>
    <fieldset>
      <label class="row"><input type="radio" name="ipmode" value="dhcp"> <span data-i="wifi.dhcp">Automatic (DHCP)</span></label>
      <label class="row"><input type="radio" name="ipmode" value="static"> <span data-i="wifi.static">Static address</span></label>
    </fieldset>
    <div class="grid2" id="ipFields" style="margin:8px 0">
      <label><span data-i="wifi.ip">IP address</span><input type="text" id="ipAddr" inputmode="decimal" placeholder="192.168.1.50"></label>
      <label><span data-i="wifi.mask">Subnet mask</span><input type="text" id="ipMask" inputmode="decimal" placeholder="255.255.255.0"></label>
      <label><span data-i="wifi.gw">Gateway</span><input type="text" id="ipGw" inputmode="decimal" placeholder="192.168.1.1"></label>
      <label>DNS<input type="text" id="ipDns" inputmode="decimal" placeholder="same as gateway" data-i-ph="wifi.dns.ph"></label>
    </div>
    <button class="primary" id="ipSave" data-i="wifi.ipSave">Save and reconnect</button>
    <p class="muted" id="ipNote"></p>
  </div>
  <div class="card">
    <h2 data-i="wifi.saved">Saved networks</h2>
    <ul id="saved"></ul>
    <p class="muted" data-i="wifi.saved.info">The radio remembers up to 8 networks, the most recently used on top. At start-up it connects straight to the last used one. If that one does not answer or has a weak signal, the radio scans for networks in range and picks the one with the best signal; the last used one wins unless another is 8 dB stronger. If the signal stays very weak for a long time while the music stutters, the radio switches by itself to a saved network that is 10 dB stronger. Signal strength comes from the last network scan.</p>
  </div>
  <div class="card">
    <h2 data-i="wifi.join">Connect to a network</h2>
    <div class="row"><button id="scan" data-i="wifi.scan">Scan for networks</button><span class="muted" id="scanMsg"></span></div>
    <ul id="nets" style="margin:8px 0"></ul>
    <form id="wifiForm">
      <input type="text" id="ssidIn" placeholder="Network name (SSID)" data-i-ph="wifi.ssid" maxlength="32" required autocapitalize="off" autocorrect="off" spellcheck="false">
      <div class="pw"><input type="password" id="passIn" placeholder="Password" data-i-ph="wifi.pass" maxlength="64" autocomplete="current-password"><button type="button" id="showPw" data-i="wifi.show">Show</button></div>
      <p class="muted" id="passHint" hidden></p>
      <label class="row"><input type="checkbox" id="hiddenIn"> <span data-i="wifi.hidden">Hidden network (does not broadcast its name)</span></label>
      <button class="primary" data-i="wifi.saveJoin">Save and connect</button>
      <p class="muted" id="joinInfo" data-i="wifi.join.info">The radio will restart and try this network first. If it does not answer, it connects to another saved one. Type a hidden network in by hand and tick the box above: the radio will try it even when it cannot see it.</p>
    </form>
  </div>
  <div class="card">
    <h2 data-i="wifi.name">Device name</h2>
    <div class="row" style="flex-wrap:nowrap">
      <input type="text" id="nameIn" maxlength="31" placeholder="radio" autocapitalize="off" autocorrect="off" spellcheck="false">
      <button class="primary" id="nameSave" data-i="save">Save</button>
    </div>
    <p class="muted" id="nameNote"></p>
  </div>
  <div class="card" id="wifiDone" hidden>
    <h2 id="doneH" data-i="wifi.done">Saved</h2>
    <a id="joinLink" hidden></a>
    <p id="doneMsg"></p>
  </div>
</section>

<section data-tab="stan">
  <div class="card">
    <h2 data-i="ota.h">Updates</h2>
    <p id="otaCur"></p>
    <p id="otaLast" hidden></p>
    <div class="row"><button id="otaCheck" class="primary" data-i="ota.check">Check for versions</button></div>
    <p class="muted" id="otaMsg"></p>
    <div class="bar buf" id="otaBar" hidden><i></i></div>
    <ul id="otaList"></ul>
    <p class="muted" data-i="ota.info">Versions come from the project's releases on GitHub. The list only shows versions that can update themselves, so going back to an older one will not cut the radio off from new releases. The radio goes quiet while checking and installing. After installing it restarts; if the new version does not connect to Wi-Fi within 30 s of running, the radio returns to the previous one at the next start.</p>
  </div>
  <div class="card">
    <h2 data-i="lv.h">Sound levels</h2>
    <div class="meter"><span data-i="lv.out">Speaker</span><div class="bar" id="lvOut"><i></i><b></b></div><span class="db" id="lvOutV">—</span></div>
    <div class="meter"><span data-i="lv.mic1">Mic 1</span><div class="bar" id="lvMic0"><i></i><b></b></div><span class="db" id="lvMic0V">—</span></div>
    <div class="meter"><span data-i="lv.mic2">Mic 2</span><div class="bar" id="lvMic1"><i></i><b></b></div><span class="db" id="lvMic1V">—</span></div>
    <div class="scale"><span></span><div><span>−60</span><span>−40</span><span>−20</span><span>0 dBFS</span></div><span></span></div>
    <p class="muted" data-i="lv.info">The bar is the average level over the last 100 ms, the line is the peak (falls slowly); numbers: average / peak. Speaker is the signal after the volume control, i.e. what the amplifier gets. The mics have 30 dB of gain and also hear the speaker itself.</p>
  </div>
  <div class="card">
    <h2 data-i="stream.h">Stream</h2>
    <table id="dStream"></table>
    <div class="meter" style="margin-top:4px"><span data-i="stream.buf">Buffer</span><div class="bar buf" id="dBuf"><i></i></div><span class="db" id="dBufV">—</span></div>
  </div>
  <div class="card">
    <h2>Wi-Fi</h2>
    <table id="dWifi"></table>
  </div>
  <div class="card">
    <h2 data-i="perf.h">Smoothness</h2>
    <table id="dPerf"></table>
    <p class="muted" data-i="perf.info">The audio task decodes the music and feeds the speaker; its reserve is about 85 ms of sound in the output buffer. A stall longer than 40 ms may be a gap in the sound caused by the processor. “Weak stream” is a gap caused by the network: the input buffer ran empty. Longest times are from the last 5–10 s, counters since the radio started.</p>
  </div>
  <div class="card">
    <h2 data-i="sys.h">System</h2>
    <table id="dSys"></table>
  </div>
</section>

<section data-tab="halloween">
  <div class="card">
    <h2 data-i="hw.h">Halloween scarer</h2>
    <label class="row"><input type="checkbox" id="hwOn"> <span data-i="enabled">On</span></label>
    <p class="now" id="hwState" style="font-size:18px"></p>
    <p class="muted" data-i="hw.info">The radio stops playing and listens. When someone starts talking near the mask, it plays the sound file and the LEDs glow like eyes to the rhythm of the scream. After a scream it rests for a while so it does not scare itself. The scarer stays on after a power cut.</p>
    <div class="row"><button class="primary" id="hwTest" data-i="hw.test">Test the scream</button><span class="muted" id="hwCount"></span></div>
  </div>
  <div class="card">
    <h2 data-i="sensitivity">Sensitivity</h2>
    <div class="meter"><span data-i="hw.mic">Mic</span><div class="bar" id="lvHw"><i></i><b></b><u></u></div><span class="db" id="lvHwV">—</span></div>
    <div class="scale"><span></span><div><span>−80</span><span>−60</span><span>−40</span><span>−20</span><span>0 dBFS</span></div><span></span></div>
    <div class="tone"><span data-i="hw.thr">Threshold</span><input type="range" id="hwThr" min="-80" max="-10"><span id="hwThrv"></span></div>
    <p class="muted" data-i="hw.thr.info">The bar is the live mic, the red line is the threshold. Stand where the guests will be, say something in a normal voice and set the threshold a little below what the bar shows. The voice must last 0.2 s, so a single knock is not enough.</p>
  </div>
  <div class="card">
    <h2 data-i="hw.sound">Sound</h2>
    <p id="hwFile"></p>
    <form id="hwDl"><input type="url" id="hwUrl" placeholder="MP3 file address, e.g. https://…/scream.mp3" data-i-ph="hw.url" required><button class="primary" data-i="hw.dl">Download to the radio</button></form>
    <div class="row" style="margin-top:8px"><input type="file" id="hwUp" accept=".mp3,audio/mpeg" style="flex:1;min-width:0"><button id="hwUpBtn" data-i="hw.up">Upload</button></div>
    <p class="muted" data-i="hw.sound.info">MP3 only, up to 3 MB. The file stays in the radio, so the scream starts instantly and works without internet. Downloading from an https address stops the radio (there is not enough memory for two https connections at once).</p>
    <div class="tone"><span data-i="volume">Volume</span><input type="range" id="hwVol" min="1" max="21"><span id="hwVolv"></span></div>
    <div class="field"><span data-i="hw.cool">Rest after a scream</span><select id="hwCool"></select></div>
  </div>
  <div class="card">
    <h2 data-i="hw.eyes">Eyes</h2>
    <div class="row"><span class="muted" data-i="colour">Colour</span><input type="color" id="hwColor"><label class="row"><input type="checkbox" id="hwGlow"> <span data-i="hw.glow">Glow in silence</span></label></div>
    <label class="row" style="margin-top:8px"><input type="checkbox" id="hwRest"> <span data-i="hw.rest">Pulse while resting after a scream</span></label>
    <p class="muted" data-i="hw.eyes.info">The louder the speaker, the brighter the LEDs, with a slight flicker. Brightness from the Lights tab does not apply. Pulsing after a scream lasts as long as the rest; when it stops, the scarer is listening again.</p>
  </div>
</section>

<section data-tab="pomoc">
  <div class="card">
    <h2 data-i="help.keys">Buttons on the board</h2>
    <table>
      <tr><th data-i="help.key">Button</th><th data-i="help.short">Short press</th><th data-i="help.hold">Hold</th></tr>
      <tr><td>K1/+</td><td data-i="help.k1">Volume up</td><td data-i="help.k1h">Next station</td></tr>
      <tr><td>K2/SET</td><td data-i="help.k2">Play / stop; double press: next favourite station</td><td data-i="help.k2h">Turn LEDs off / on while playing</td></tr>
      <tr><td>K3/-</td><td data-i="help.k3">Volume down</td><td data-i="help.k3h">Previous station</td></tr>
      <tr><td>BOOT</td><td data-i="help.boot">Next LED mode (in the order of the Lights tab)</td><td data-i="help.booth">3 s: Wi-Fi setup mode (saved networks are kept); 3 s again in it: back without changes</td></tr>
      <tr><td>K1 + K3</td><td colspan="2" data-i="help.k13">Pressed together: sleep timer 30 → 60 → 90 min → off. The LEDs show the time (one purple = 15 min); one red = off.</td></tr>
      <tr><td>RESET</td><td colspan="2" data-i="help.reset">Restarts the radio (settings are kept)</td></tr>
    </table>
    <p class="muted" data-i="help.alarm">While the alarm beeps, any button only silences it.</p>
    <p class="muted" data-i="help.layout">Same layout as Bluetooth headphones: the middle button plays/stops, the outer ones change the volume with a short press and the station when held (about 1 s).</p>
  </div>
  <div class="card">
    <h2 data-i="help.use">How to use it</h2>
    <ul class="dots">
      <li data-i="help.use1">Click a station in the list to listen to it. The radio remembers the last station and volume, and starts playing by itself when powered on.</li>
      <li data-i="help.use2">At start-up and on every station change the radio says the station's number (in Polish), so you know where you are when switching with the buttons. You can turn this off in the Stations tab.</li>
      <li data-i="help.use3">This page works on any device in the same network at <code class="helpHost">http://radio.local</code>. If that address does not open, use the IP number from the Status tab or disconnect your VPN.</li>
      <li data-i="help.use4">Find new stations with the search in the Stations tab (radio-browser.info directory, by name, country and genre).</li>
      <li data-i="help.use5">Mark favourites with the star in the Stations tab. They get buttons in the Radio tab, and a double press of Key2 steps through them on the board.</li>
      <li data-i="help.use6">Set the sleep timer in the Radio tab or with K1 + K3. In the last minute the music slowly fades out.</li>
      <li data-i="help.use7">When a stream drops, the radio reconnects by itself after a few seconds.</li>
      <li data-i="help.use8">The pumpkin tab is a Halloween scarer: when it hears a voice, the radio screams from an uploaded file and the LEDs glow like eyes.</li>
      <li data-i="help.use9">Changes made with the buttons show up on this page after a few seconds.</li>
    </ul>
  </div>
  <div class="card">
    <h2 data-i="help.wifi">Changing the Wi-Fi network</h2>
    <p data-i="help.wifi.info">The easiest way is the Wi-Fi tab. When the radio cannot reach any saved network (e.g. in a new place), it opens a hotspot by itself. You can also start it by hand:</p>
    <ol>
      <li data-i="help.wifi1">Hold BOOT for 3 seconds — the radio restarts in setup mode (blue breathing LEDs).</li>
      <li data-i="help.wifi2">Connect your phone to the <code class="apName">Radio …</code> network (no password).</li>
      <li data-i="help.wifi3">Open your browser and type the number from that name: <code class="apAddr">…</code>.</li>
      <li data-i="help.wifi4">Pick a network, enter the password and save. Saved networks, the station list and settings are kept.</li>
    </ol>
    <p class="muted" data-i="help.wifi.back">If nobody is connected to the hotspot for 5 minutes, the radio goes back to the saved networks by itself.</p>
  </div>
</section>

</main>
<script>
// Tłumaczenia: teksty w HTML i skrypcie są po angielsku; inny język to słownik /i18n/<kod>.json
// z firmware'u (radio/i18n_<kod>.h), wczytywany w <head> (DICT). W HTML element z tekstem ma
// data-i="klucz" (treść, wolno w niej HTML), data-i-ph (placeholder) albo data-i-title; w skrypcie
// T(klucz, angielski tekst z {zmienną}, {zmienna}), a komunikat o błędzie failMsg(klucz, tekst, błąd). Komunikaty z firmware'u (błędy API, powód
// wyboru sieci, wynik aktualizacji, przyczyna restartu) są po angielsku; tłumaczy je fw() według
// _fw (dokładne napisy) i _fwRe (wzorce) ze słownika. Sprawdzanie słowników: tools/i18n.py.
let D={};  // słownik wybranego języka; pusty = angielski
const T=(k,en,v)=>{const s=typeof D[k]==='string'?D[k]:en;return v?s.replace(/\{(\w+)\}/g,(m,n)=>n in v?v[n]:m):s};
const fw=s=>{if(!s)return s;const X=D._fw||{};if(typeof X[s]==='string')return X[s];
  (D._fwRe||[]).forEach(([p,r])=>{try{s=s.replace(new RegExp(p),r)}catch(e){}});return s};

(async()=>{
if(DICT){D=await DICT;
  document.querySelectorAll('[data-i]').forEach(e=>{const s=D[e.dataset.i];if(typeof s==='string')e.innerHTML=s});
  document.querySelectorAll('[data-i-ph]').forEach(e=>{const s=D[e.dataset.iPh];if(typeof s==='string')e.placeholder=s});
  document.querySelectorAll('[data-i-title]').forEach(e=>{const s=D[e.dataset.iTitle];if(typeof s==='string')e.title=s});
}
document.documentElement.classList.remove('i18n');
{const s=document.getElementById('langSel');
  LANGS.forEach(([c,n])=>{const o=new Option(n,c,false,c===LANG);o.lang=c;s.add(o)});
  document.getElementById('langCur').textContent=LANG.toUpperCase();
  document.getElementById('langSw').title=T('language','Language');s.setAttribute('aria-label',T('language','Language'));
  s.onchange=()=>{try{localStorage.setItem('lang',s.value)}catch(e){}location.reload()}}
const LOCALE=T('_locale','en-GB');
const num=v=>String(v).replace('.',T('_dec','.'));
const Q=s=>T('_q','“{s}”',{s});

const $=id=>document.getElementById(id);
let st={},stations=[],apMode=false,wifi={saved:[]},openNets=new Set(),histSeq=-1,histAll=false,histList=[],alarmLoaded=false;
const DAYS=T('days','Su,Mo,Tu,We,Th,Fr,Sa').split(','),DAY_ORDER=[1,2,3,4,5,6,0];
const DAY_NAMES=T('dayNames','Sunday,Monday,Tuesday,Wednesday,Thursday,Friday,Saturday').split(',');
const post=(u,d)=>fetch(u,{method:'POST',body:new URLSearchParams(d||{})});
const MODES=[
  ['off',T('mode.off','Off'),T('mode.off.d','All LEDs off.')],
  ['status',T('mode.status','Status'),T('mode.status.d','Dim green while the radio plays; one amber LED when it is stopped.')],
  ['color',T('mode.color','Solid colour'),T('mode.color.d','The whole ring glows in the chosen colour.')],
  ['breathe',T('mode.breathe','Breathe'),T('mode.breathe.d','The chosen colour slowly brightens and dims.')],
  ['rainbow',T('mode.rainbow','Rainbow'),T('mode.rainbow.d','Rainbow colours circle the ring.')],
  ['comet',T('mode.comet','Comet'),T('mode.comet.d','A dot of light with a tail circles in the chosen colour.')],
  ['vu',T('mode.vu','Visualizer'),T('mode.vu.d','LEDs light up to the music, from green to red.')],
  ['pulse',T('mode.pulse','Pulse'),T('mode.pulse.d','The whole ring flashes on every beat, in a different colour each time.')],
  ['disco',T('mode.disco','Disco'),T('mode.disco.d','On every beat the LEDs pick new random colours; brightness follows the loudness.')],
  ['rcomet',T('mode.rcomet','Rainbow comet'),T('mode.rcomet.d','A comet with a long tail that smoothly changes colour.')],
  ['wave',T('mode.wave','Wave'),T('mode.wave.d','A wave of light in the chosen colour circles the ring.')],
  ['sparkle',T('mode.sparkle','Sparkle'),T('mode.sparkle.d','Random LEDs flash in the chosen colour over a dim background.')],
  ['fire',T('mode.fire','Fire'),T('mode.fire.d','Flickering flames, from red to yellow.')],
  ['police',T('mode.police','Police'),T('mode.police.d','Alternating double flashes: red on one side, blue on the other.')],
  ['colororgan',T('mode.colororgan','Colour organ'),T('mode.colororgan.d','Like an old colour organ: red LEDs play the bass, green the mids, blue the highs.')],
  ['spectrum',T('mode.spectrum','Spectrum'),T('mode.spectrum.d','Spectrum analyser: each LED is a different band, from bass (red) to treble (violet).')],
  ['confetti',T('mode.confetti','Confetti'),T('mode.confetti.d','Random LEDs flash in random colours and slowly fade.')],
  ['aurora',T('mode.aurora','Aurora'),T('mode.aurora.d','Flowing greens, blues and violets like the northern lights.')],
  ['bounce',T('mode.bounce','Ball'),T('mode.bounce.d','A ball of light bounces back and forth, changing colour.')],
  ['twins',T('mode.twins','Twin comets'),T('mode.twins.d','Two comets in complementary colours circle in opposite directions.')],
  ['auto',T('mode.auto','Show'),T('mode.auto.d','The effects change by themselves, one after another, with a smooth transition.')]];

// Pierścień na rysunku: [kolory 7 diod, animacja]; „hue” kręci barwami całego pierścienia.
const DIM='#3a2f28',hue=h=>`hsl(${h},100%,55%)`,fill7=c=>Array(7).fill(c);
const LOOKS={
  off:()=>[fill7(DIM),''],
  status:()=>[st.playing?fill7('#1f8f45'):['#ffb000',...fill7(DIM).slice(1)],''],
  color:c=>[fill7(c),''],
  breathe:c=>[fill7(c),'breathe'],
  rainbow:()=>[[0,1,2,3,4,5,6].map(i=>hue(i*51)),'hue'],
  comet:c=>[fill7(c),'spin'],
  vu:()=>[['#22c55e','#22c55e','#84cc16','#eab308','#f59e0b','#f97316','#ef4444'],'beat'],
  pulse:()=>[fill7('#ff3d7f'),'pulse hue'],
  disco:()=>[['#ff0040','#00e0ff','#ffd000','#8000ff','#00ff60','#ff6a00','#ff00c8'],'beat hue'],
  rcomet:()=>[fill7('#ff2020'),'spin hue'],
  wave:c=>[fill7(c),'wave'],
  sparkle:c=>[fill7(c),'twinkle'],
  fire:()=>[['#ff2a00','#ff6a00','#ffa000','#ff4500','#ffb300','#ff3000','#ff8000'],'flicker'],
  police:()=>[['#ff1a1a','#ff1a1a','#ff1a1a','#1a4dff','#1a4dff','#1a4dff','#1a4dff'],'police'],
  colororgan:()=>[['#ff2020','#ff2020','#20ff40','#20ff40','#2050ff','#2050ff','#2050ff'],'beat'],
  spectrum:()=>[[0,40,80,140,200,250,285].map(hue),'beat'],
  confetti:()=>[[0,200,50,300,120,30,260].map(hue),'twinkle hue'],
  aurora:()=>[['#22c55e','#10b981','#06b6d4','#3b82f6','#8b5cf6','#a855f7','#14b8a6'],'aurora'],
  bounce:()=>[fill7('#00d0ff'),'bounce hue'],
  twins:()=>[['#ff3080','#ff3080','#ff3080',DIM,'#30ffd0','#30ffd0','#30ffd0'],'spin']};

function ringLook(){
  if(apMode)return[fill7('#0040ff'),'breathe'];
  if(st.hw&&(st.hw.on||st.hw.state==='scream')){const H=st.hw;
    if(H.state==='scream')return[fill7(H.color),'pulse'];
    if(H.state==='cool'&&H.rest)return[fill7(H.color),'breathe'];
    return[fill7(H.glow?H.color+'40':DIM),''];}
  const E=st.led;if(!E||E.mode==='off')return[fill7(DIM),''];
  if(st.trouble)return[fill7('#ff5000'),'spin'];
  if(st.playing&&st.loading)return[fill7('#0040ff'),'spin'];
  if(st.playing&&E.dark)return[fill7(DIM),''];
  return(LOOKS[E.mode==='auto'?E.now:E.mode]||LOOKS.color)(E.color);
}

let heroName='';
function setHeroName(t){
  if(t===heroName)return;heroName=t;
  const e=$('hName');e.textContent=t;e.classList.remove('marq');
  const over=e.getComputedTextLength()-100;  // przewijanie jak w radiu samochodowym
  if(over>0){e.style.setProperty('--dx',-(over+4)+'px');e.classList.add('marq')}
}

function renderHero(){
  const cur=stations[st.station],n=stations.length,frac=n>1&&!apMode&&st.station>=0?st.station/(n-1):0;
  $('hero').classList.toggle('playing',!apMode&&!!st.playing&&!st.loading);
  $('hero').classList.toggle('air',apMode||!!st.playing);
  $('hNum').textContent=!apMode&&cur?String(st.station+1).padStart(2,'0'):'--';
  setHeroName(apMode?T('hero.setup','SET UP WI-FI'):cur?cur.name+(st.playing&&!st.loading&&st.title?' · '+st.title:''):'RADIO');
  $('hState').textContent=apMode?(wifi.hotspot||'HOTSPOT').toUpperCase():!st.playing?'■ STOP':st.trouble?T('hero.weak','… WEAK STREAM'):
    st.loading?T('hero.conn','CONNECTING…'):T('hero.play','▶ PLAYING · VOL {v}',{v:st.volume});
  $('needle').setAttribute('x',255+frac*134);
  $('knobSt').setAttribute('transform',`rotate(${-135+270*frac} 266 135)`);
  $('knobVol').setAttribute('transform',`rotate(${-135+270*(apMode?0:(st.volume||0)/21)} 380 135)`);
  const[cols,anim]=ringLook();
  document.querySelectorAll('#ring .led').forEach((c,i)=>c.setAttribute('fill',cols[i]));
  $('ring').setAttribute('class',anim.replace('hue','').trim());
  $('ringHue').setAttribute('class',anim.includes('hue')?'hue':'');
  $('ring').style.opacity=st.led&&!apMode?.35+.65*st.led.brightness/255:1;
}

function showTab(){
  let id=apMode?'wifi':(location.hash||'#radio').slice(1);
  if(!document.querySelector(`section[data-tab="${id}"]`))id='radio';
  document.querySelectorAll('section').forEach(s=>s.classList.toggle('on',s.dataset.tab===id));
  document.querySelectorAll('nav a').forEach(a=>a.classList.toggle('on',a.hash==='#'+id));
  window.scrollTo(0,0);
  if(id==='wifi'&&!apMode)wifiInfo();
  if(id==='budzik'){renderAlarm(true);setTimeout(tzInfo)}  // po wczytaniu całego skryptu (let tzZones niżej)
  if(id==='stan')diag();
}
window.onhashchange=showTab;

// Na wąskim ekranie rysunek bez księżyca i części gwiazd, żeby radio było większe.
const narrow=matchMedia('(max-width:480px)');
const fitHero=()=>$('heroSvg').setAttribute('viewBox',narrow.matches?'128 0 352 172':'0 0 560 172');
narrow.onchange=fitHero;fitHero();

async function load(){stations=await (await fetch('/api/stations')).json();render();renderFound()}
async function status(){try{st=await (await fetch('/api/status')).json();render()}catch(e){}}
const play=i=>post('/api/play',{i}).then(status);
const signal=r=>r>-55?4:r>-67?3:r>-75?2:1;
const SIGNAL=['',...T('signal','weak,fair,good,very good').split(',').map(s=>` (${s})`)];
const bars=r=>'<svg class="bars" viewBox="0 0 16 14" width="16" height="14">'+[0,1,2,3].map(i=>`<rect x="${i*4}" y="${9-i*3}" width="3" height="${5+i*3}" rx="1" opacity="${i<signal(r)?1:.25}"/>`).join('')+'</svg>';
const LOCK='<svg class="lock" viewBox="0 0 12 14" width="11" height="13"><rect x="1.5" y="6" width="9" height="7" rx="1.5"/><path d="M3.5 6V4a2.5 2.5 0 0 1 5 0v2"/></svg>';
function tableRows(t,rows){$(t).innerHTML='';rows.forEach(([k,v,html])=>{const tr=document.createElement('tr');const a=document.createElement('td');a.textContent=k;const b=document.createElement('td');b.textContent=v;if(html)b.insertAdjacentHTML('afterbegin',html+' ');tr.append(a,b);$(t).append(tr)})}

function render(){
  const cur=stations[st.station];
  $('station').textContent=cur?`${st.station+1}. ${cur.name}`:'—';
  $('title').textContent=!st.playing?T('radio.stopped','Stopped'):st.loading?T('radio.conn','Connecting…'):(st.title||'');
  $('announce').checked=!!st.announce;
  $('toggle').textContent=st.playing?T('radio.stop','Stop'):T('radio.play','Play');
  if(document.activeElement!==$('vol')){$('vol').value=st.volume;$('volv').textContent=st.volume}

  const q=$('quick');q.innerHTML='';
  const m=$('manage');m.innerHTML='';
  const fv=$('favs');fv.innerHTML='';
  stations.forEach((s,i)=>{
    const li=document.createElement('li');if(st.playing&&i===st.station)li.className='on';
    const n=document.createElement('span');n.className='name';n.textContent=`${i+1}. ${s.name}${s.fav?' ★':''}`;n.onclick=()=>play(i);
    li.append(n);q.append(li);

    const li2=document.createElement('li');
    const star=document.createElement('button');star.className='star'+(s.fav?' on':'');star.textContent=s.fav?'★':'☆';
    star.title=s.fav?T('st.unfav','Remove from favourites'):T('st.fav','Add to favourites');
    star.onclick=()=>post('/api/stations/fav',{i,on:s.fav?0:1}).then(load);
    const u=document.createElement('div');u.className='url';u.textContent=`${i+1}. ${s.name}`;
    const sm=document.createElement('small');sm.textContent=s.url;u.append(sm);
    const d=document.createElement('button');d.className='del';d.textContent='✕';d.title=T('st.del','Delete');
    d.onclick=()=>{if(confirm(T('st.del.q','Delete {name}?',{name:s.name})))post('/api/stations/delete',{i}).then(load).then(status)};
    li2.append(star,u,d);m.append(li2);

    if(s.fav){const b=document.createElement('button');b.textContent=s.name;b.classList.toggle('on',!!st.playing&&i===st.station);b.onclick=()=>play(i);fv.append(b)}
  });
  if(!fv.children.length){const e=document.createElement('span');e.className='muted';e.textContent=T('radio.noFavs','Mark stations with a star in the Stations tab.');fv.append(e)}

  $('sleepLeft').textContent=st.sleep?T('radio.sleepLeft','({min} min left)',{min:Math.ceil(st.sleep/60)}):'';
  document.querySelectorAll('#sleepChips button').forEach(b=>b.classList.toggle('on',+b.dataset.min===0?!st.sleep:false));
  if(st.tone)['toneB','toneM','toneT'].forEach((id,k)=>{if(document.activeElement!==$(id)){$(id).value=st.tone[k];$(id+'v').textContent=db(st.tone[k])}});
  document.querySelectorAll('#tonePresets button').forEach(b=>b.classList.toggle('on',st.tone&&b.dataset.v===st.tone.join(',')));
  if(st.clap){
    $('clapOn').checked=st.clap.on;
    document.querySelectorAll('#clapSens button').forEach(b=>b.classList.toggle('on',+b.dataset.s===st.clap.sens));
    $('clapTest').textContent=!st.clap.on?'':(st.clap.need>-3?T('clap.loud','At this volume the music from the speaker drowns out claps. Turn the radio down or stop it with a button.')+' ':'')+
      (st.clap.count?T('clap.heard','Claps heard: {n}, last one {db} dBFS.',{n:st.clap.count,db:st.clap.db}):T('clap.try','Clap once to check that the radio hears you.'));
  }
  if(st.hist!==undefined&&st.hist!==histSeq){histSeq=st.hist;loadHistory()}
  renderAlarm(false);
  renderHw();

  if(st.led){
    const md=MODES.find(x=>x[0]===st.led.mode);
    document.querySelectorAll('#modes button').forEach(b=>b.classList.toggle('on',b.dataset.m===st.led.mode));
    const now=MODES.find(x=>x[0]===st.led.now);
    $('modeDesc').textContent=(md?md[2]:'')+(st.led.mode==='auto'&&now?' '+T('led.now','Now: {mode}.',{mode:now[1]}):'');
    $('autoRow').style.display=st.led.mode==='auto'?'':'none';
    if(document.activeElement!==$('ledAuto')){$('ledAuto').value=st.led.auto;$('ledAutov').textContent=st.led.auto+' s'}
    if(document.activeElement!==$('ledColor'))$('ledColor').value=st.led.color;
    if(document.activeElement!==$('ledBright'))$('ledBright').value=st.led.brightness;
    $('ledDark').checked=!!st.led.dark;
  }

  const rssi=st.rssi!==undefined?`${st.rssi} dBm`+SIGNAL[signal(st.rssi)]:'—';
  tableRows('wifiNow',[[T('wifi.net','Network'),st.ssid||'—'],[T('wifi.signal','Signal'),rssi,st.rssi!==undefined?bars(st.rssi):''],
    ...(wifi.choice?[[T('wifi.why','Why this one'),fw(wifi.choice)]]:[]),
    ['IP',st.ip||'—'],[T('address','Address'),st.host?`http://${st.host}`:'—']]);
  renderHero();
}

const db=v=>(v>0?'+':v<0?'−':'')+Math.abs(v)+' dB';

// ---------- ostatnio grane ----------

async function loadHistory(){try{histList=await (await fetch('/api/history',{cache:'no-store'})).json();renderHistory()}catch(e){}}
function renderHistory(){
  const ul=$('hist');ul.innerHTML='';
  if(!histList.length){const e=document.createElement('li');e.className='muted';e.textContent=T('radio.noHist','Titles appear here when the station sends them. Some stations do not.');ul.append(e)}
  (histAll?histList:histList.slice(0,5)).forEach(h=>{
    const li=document.createElement('li');
    const t=document.createElement('div');t.className='t';
    const b=document.createElement('b');b.textContent=h.title;
    const a=document.createElement('a');a.textContent=T('search','Search');a.target='_blank';a.rel='noopener';
    a.href='https://www.youtube.com/results?search_query='+encodeURIComponent(h.title);
    t.append(b,a);
    const sm=document.createElement('small');sm.textContent=(h.at?h.at+' · ':'')+h.station;
    li.append(t,sm);ul.append(li);
  });
  $('histMore').hidden=histList.length<=5;
  $('histMore').textContent=histAll?T('radio.less','Show less'):T('radio.all','Show all ({n})',{n:histList.length});
}
$('histMore').onclick=()=>{histAll=!histAll;renderHistory()};

// ---------- budzik ----------

const pad=n=>String(n).padStart(2,'0');
const durText=s=>{const h=Math.floor(s/3600),m=Math.ceil(s%3600/60);return h?`${h} h ${m} min`:`${m} min`};
let alDaysSel=0;
DAY_ORDER.forEach(d=>{const b=document.createElement('button');b.dataset.d=d;b.textContent=DAYS[d];
  b.onclick=()=>{alDaysSel^=1<<d;b.classList.toggle('on',!!(alDaysSel&1<<d));alarmDirty()};$('alDays').append(b)});
[0,1,2,5,10,15,20,30].forEach(v=>$('alRamp').add(new Option(v?`${v} min`:T('al.rampNone','full volume at once'),v)));
[0,5,10,15,20,30].forEach(v=>$('alSun').add(new Option(v?T('al.sunMin','{n} min before',{n:v}):T('al.sunNone','no sunrise'),v)));
function alarmDirty(){$('alSaved').textContent=T('al.dirty','unsaved changes')}
['alOn','alTime','alStation','alRamp','alSun'].forEach(id=>$(id).addEventListener('change',alarmDirty));
$('alVol').oninput=e=>{$('alVolv').textContent=e.target.value;alarmDirty()};

// fill = true: przepisz ustawienia do formularza (przy otwarciu zakładki i po zapisie).
function renderAlarm(fill){
  const A=st.alarm;if(!A)return;
  if(fill||!alarmLoaded){
    alarmLoaded=true;
    $('alOn').checked=A.on;$('alTime').value=`${pad(A.h)}:${pad(A.m)}`;alDaysSel=A.days;
    document.querySelectorAll('#alDays button').forEach(b=>b.classList.toggle('on',!!(alDaysSel&1<<b.dataset.d)));
    const sel=$('alStation');sel.innerHTML='';sel.add(new Option(T('al.last','Last played'),-1));
    stations.forEach((s,i)=>sel.add(new Option(`${i+1}. ${s.name}`,i)));sel.value=A.station;
    $('alVol').value=A.vol;$('alVolv').textContent=A.vol;$('alRamp').value=A.ramp;$('alSun').value=A.sunrise;
    $('alSaved').textContent='';
  }
  $('clock').textContent=st.clock||'--:--';
  $('clockDay').textContent=st.clock?DAY_NAMES[st.wday]:T('al.noTime','The time is not set yet (the radio gets it from the internet).');
  $('alNext').textContent=A.ringing?(A.beeping?T('al.beeping','The alarm is beeping (the station did not start).'):T('al.playing','The alarm is playing.')):
    !A.on?T('al.off','The alarm is off.'):A.next<0?T('al.wait','The alarm will ring once the radio gets the time from the internet.'):
    T('al.next','Rings in {time}.',{time:durText(A.next)});
}
$('alSave').onclick=async()=>{
  const[h,m]=($('alTime').value||'07:00').split(':').map(Number);
  await post('/api/alarm',{on:$('alOn').checked?1:0,h,m,days:alDaysSel,station:$('alStation').value,vol:$('alVol').value,ramp:$('alRamp').value,sunrise:$('alSun').value});
  await status();renderAlarm(true);$('alSaved').textContent=T('al.saved','saved');
};
// Strefa czasowa: lista z radia (nazwa IANA → reguła), stare nazwy (=nowa) tylko do rozpoznania
// strefy przeglądarki. Wykrywanie: radio pyta usługę geolokalizacji po adresie IP, wynik trafia
// do listy jako niezapisana zmiana; strefę zmienia dopiero Zapisz.
let tzZones=null,tzAlias={},tzCur=null,tzTouched=false,tzWait=false,tzShow=false;
async function tzInfo(){
  try{
    if(!tzZones){
      tzZones=[];
      for(const line of (await (await fetch('/api/tz/zones')).text()).split('\n')){
        const[n,v]=line.split('\t');if(!v)continue;
        if(v[0]==='=')tzAlias[n]=v.slice(1);else tzZones.push(n);
      }
      const sel=$('tzSel'),groups={};
      tzZones.forEach(n=>{const g=n.includes('/')?n.split('/')[0]:'';
        if(!groups[g]){groups[g]=document.createElement('optgroup');groups[g].label=g||'—';sel.append(groups[g])}
        groups[g].append(new Option(n.replace(/_/g,' '),n))});
    }
    tzCur=await (await fetch('/api/tz',{cache:'no-store'})).json();
    if(tzWait&&tzCur.detect!=='running'){
      tzWait=false;tzShow=true;
      if(tzCur.detected){
        $('tzSel').value=tzCur.detected;
        if(tzCur.detected===tzCur.name){tzTouched=false;$('tzSaved').textContent=''}else tzDirty();
      }
    }
    renderTz();
    if(tzCur.detect==='running')setTimeout(tzInfo,1500);
  }catch(e){}
}
const browserTz=()=>{try{const n=Intl.DateTimeFormat().resolvedOptions().timeZone;return tzAlias[n]||n}catch(e){return''}};
function renderTz(){
  const Z=tzCur;if(!Z)return;
  if(!tzTouched)$('tzSel').value=Z.name;
  const here=browserTz(),busy=Z.detect==='running';
  $('tzHere').hidden=!tzZones.includes(here)||here===$('tzSel').value;
  $('tzDetect').disabled=busy;
  $('tzNote').textContent=busy?T('tz.checking','The radio is checking its location…'):
    tzShow&&Z.detected?(Z.detected===Z.name?T('tz.same','Detected zone: {zone}, the one the radio already uses.',{zone:Z.detected}):
      T('tz.found','Detected zone: {zone}. Press Save to use it.',{zone:Z.detected}))+' '+
      T('tz.ipNote','The location comes from the IP address (ip-api.com), so a VPN can mislead it.'):
    tzShow&&Z.detectError?T('tz.failed','Could not detect the zone ({err}).',{err:fw(Z.detectError)}):
    here&&here!==Z.name&&tzZones.includes(here)?T('tz.device','This device is in {zone}.',{zone:here}):'';
}
function tzDirty(){tzTouched=true;$('tzSaved').textContent=T('al.dirty','unsaved changes');renderTz()}
$('tzSel').onchange=()=>{tzShow=false;tzDirty()};
$('tzHere').onclick=()=>{$('tzSel').value=browserTz();tzShow=false;tzDirty()};
$('tzDetect').onclick=async()=>{
  try{tzCur=await (await post('/api/tz/detect')).json();tzWait=true;tzShow=false;renderTz();setTimeout(tzInfo,1000)}catch(e){}
};
$('tzSave').onclick=async()=>{
  const r=await (await post('/api/tz',{name:$('tzSel').value})).json();
  if(r.error){alert(failMsg('err.notSaved','Not saved: {err}',r.error));return}
  tzCur=r;tzTouched=false;tzShow=false;renderTz();$('tzSaved').textContent=T('al.saved','saved');
  await status();renderAlarm(false);
};
$('alTest').onclick=()=>{if(st.playing&&!confirm(T('al.test.q','The radio is already playing, so the alarm will only show the sunrise. Try it?')))return;post('/api/alarm/test').then(status)};

// ---------- Halloween ----------

const hwOpen=()=>!document.hidden&&document.querySelector('section[data-tab="halloween"]').classList.contains('on');
const HW_STATES={off:T('hw.st.off','Off.'),armed:T('hw.st.armed','Waiting for guests…'),scream:T('hw.st.scream','Screaming!'),
  paused:T('hw.st.paused','Paused because the radio is playing. Stop it to start scaring.')};
let hwUrlFilled=false;
function renderHw(){
  const H=st.hw;if(!H)return;
  $('hwOn').checked=H.on;
  $('hwState').textContent=H.state==='cool'?T('hw.st.cool','Resting for another {s} s.',{s:H.cool}):
    H.state==='nofile'?(H.dl==='busy'?T('hw.st.dl','Downloading the file…'):T('hw.st.nofile','No sound file: add one below.')):HW_STATES[H.state]||'';
  $('hwCount').textContent=H.count?T('hw.count','Screams since the radio started: {n}, brightest eyes in the last one {eye}%',{n:H.count,eye:Math.round(H.eye/2.55)}):'';
  $('hwFile').textContent=H.dl==='busy'?T('hw.dlBusy','Downloading…'):H.dl==='error'&&H.err?T('hw.dlErr','Failed: {err}.',{err:fw(H.err)}):
    H.file?T('hw.file','File in the radio: {size}.',{size:kb(H.file)}):T('hw.noFile','There is no file in the radio yet.');
  if(!hwUrlFilled&&H.url&&document.activeElement!==$('hwUrl')){$('hwUrl').value=H.url;hwUrlFilled=true}
  if(document.activeElement!==$('hwThr')){$('hwThr').value=H.thr;$('hwThrv').textContent=H.thr+' dB'}
  if(document.activeElement!==$('hwVol')){$('hwVol').value=H.vol;$('hwVolv').textContent=H.vol}
  if(document.activeElement!==$('hwColor'))$('hwColor').value=H.color;
  if(document.activeElement!==$('hwCool'))$('hwCool').value=H.cooldown;
  $('hwGlow').checked=H.glow;$('hwRest').checked=H.rest;
  hwMark(+$('hwThr').value);
}
const hwMark=thr=>$('lvHw').querySelector('u').style.left=Math.max(0,Math.min(100,(thr+80)/80*100))+'%';
[3,5,10,20,30,60].forEach(v=>$('hwCool').add(new Option(`${v} s`,v)));
$('hwOn').onchange=e=>post('/api/hw',{on:e.target.checked?1:0}).then(status);
$('hwThr').oninput=e=>{$('hwThrv').textContent=e.target.value+' dB';hwMark(+e.target.value)};
$('hwThr').onchange=e=>post('/api/hw',{thr:e.target.value}).then(status);
$('hwVol').oninput=e=>$('hwVolv').textContent=e.target.value;
$('hwVol').onchange=e=>post('/api/hw',{vol:e.target.value}).then(status);
$('hwCool').onchange=e=>post('/api/hw',{cooldown:e.target.value}).then(status);
$('hwColor').onchange=e=>post('/api/hw',{color:e.target.value}).then(status);
$('hwGlow').onchange=e=>post('/api/hw',{glow:e.target.checked?1:0}).then(status);
$('hwRest').onchange=e=>post('/api/hw',{rest:e.target.checked?1:0}).then(status);
// Komunikat o błędzie: prefiks z klucza + przetłumaczony komunikat z firmware'u.
const failMsg=(k,en,err)=>T(k,en,{err:fw(err)});
$('hwTest').onclick=async()=>{const r=await (await post('/api/hw/test')).json();if(r.error)alert(failMsg('err.cant','Cannot do that: {err}',r.error));status()};
$('hwDl').onsubmit=async e=>{e.preventDefault();
  const r=await (await post('/api/hw/download',{url:$('hwUrl').value.trim()})).json();
  if(r.error)alert(failMsg('err.notDl','Not downloaded: {err}',r.error));status()};
$('hwUpBtn').onclick=async()=>{
  const f=$('hwUp').files[0];if(!f){alert(T('hw.pick','Choose an MP3 file.'));return}
  if(f.size>3*1048576){alert(T('hw.big','The file is larger than 3 MB.'));return}
  const fd=new FormData();fd.append('file',f,f.name);
  $('hwFile').textContent=T('hw.uploading','Uploading…');$('hwUpBtn').disabled=true;
  try{const r=await (await fetch('/api/hw/upload',{method:'POST',body:fd})).json();if(r.error)alert(failMsg('err.notUp','Not uploaded: {err}',r.error))}
  catch(e){alert(T('err.upFail','The file was not uploaded.'))}
  $('hwUpBtn').disabled=false;$('hwUp').value='';status()};

// ---------- aktualizacje ----------

let otaTimer=0,otaWaiting=false;
async function otaStatus(){
  let o;try{o=await (await fetch('/api/ota',{cache:'no-store'})).json()}catch(e){return}
  renderOta(o);clearTimeout(otaTimer);
  if(o.state==='checking'||o.state==='installing')otaTimer=setTimeout(otaStatus,700);
  else if(o.state==='restarting')otaWaitRestart();
}
function renderOta(o){
  const busy=['checking','installing','restarting'].includes(o.state);
  $('otaCur').textContent=T('ota.cur','Installed version: {v}',{v:o.version})+(o.pending?' '+T('ota.pending','(new; becomes permanent after 30 s of running with Wi-Fi)'):'');
  $('otaLast').hidden=!o.last;$('otaLast').textContent=fw(o.last);$('otaLast').className=o.lastOk?'muted':'warn';
  $('otaCheck').disabled=busy;
  $('otaBar').hidden=!o.size;
  if(o.size)$('otaBar').firstChild.style.clipPath=`inset(0 ${(100-100*o.done/o.size).toFixed(1)}% 0 0)`;
  $('otaMsg').textContent=o.state==='checking'?T('ota.checking','Checking releases on GitHub…')
    :o.state==='installing'?T('ota.installing','Downloading and writing version {v}: {done} of {size}.',{v:o.target,done:kb(o.done),size:kb(o.size)})
    :o.state==='restarting'?T('ota.restarting','Version {v} installed. The radio is restarting…',{v:o.target})
    :o.state==='error'?failMsg('err.failed','Failed: {err}',o.error)
    :o.state==='checked'?(o.releases.some(r=>r.cmp>0)?T('ota.newer','A newer version is available.'):T('ota.latest','You have the latest version.')):'';
  const ul=$('otaList');ul.innerHTML='';
  o.releases.forEach(r=>{
    const li=document.createElement('li'),n=document.createElement('span'),sm=document.createElement('small');
    n.className='url';n.textContent=r.v;
    sm.textContent=[r.latest&&T('ota.r.latest','latest release'),r.cmp===0?T('ota.r.installed','installed'):r.cmp>0?T('ota.r.newer','newer'):r.cmp<0?T('ota.r.older','older'):'',kb(r.size)].filter(Boolean).join(' · ');
    n.append(sm);li.append(n);
    if(r.cmp!==0){
      const b=document.createElement('button');b.textContent=r.cmp<0?T('ota.restore','Restore'):T('ota.install','Install');
      if(r.cmp>0)b.className='primary';b.disabled=busy;b.onclick=()=>otaInstall(r.v,r.cmp<0);li.append(b)}
    ul.append(li)});
}
async function otaInstall(v,older){
  if(!confirm(T('ota.q','Install version {v}?',{v})+(older?' '+T('ota.q.older','It is older than the current one.'):'')+' '+
    T('ota.q.quiet','The radio will go quiet for about a minute and restart.')))return;
  const r=await (await post('/api/ota/install',{v})).json();
  if(r.error)alert(failMsg('err.cant','Cannot do that: {err}',r.error));
  otaStatus();
}
// Po restarcie strona wczytuje się od nowa, bo nowa wersja może mieć inną stronę.
function otaWaitRestart(){
  if(otaWaiting)return;otaWaiting=true;
  setTimeout(()=>{const t=setInterval(async()=>{try{
    await fetch('/api/ota',{cache:'no-store'});clearInterval(t);location.hash='stan';location.reload();
  }catch(e){}},2000)},5000);
}
$('otaCheck').onclick=async()=>{
  const r=await (await post('/api/ota/check')).json();
  if(r.error)alert(failMsg('err.cant','Cannot do that: {err}',r.error));
  otaStatus();
};

// ---------- język zapowiedzi numerów ----------
let numTimer=0;
function langName(c){const m=LANGS.find(x=>x[0]===c);return m?m[1]:c}
async function numStatus(){
  let o;try{o=await (await fetch('/api/numbers',{cache:'no-store'})).json()}catch(e){return}
  renderNum(o);clearTimeout(numTimer);
  if(o.state==='checking'||o.state==='downloading')numTimer=setTimeout(numStatus,700);
}
function renderNum(o){
  const busy=o.state==='checking'||o.state==='downloading';
  const sel=$('annLang');sel.innerHTML='';
  o.langs.forEach(l=>sel.add(new Option(langName(l.code)+(l.present?'':' · '+T('st.ann.dl','download')),l.code,false,l.code===o.active)));
  sel.disabled=busy;$('annFind').disabled=busy;
  $('annBar').hidden=!(o.state==='downloading'&&o.size);
  if(o.state==='downloading'&&o.size)$('annBar').firstChild.style.clipPath=`inset(0 ${(100-100*o.done/o.size).toFixed(1)}% 0 0)`;
  $('annMsg').textContent=o.state==='checking'?T('st.ann.checking','Checking the language list…')
    :o.state==='downloading'?T('st.ann.dling','Downloading {l}: {done} of {size}.',{l:langName(o.lang),done:kb(o.done),size:kb(o.size)})
    :o.state==='error'?failMsg('err.failed','Failed: {err}',o.error):'';
}
$('annLang').onchange=async e=>{
  const r=await (await post('/api/numbers/lang',{code:e.target.value})).json();
  if(r.error)alert(failMsg('err.cant','Cannot do that: {err}',r.error));
  numStatus();
};
$('annFind').onclick=async()=>{
  const r=await (await post('/api/numbers/check')).json();
  if(r.error)alert(failMsg('err.cant','Cannot do that: {err}',r.error));
  numStatus();
};

// ---------- Wi-Fi ----------

async function wifiInfo(){try{wifi=await (await fetch('/api/wifi',{cache:'no-store'})).json();renderWifi()}catch(e){}}

const savedNames=()=>wifi.saved.map(s=>s.ssid);
let ipTouched=false,nameTouched=false;
const localUrl=()=>`http://${wifi.name||'radio'}.local`;

function renderName(){
  if(!nameTouched)$('nameIn').value=wifi.name||'';
  document.querySelectorAll('.helpHost').forEach(e=>e.textContent=localUrl());
  document.querySelectorAll('.apName').forEach(e=>e.textContent=wifi.apName||'Radio …');
  document.querySelectorAll('.apAddr').forEach(e=>e.textContent=wifi.apAddr||'…');
  $('nameNote').textContent=T('wifi.name.info','The radio is on the network at {url}, and with many routers also at http://{name}. If you have several radios, give each a different name. Allowed: letters a–z, digits and hyphens; an empty field restores “radio”.',
    {url:localUrl(),name:wifi.name||'radio'});
}

function renderWifi(){
  renderName();
  const ul=$('saved');ul.innerHTML='';
  if(!wifi.saved.length){const e=document.createElement('li');e.className='muted';e.textContent=T('wifi.noSaved','No saved networks.');ul.append(e)}
  wifi.saved.forEach(({ssid:s,ip,hidden,rssi,used})=>{
    const li=document.createElement('li');
    if(rssi)li.innerHTML=bars(rssi);
    const n=document.createElement('div');n.className='url';n.textContent=s;n.style.cursor='pointer';n.onclick=()=>pick(s);
    const sm=document.createElement('small');
    sm.textContent=[rssi?T('wifi.inRange','in range, {rssi} dBm',{rssi}):wifi.scanned&&!hidden?T('wifi.outRange','out of range'):'',hidden&&T('wifi.isHidden','hidden'),
      ip?T('wifi.staticIp','static address {ip}',{ip:ip.split(' ')[0]}):'DHCP',
      used&&T('wifi.used','last used {date}',{date:new Date(used*1000).toLocaleDateString(LOCALE)})].filter(Boolean).join(' · ');
    n.append(sm);
    li.append(n);
    if(ip&&s!==wifi.connected){  // np. w hotspocie po nieudanej zmianie adresu
      const r=document.createElement('button');r.className='small';r.textContent='DHCP';r.title=T('wifi.toDhcp','Restore automatic address');
      r.onclick=()=>post('/api/wifi/ip',{ssid:s,mode:'dhcp'}).then(wifiInfo);li.append(r);
    }
    if(s===wifi.connected){const b=document.createElement('span');b.className='badge on';b.textContent=T('wifi.connected','connected');li.append(b)}
    if(s!==wifi.connected){
      const d=document.createElement('button');d.className='del';d.textContent='✕';d.title=T('wifi.forget','Forget');
      d.onclick=()=>{if(confirm(T('wifi.forget.q','Forget the network {net}?',{net:Q(s)})))post('/api/wifi/forget',{ssid:s}).then(wifiInfo)};
      li.append(d);
    }
    ul.append(li);
  });
  renderIp();
  $('wifiWarn').hidden=!wifi.failed;
  $('wifiWarn').textContent=T('wifi.failed','The network {failed} was in range, but the radio could not connect to it, so it chose {net}. Check the password of that network.',
    {failed:Q(wifi.failed),net:Q(wifi.connected)});
  const list=savedNames().map(Q).join(T('wifi.or',' or '));
  const R={button:T('ap.button','Setup mode was started by holding BOOT. Saved networks are kept: you can add a new one or go back without changes (holding BOOT again does the same).'),
    failed:T('ap.failed','The radio could not connect to {list}. Check the router or choose another network.',{list}),
    none:T('ap.none','Choose the Wi-Fi network the radio should connect to.')};
  if(wifi.ap)$('joinInfo').textContent=T('wifi.join.infoAp','The radio tries the network right away and shows its address here.');
  $('apReason').textContent=(R[wifi.reason]||'')+(wifi.saved.length?' '+T('ap.back','If nobody is connected to the hotspot for 5 minutes, the radio goes back to the saved networks by itself.'):'');
  $('apCancel').hidden=!wifi.saved.length;
  passHint();
}

function passHint(){
  const s=$('ssidIn').value,h=$('passHint');
  h.textContent=openNets.has(s)?T('wifi.open','Open network, no password.'):savedNames().includes(s)?T('wifi.keepPass','Leave the password empty to keep the saved one.'):'';
  h.hidden=!h.textContent;
}
function pick(ssid){$('ssidIn').value=ssid;$('passIn').value='';$('hiddenIn').checked=!!(wifi.saved.find(s=>s.ssid===ssid)||{}).hidden;passHint();
  document.querySelectorAll('#nets li').forEach(li=>li.classList.toggle('on',li.dataset.ssid===ssid));$('passIn').focus()}

async function scan(){
  $('scan').disabled=true;$('scanMsg').textContent=T('wifi.scanning','Scanning…');
  try{
    for(let k=0;k<25;k++){
      const r=await (await fetch('/api/scan',{cache:'no-store'})).json();
      if(Array.isArray(r)){showNets(r);wifiInfo();break}
      await new Promise(f=>setTimeout(f,700));
    }
  }catch(e){}
  $('scan').disabled=false;$('scanMsg').textContent='';
}

function showNets(list){
  const best={};list.forEach(n=>{if(n.ssid&&(!best[n.ssid]||best[n.ssid].rssi<n.rssi))best[n.ssid]=n});
  const nets=Object.values(best).sort((a,b)=>b.rssi-a.rssi);
  openNets=new Set(nets.filter(n=>!n.lock).map(n=>n.ssid));
  const ul=$('nets');ul.innerHTML='';
  if(!nets.length){const e=document.createElement('li');e.className='muted';e.textContent=T('wifi.none','No networks found.');ul.append(e)}
  nets.forEach(n=>{
    const li=document.createElement('li');li.dataset.ssid=n.ssid;li.innerHTML=bars(n.rssi);
    const s=document.createElement('span');s.className='name';s.textContent=n.ssid;
    const m=document.createElement('span');m.className='muted';m.textContent=`${n.rssi} dBm`;
    if(n.lock)m.insertAdjacentHTML('afterbegin',LOCK+' ');
    li.append(s,m);
    if(savedNames().includes(n.ssid)){const b=document.createElement('span');b.className='badge';b.textContent=T('wifi.isSaved','saved');li.insertBefore(b,m)}
    li.onclick=()=>pick(n.ssid);ul.append(li);
  });
  passHint();
}

// reload: po restarcie radia czekaj, aż odpowie, i otwórz stronę (pod nowym adresem, jeśli strona
// była otwarta po numerze IP, który się zmienia, albo po nazwie, która się zmienia).
function wifiDone(msg,reload,newIp,newName,tab='#wifi'){
  $('doneMsg').textContent=msg;$('wifiDone').hidden=false;$('wifiDone').scrollIntoView({behavior:'smooth'});
  if(!reload)return;
  const byIp=/^[0-9.]+$/.test(location.hostname),target=byIp?newIp:newName,base=target?`http://${target}`:'';
  setTimeout(()=>{const t=setInterval(async()=>{try{
    await fetch(base+'/api/wifi',{cache:'no-store',mode:base?'no-cors':'cors'});
    clearInterval(t);if(base)location.href=base+'/'+tab;else location.reload();
  }catch(e){}},2000)},6000);
}

// Hotspot: radio łączy się z wybraną siecią, a hotspot zostaje, aż strona pokaże wynik i adres radia
// w nowej sieci. Dotknięcie adresu zamyka hotspot od razu (inaczej radio zamyka go samo po 2 minutach).
function joinWatch(ssid){
  const card=$('wifiDone');
  card.parentNode.prepend(card);  // wynik na samej górze strony
  $('joinLink').hidden=true;
  wifiDone(T('wifi.join.wait','Connecting the radio to {net}…',{net:Q(ssid)}));
  let miss=0;
  const t=setInterval(async()=>{
    let j;try{j=(await (await fetch('/api/wifi',{cache:'no-store'})).json()).join;miss=0}catch(e){
      // Hotspot zamilkł na dłużej: telefon go opuścił albo radio musiało go zamknąć (sieć z adresami hotspotu).
      if(++miss===12)$('doneMsg').textContent=T('wifi.join.lost','The hotspot stopped answering. Connect your phone to {net} and open {url}.',{net:Q(ssid),url:localUrl()});
      return}
    if(!j||j.state==='connecting')return;
    clearInterval(t);
    if(j.state!=='connected'){
      $('doneMsg').textContent=T('wifi.join.fail','Could not connect to {net}: {err}. Try again.',{net:Q(ssid),err:fw(j.error)});
      return;
    }
    // Zostaje sam adres: reszta strony nie jest już potrzebna.
    card.parentNode.classList.add('joined');
    const a=$('joinLink');a.href=`http://${j.ip}/`;a.textContent=`http://${j.ip}`;a.hidden=false;
    $('doneH').textContent=T('wifi.join.head','Connected to {net}',{net:Q(ssid)});
    $('doneMsg').textContent=T('wifi.join.ok','Tap the address to open the radio.');
    a.onclick=e=>{
      e.preventDefault();a.onclick=e=>e.preventDefault();
      post('/api/wifi/finish').catch(()=>{});
      wifiDone(T('wifi.join.switch','Closing the hotspot. The radio opens at {ip} once your phone is back on {net}.',{net:Q(ssid),ip:j.ip}),true,j.ip,j.ip,'');  // po konfiguracji od razu strona główna, nie zakładka Wi-Fi
    };
  },1000);
}

function renderIp(){
  const cur=wifi.saved.find(s=>s.ssid===wifi.connected);
  if(!cur)return;
  if(!ipTouched){
    const[ip,mask,gw,dns]=cur.ip?cur.ip.split(' '):[wifi.ip,wifi.mask,wifi.gw,wifi.dns];
    $('ipAddr').value=ip||'';$('ipMask').value=mask||'';$('ipGw').value=gw||'';$('ipDns').value=dns||'';
    document.querySelector(`input[name=ipmode][value=${cur.ip?'static':'dhcp'}]`).checked=true;
  }
  const st=document.querySelector('input[name=ipmode]:checked').value==='static';
  $('ipFields').style.display=st?'':'none';
  $('ipNote').textContent=[T('wifi.ip.for','Applies to the network {net}.',{net:Q(cur.ssid)}),
    st?T('wifi.ip.static',"The address must be in the same network as the gateway and outside the router's DHCP pool (or reserve it in the router)."):
      wifi.static?'':T('wifi.ip.dhcp','The fields suggest the address the router has assigned now.'),
    T('wifi.ip.boot','If the page does not open after the change, hold BOOT: in setup mode you can restore DHCP with the button next to the network.')].filter(Boolean).join(' ');
}
document.querySelectorAll('input[name=ipmode]').forEach(r=>r.onchange=()=>{ipTouched=true;renderIp()});
['ipAddr','ipMask','ipGw','ipDns'].forEach(id=>$(id).oninput=()=>ipTouched=true);
$('ipSave').onclick=async()=>{
  const st=document.querySelector('input[name=ipmode]:checked').value==='static';
  const d={ssid:wifi.connected,mode:st?'static':'dhcp',ip:$('ipAddr').value.trim(),mask:$('ipMask').value.trim(),gw:$('ipGw').value.trim(),dns:$('ipDns').value.trim()};
  const r=await (await post('/api/wifi/ip',d)).json();
  if(r.error){alert(failMsg('err.notSaved','Not saved: {err}',r.error));return}
  wifiDone(st?T('wifi.ip.doneStatic','The radio is reconnecting with the address {ip}. This page reopens by itself when the radio is back (about 20 s); {url} works too.',{ip:d.ip,url:localUrl()}):
    T('wifi.ip.doneDhcp','The radio is reconnecting and will get an address from the router. This page refreshes by itself; if it was opened by IP number, use {url}.',{url:localUrl()}),true,st?d.ip:'');
};
$('nameIn').oninput=()=>nameTouched=true;
$('nameSave').onclick=async()=>{
  const r=await (await post('/api/wifi/name',{name:$('nameIn').value})).json();
  if(r.error){alert(failMsg('err.notSaved','Not saved: {err}',r.error));return}
  const changed=r.name!==wifi.name;
  wifi.name=r.name;nameTouched=false;renderName();
  if(!changed)return;
  if(apMode){wifiDone(T('wifi.name.ap','The name {name} will work once the radio connects to a network.',{name:Q(r.name)}));return}
  wifiDone(T('wifi.name.done','The radio is restarting as {name}. This page reopens by itself under the new name when the radio is back (about 20 s). If it does not, use http://{ip}: the router may need a moment for the new name.',
    {name:Q(r.name),ip:wifi.ip}),true,'',location.hostname.replace(/^[^.]+/,r.name));
};

$('scan').onclick=scan;
$('ssidIn').oninput=passHint;
$('showPw').onclick=()=>{const p=$('passIn'),show=p.type==='password';p.type=show?'text':'password';$('showPw').textContent=show?T('wifi.hide','Hide'):T('wifi.show','Show')};
$('wifiForm').onsubmit=async e=>{
  e.preventDefault();
  const ssid=$('ssidIn').value,pass=$('passIn').value,d={ssid,pass,hidden:$('hiddenIn').checked?1:0};
  if(!pass&&!openNets.has(ssid)){
    if(savedNames().includes(ssid))d.keep=1;
    else if(!confirm(T('wifi.noPass.q','Connect to the network {net} without a password?',{net:Q(ssid)})))return;
  }
  const r=await (await post('/api/wifi',d)).json();
  if(r.error){alert(failMsg('err.notSaved','Not saved: {err}',r.error));return}
  if(apMode)joinWatch(ssid);
  else wifiDone(T('wifi.done.sta','The radio is restarting and connecting to the network {net}. This page refreshes by itself when the radio is back (up to about 40 s). If your phone is on a different network, switch it and open {url}.',
    {net:Q(ssid),url:localUrl()}),true);
};
$('apCancel').onclick=()=>post('/api/wifi/cancel').then(()=>wifiDone(T('ap.cancelled','The radio is going back to the saved networks. Connect your phone to your home network and open {url} in a moment.',{url:localUrl()})));

// ---------- stan ----------

const stanOpen=()=>!document.hidden&&document.querySelector('section[data-tab="stan"]').classList.contains('on');
const peaks={};
function meter(id,[rms,pk],lo=-60){
  const pct=db=>Math.max(0,Math.min(100,(db-lo)/-lo*100));
  peaks[id]=Math.max(pk,(peaks[id]??-120)-1.5);  // szczyt opada 1,5 dB na odczyt
  $(id).querySelector('i').style.clipPath=`inset(0 ${100-pct(rms)}% 0 0)`;
  $(id).querySelector('b').style.left=`calc(${pct(peaks[id])}% - 2px)`;
  $(id+'V').textContent=rms<=-119?T('lv.silence','silence'):`${rms.toFixed(0)} / ${pk.toFixed(0)}`;
}
async function levels(){
  const s=stanOpen(),h=hwOpen();
  if(s||h){try{const l=await (await fetch('/api/levels',{cache:'no-store'})).json();
    if(s){meter('lvOut',l.out);meter('lvMic0',l.mic[0]);meter('lvMic1',l.mic[1])}
    if(h)meter('lvHw',l.mic[0][0]>=l.mic[1][0]?l.mic[0]:l.mic[1],-80)}catch(e){}}
  setTimeout(levels,s||h?150:1000);
}

const kb=n=>n>=1048576?num((n/1048576).toFixed(1))+' MB':Math.round(n/1024)+' KB';
const dur=s=>{const d=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60;
  return(d?d+' d ':'')+(d||h?h+' h ':'')+m+' min'+(d||h?'':` ${s%60} s`)};
const ofSize=(a,b)=>T('ofSize','{a} of {b}',{a:kb(a),b:kb(b)});
async function diag(){
  if(!stanOpen())return;
  let d;try{d=await (await fetch('/api/diag',{cache:'no-store'})).json()}catch(e){return}
  const S=d.stream,W=d.wifi,Y=d.sys,cur=stations[st.station];
  const on=S.playing&&S.codec&&S.codec!=='NONE';
  tableRows('dStream',[
    [T('stream.station','Station'),(cur?`${st.station+1}. ${cur.name}`:'—')+(S.name&&cur&&S.name!==cur.name?` (${Q(S.name)})`:'')],
    ...(S.genre?[[T('stream.genre','Genre'),S.genre]]:[]),...(S.desc?[[T('stream.desc','Description'),S.desc]]:[]),
    ['Format',on?`${S.codec}${S.bitrate?`, ${Math.round(S.bitrate/1000)} kb/s`:''}`:'—'],
    [T('stream.audio','Audio'),on&&S.rate?`${num(S.rate/1000)} kHz, ${S.channels===1?'mono':'stereo'}, ${S.bits} bit`:'—'],
    [T('stream.since','Playing for'),S.since>=0?dur(S.since):'—'],[T('stream.losses','Dropouts'),String(S.losses)],
    [T('address','Address'),S.url||'—'],...(S.web?[[T('stream.web','Website'),S.web]]:[])]);
  const sec=S.bitrate?S.buf/(S.bitrate/8):0;
  $('dBuf').querySelector('i').style.clipPath=`inset(0 ${100-(S.bufSize?S.buf/S.bufSize*100:0)}% 0 0)`;
  $('dBufV').textContent=S.bufSize?`${kb(S.buf)}`+(on&&sec?`, ${sec.toFixed(0)} s`:''):'—';
  tableRows('dWifi',[[T('wifi.net','Network'),W.ssid||'—'],
    [T('wifi.signal','Signal'),`${W.rssi} dBm${SIGNAL[signal(W.rssi)]}`+(W.rssiAvg?', '+T('wifi.avg','average {rssi} dBm over 30 s',{rssi:W.rssiAvg}):''),bars(W.rssi)],
    [T('wifi.choice','Network choice'),fw(W.choice)||'—'],[T('wifi.connTime','Connecting at start-up'),num((W.connectMs/1000).toFixed(1))+' s'],
    [T('wifi.channel','Channel'),String(W.channel)],[T('wifi.bssid','Access point'),W.bssid],
    ['IP',`${W.ip} (${W.static?T('wifi.ipStatic','static'):'DHCP'})`],[T('wifi.mask','Subnet mask'),W.mask],[T('wifi.gw','Gateway'),W.gw],['DNS',W.dns],['MAC',W.mac],
    [T('address','Address'),`http://${W.host}`]]);
  const ms=us=>num((us/1000).toFixed(us<10000?1:0))+' ms';
  tableRows('dPerf',[[T('perf.audio','Audio task'),T('perf.audio.v','longest gap {gap}, stalls > 40 ms: {n}',{gap:ms(Y.audioGap),n:Y.stalls})],
    [T('perf.decode','Decoding'),T('perf.decode.v','at most {t} at a time',{t:ms(Y.audioLoop)})],
    [T('perf.slow','Weak stream'),T('perf.slow.v','{n} times',{n:Y.slow})],
    [T('perf.main','Page and buttons'),T('perf.main.v','longest loop {t}',{t:ms(Y.mainLoop)})]]);
  tableRows('dSys',[[T('sys.uptime','Uptime'),dur(Y.uptime)],[T('sys.reset','Last restart'),fw(Y.reset)],[T('sys.temp','Chip temperature'),`${Y.temp.toFixed(0)} °C`],
    [T('sys.clock','Clock'),Y.timeSrc=='network'?T('sys.clock.net','set from the internet'):Y.timeSrc=='rtc'?T('sys.clock.rtc','from the clock chip (RTC)'):T('sys.clock.none','not set')],
    [T('sys.ram','Free RAM'),T('sys.ram.v','{free} (lowest {min})',{free:kb(Y.heap),min:kb(Y.heapMin)})],
    [T('sys.psram','Free PSRAM'),ofSize(Y.psram,Y.psramSize)],
    ['FFat',Y.fs>=0?ofSize(Y.fs,Y.fsSize):T('sys.noFs','not mounted')],
    [T('sys.battery','Battery'),st.battery>=0?`${st.battery}%`:T('sys.noBattery','measurement not wired up')],
    [T('sys.cpu','Processor'),`ESP32-S3, ${Y.cpu} MHz, flash ${kb(Y.flash)}`],[T('sys.fw','Radio version'),Y.fw],
    [T('sys.sw','Software'),`Arduino ${Y.core}, ESP-IDF ${Y.sdk}`],[T('sys.build','Built'),Y.build]]);
}

// ---------- sterowanie ----------

$('toggle').onclick=()=>post(st.playing?'/api/stop':'/api/play',st.playing?{}:{i:Math.max(0,st.station)}).then(status);
$('prev').onclick=()=>stations.length&&play((st.station-1+stations.length)%stations.length);
$('next').onclick=()=>stations.length&&play((st.station+1)%stations.length);
$('announce').onchange=e=>post('/api/announce',{on:e.target.checked?1:0}).then(status);
$('vol').oninput=e=>$('volv').textContent=e.target.value;
$('vol').onchange=e=>post('/api/volume',{v:e.target.value}).then(status);
$('add').onsubmit=e=>{e.preventDefault();post('/api/stations/add',new FormData(e.target)).then(r=>r.json()).then(r=>{
  if(r.error){alert(failMsg('err.notAdded','Not added: {err}',r.error));return}e.target.reset();load()})};

// Wyszukiwarka stacji: przeglądarka pyta katalog radio-browser.info wprost (API pozwala na zapytania
// z innych stron), a do radia trafia tylko wybrana stacja przez /api/stations/add.
const RB_HOSTS=['de1','de2'];let rbHost=0,found=[],preview=null,previewUrl='';
async function rb(path){
  for(let k=0;k<RB_HOSTS.length;k++){
    const h=RB_HOSTS[(rbHost+k)%RB_HOSTS.length],c=new AbortController(),t=setTimeout(()=>c.abort(),8000);
    try{const r=await fetch(`https://${h}.api.radio-browser.info/json/${path}`,{signal:c.signal});
      if(r.ok){rbHost=(rbHost+k)%RB_HOSTS.length;return r.json()}}catch(e){}finally{clearTimeout(t)}
  }
  throw new Error('radio-browser');
}
function stopPreview(){if(preview){preview.pause();preview.src=''}preview=null;previewUrl='';renderFound()}
function renderFound(){
  const ul=$('found');ul.innerHTML='';
  found.forEach(s=>{
    const li=document.createElement('li');
    const u=document.createElement('div');u.className='url';u.textContent=s.name;
    const codec=s.codec==='UNKNOWN'?(s.hls?'HLS':''):s.codec;
    const sm=document.createElement('small');
    sm.textContent=[s.countrycode,[codec,s.bitrate?s.bitrate+' kb/s':''].filter(Boolean).join(' '),s.tags.split(',').slice(0,3).join(', ')].filter(Boolean).join(' · ');
    u.append(sm);li.append(u);
    if(!s.hls){  // HLS większość przeglądarek gra tylko przez dodatkowy skrypt, a radio i tak sobie z nim radzi
      const p=document.createElement('button');p.className='small';p.textContent=previewUrl===s.url?'■':'▶';
      p.title=previewUrl===s.url?T('st.prevStop','Stop preview'):T('st.prev','Listen on this device');
      p.onclick=()=>{if(previewUrl===s.url)return stopPreview();stopPreview();
        preview=new Audio(s.url);previewUrl=s.url;preview.onerror=()=>{if(previewUrl===s.url){stopPreview();
          alert(T('st.prevErr','The browser cannot play this station. The radio may still handle it: add it and try.'))}};
        preview.play().catch(()=>{});renderFound()};
      li.append(p);
    }
    const i=stations.findIndex(x=>x.url===s.url||x.url===s.rawUrl);
    if(i>=0){const b=document.createElement('button');b.className='small';b.textContent=T('st.no','no. {n} ▶',{n:i+1});b.title=T('st.playRadio','Play on the radio');
      b.onclick=()=>{stopPreview();play(i)};li.append(b)}
    else{const b=document.createElement('button');b.className='small primary';b.textContent=T('add','Add');b.onclick=()=>addFound(s,b);li.append(b)}
    ul.append(li);
  });
}
async function addFound(s,b){
  if(stations.length>=99){alert(T('st.full','The list already has 99 stations. Delete one to add a new one.'));return}
  b.disabled=true;
  const r=await (await post('/api/stations/add',{name:s.name.slice(0,40),url:s.url})).json().catch(()=>({error:T('err.noAnswer','no answer from the radio')}));
  if(r.error){b.disabled=false;alert(failMsg('err.notAdded','Not added: {err}',r.error));return}
  rb('url/'+s.uuid).catch(()=>{});  // licznik kliknięć katalogu, o który proszą jego autorzy
  load();
}
// Kraje: kolejność ze słownika (kraj języka na górze), nazwy z przeglądarki (Intl.DisplayNames).
{let names=null;try{names=new Intl.DisplayNames([LANG],{type:'region'})}catch(e){}
  $('fCountry').add(new Option(T('st.allCountries','all'),''));
  T('countries','GB,US,IE,CA,AU,DE,FR,IT,ES,NL,AT,CH,PL,CZ,SK,UA').split(',').forEach(c=>{let n=c;try{n=names?names.of(c):c}catch(e){}$('fCountry').add(new Option(n,c))})}
[['',T('genre.any','any')],['pop','pop'],['rock','rock'],['dance','dance'],['electronic',T('genre.electronic','electronic')],['house','house'],['jazz','jazz'],
 ['classical',T('genre.classical','classical')],['chillout','chillout'],['80s',T('genre.80s','80s')],['90s',T('genre.90s','90s')],['metal','metal'],['hip hop','hip-hop'],
 ['news',T('genre.news','news')],['talk',T('genre.talk','talk')],['christmas',T('genre.christmas','Christmas')]].forEach(([v,l])=>$('fTag').add(new Option(l,v)));
$('find').onsubmit=async e=>{
  e.preventDefault();
  const p=new URLSearchParams({hidebroken:'true',order:'clickcount',reverse:'true',limit:'40'});
  const name=$('fName').value.trim(),cc=$('fCountry').value,tag=$('fTag').value;
  if(name)p.set('name',name);if(cc)p.set('countrycode',cc);if(tag)p.set('tag',tag);
  stopPreview();found=[];renderFound();$('fInfo').textContent=T('st.searching','Searching…');
  try{
    const seen=new Set();
    found=(await rb('stations/search?'+p)).filter(s=>/^https?:\/\//.test(s.url_resolved)&&!/H\.264|VP[89]|WMA/i.test(s.codec))
      .map(s=>({name:s.name.replace(/\s+/g,' ').trim(),url:s.url_resolved,rawUrl:s.url,uuid:s.stationuuid,countrycode:s.countrycode,
        codec:s.codec,bitrate:s.bitrate,hls:!!s.hls,tags:s.tags||''}))
      .filter(s=>s.name&&!seen.has(s.url)&&seen.add(s.url));
    $('fInfo').textContent=found.length?T('st.found','Stations found: {n}.',{n:found.length})+(found.length>=35?' '+T('st.foundTop','Showing the most listened.'):''):
      T('st.notFound','Nothing found. Try a shorter name, another country or genre.');
  }catch(err){$('fInfo').textContent=T('st.rbErr','No connection to the radio-browser.info directory. Check the internet on this device.')}
  renderFound();
};
[[15,'15 min'],[30,'30 min'],[60,'1 h'],[90,num('1.5')+' h'],[0,T('radio.never','Never')]].forEach(([v,l])=>{
  const b=document.createElement('button');b.dataset.min=v;b.textContent=l;b.onclick=()=>post('/api/sleep',{min:v}).then(status);$('sleepChips').append(b)});
['toneB','toneM','toneT'].forEach(id=>{
  $(id).oninput=e=>$(id+'v').textContent=db(+e.target.value);
  $(id).onchange=e=>post('/api/tone',{[id.slice(-1).toLowerCase()]:e.target.value}).then(status)});
[[T('tone.flat','Flat'),'0,0,0'],[T('tone.bassy','More bass'),'6,0,-2'],[T('tone.speech','Speech'),'-4,4,1'],[T('tone.bright','Brighter'),'0,1,5'],[T('tone.night','Quiet night'),'-6,2,-4']].forEach(([l,v])=>{
  const b=document.createElement('button');b.dataset.v=v;b.textContent=l;
  b.onclick=()=>{const[x,y,z]=v.split(',');post('/api/tone',{b:x,m:y,t:z}).then(status)};$('tonePresets').append(b)});
$('clapOn').onchange=e=>post('/api/clap',{on:e.target.checked?1:0}).then(status);
[[1,T('clap.low','Low')],[2,T('clap.mid','Medium')],[3,T('clap.high','High')]].forEach(([v,l])=>{const b=document.createElement('button');b.dataset.s=v;b.textContent=l;
  b.onclick=()=>post('/api/clap',{sens:v}).then(status);$('clapSens').append(b)});
$('reset').onclick=()=>{if(confirm(T('st.def.q','Replace the station list with the default one? Stations you added will be removed.')))post('/api/stations/reset',{}).then(load).then(status)};

MODES.forEach(([m,label])=>{const b=document.createElement('button');b.dataset.m=m;b.textContent=label;
  b.onclick=()=>post('/api/led',{mode:m}).then(status);$('modes').append(b)});
$('ledColor').onchange=e=>post('/api/led',{color:e.target.value}).then(status);
$('ledBright').onchange=e=>post('/api/led',{brightness:e.target.value}).then(status);
$('ledAuto').oninput=e=>$('ledAutov').textContent=e.target.value+' s';
$('ledAuto').onchange=e=>post('/api/led',{auto:e.target.value}).then(status);
$('ledDark').onchange=e=>post('/api/led',{dark:e.target.checked?1:0}).then(status);

showTab();  // dopiero teraz: showTab woła funkcje zdefiniowane wyżej (diag, renderAlarm)
await wifiInfo();
apMode=!!wifi.ap;
if(apMode){document.body.classList.add('ap');showTab();renderHero();scan()}
else{load().then(status);setInterval(status,3000);setInterval(diag,2000);levels();otaStatus();numStatus()}
})();
</script></body></html>)HTML";
