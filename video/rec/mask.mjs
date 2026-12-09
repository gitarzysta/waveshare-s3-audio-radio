// Podmiana prywatnych danych w odpowiedziach /api/* na nagraniach: nazwy sieci (swojej i sąsiadów),
// adresy IP z sieci domowej, MAC/BSSID i adresy plików z komputerów w sieci. Stałe wartości demonstracyjne,
// żeby kolejne ujęcia się zgadzały.
const DEMO_SSIDS = ["Home-WiFi", "Neighbour-5G", "Corner-Cafe", "Office-Guest", "Upstairs", "FRITZ!Box 7590", "Garden-AP", "Printer-Direct"];
const DEMO_IP = { ip: "192.168.1.50", gw: "192.168.1.1", dns: "192.168.1.1", mask: "255.255.255.0" };

export function makeMask() {
  const ssidMap = new Map();
  const demoSsid = s => {
    if (!s) return s;
    if (!ssidMap.has(s)) ssidMap.set(s, DEMO_SSIDS[ssidMap.size % DEMO_SSIDS.length] + (ssidMap.size >= DEMO_SSIDS.length ? "-" + ssidMap.size : ""));
    return ssidMap.get(s);
  };
  let macN = 0;
  const macMap = new Map();
  const demoMac = m => {
    if (!macMap.has(m)) macMap.set(m, `02:00:5E:10:${String(20 + macN).padStart(2, "0")}:${String(40 + macN++).padStart(2, "0")}`);
    return macMap.get(m);
  };
  const walk = (v, key) => {
    if (Array.isArray(v)) return v.map(x => walk(x, key));
    if (v && typeof v === "object") {
      const o = {};
      for (const [k, x] of Object.entries(v)) o[k] = walk(x, k);
      return o;
    }
    if (typeof v !== "string") return v;
    if (/^(ssid|connected|hotspot)$/.test(key)) return demoSsid(v);
    if (key in DEMO_IP && /^\d+\.\d+\.\d+\.\d+$/.test(v)) return DEMO_IP[key];
    if (/^[0-9A-F]{2}(:[0-9A-F]{2}){5}$/i.test(v)) return demoMac(v);
    if (/^\d+\.\d+\.\d+\.\d+$/.test(v)) return "192.168.1.50";
    return v
      .replace(/https?:\/\/(192\.168|10\.|172\.(1[6-9]|2\d|3[01]))[^\s"]*/g, "https://example.com/scream.mp3")
      .replace(/\b(192\.168\.\d+\.\d+)\b/g, "192.168.1.50");
  };
  return (url, text) => {
    try { return JSON.stringify(walk(JSON.parse(text), "")); }
    catch { return text.replace(/\b192\.168\.\d+\.\d+\b/g, "192.168.1.50"); }
  };
}
