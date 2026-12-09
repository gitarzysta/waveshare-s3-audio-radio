#!/usr/bin/env python3
"""Słowniki tłumaczeń strony radia.

Angielskie teksty są w radio/web_page.h (data-i, data-i-ph, data-i-title, T(klucz, tekst) i failMsg(klucz, tekst, błąd)),
słowniki innych języków w radio/i18n_<kod>.h (JSON w surowym napisie C++), a ich lista
w radio/i18n.h. Narzędzie nie potrzebuje bibliotek spoza Pythona.

  python tools/i18n.py              sprawdza wszystkie słowniki (kod wyjścia 1 przy błędach)
  python tools/i18n.py template     wypisuje szablon nowego słownika: wszystkie klucze z tekstem
                                    angielskim oraz komunikaty firmware'u (_fw, _fwRe) z polskiego
                                    słownika jako wzór
  python tools/i18n.py keys pl      wypisuje klucze, których brakuje w słowniku pl, z tekstem angielskim

Klucze specjalne słownika: _locale (format dat, np. "pl-PL"), _dec (separator dziesiętny),
_q (cudzysłów wokół {s}), _fw (komunikaty firmware'u: angielski → tłumaczenie),
_fwRe (pary [wyrażenie regularne JS, zamiana] dla komunikatów z wartościami w środku).
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RADIO = ROOT / "radio"
SPECIAL = {"_locale", "_dec", "_q", "_fw", "_fwRe"}
LISTS = {"days": 7, "dayNames": 7, "signal": 4}  # klucze z listą po przecinku i jej długość


def page_html():
    t = (RADIO / "web_page.h").read_text(encoding="utf-8")
    return t[t.index('R"HTML(') + 7:t.index(')HTML"')]


def inner_html(html, start, tag):
    """Treść elementu od pozycji za jego znacznikiem otwierającym, z zagnieżdżeniami tego samego znacznika."""
    depth, pos = 1, start
    pat = re.compile(rf"<(/?){tag}\b[^>]*>", re.I)
    while True:
        m = pat.search(html, pos)
        if not m:
            raise ValueError(f"brak </{tag}>")
        depth += -1 if m.group(1) else 1
        if depth == 0:
            return html[start:m.start()]
        pos = m.end()


def js_string(lit):
    q, body = lit[0], lit[1:-1]
    return re.sub(r"\\(.)", lambda m: {"n": "\n"}.get(m.group(1), m.group(1)), body) if q in "'\"" else body


def source_keys():
    """Klucz → tekst angielski ze strony; błędy przy różnych tekstach pod tym samym kluczem."""
    html = page_html()
    keys, errors = {}, []

    def add(k, en, where):
        if k in keys and keys[k] != en:
            errors.append(f"klucz {k}: różne teksty angielskie ({where}): {keys[k]!r} / {en!r}")
        keys.setdefault(k, en)

    for m in re.finditer(r"<(\w+)\b([^>]*)>", html):
        tag, attrs = m.group(1), m.group(2)
        a = dict(re.findall(r'([\w-]+)="([^"]*)"', attrs))
        if "data-i" in a:
            add(a["data-i"], inner_html(html, m.end(), tag).strip(), "HTML")
        if "data-i-ph" in a:
            add(a["data-i-ph"], a.get("placeholder", ""), "placeholder")
        if "data-i-title" in a:
            add(a["data-i-title"], a.get("title", ""), "title")
    lit = r"('(?:[^'\\]|\\.)*'|\"(?:[^\"\\]|\\.)*\")"
    for m in re.finditer(rf"\b(?:T|failMsg)\(\s*'([^']+)'\s*,\s*{lit}", html):
        add(m.group(1), js_string(m.group(2)), "skrypt")
    return keys, errors


def placeholders(s):
    return sorted(set(re.findall(r"\{(\w+)\}", s)))


def dictionaries():
    """Kod języka → (plik, słownik albo komunikat błędu)."""
    index = (RADIO / "i18n.h").read_text(encoding="utf-8")
    out = {}
    for code, var in re.findall(r'\{\s*"(\w+)"\s*,\s*(I18N_\w+)\s*\}', index):
        path = RADIO / f"i18n_{code}.h"
        if not path.exists():
            out[code] = (path, f"brak pliku {path.name}")
            continue
        t = path.read_text(encoding="utf-8")
        if f"{var}[]" not in t:
            out[code] = (path, f"w {path.name} nie ma tablicy {var}")
            continue
        try:
            out[code] = (path, json.loads(t[t.index('R"JSON(') + 7:t.index(')JSON"')]))
        except (ValueError, json.JSONDecodeError) as e:
            out[code] = (path, f"{path.name}: zły JSON: {e}")
    return out


def page_langs():
    m = re.search(r"const LANGS=(\[\[.*?\]\])", page_html())
    return re.findall(r"\['(\w+)'", m.group(1)) if m else []


def check():
    keys, errors = source_keys()
    dicts = dictionaries()
    langs = page_langs()
    for c in langs:
        if c != "en" and c not in dicts:
            errors.append(f"język {c} jest w LANGS strony, ale nie w radio/i18n.h")
    for c in dicts:
        if c not in langs:
            errors.append(f"język {c} jest w radio/i18n.h, ale nie w LANGS strony (web_page.h)")
    warnings = []
    for code, (path, d) in dicts.items():
        if isinstance(d, str):
            errors.append(d)
            continue
        missing = [k for k in keys if k not in d]
        extra = [k for k in d if k not in keys and k not in SPECIAL]
        if missing:
            errors.append(f"{path.name}: brak {len(missing)} kluczy: {', '.join(missing)}")
        if extra:
            warnings.append(f"{path.name}: klucze, których strona nie używa: {', '.join(extra)}")
        for k, v in d.items():
            if k in SPECIAL:
                continue
            if not isinstance(v, str):
                errors.append(f"{path.name}: {k} nie jest napisem")
            elif k in keys and placeholders(v) != placeholders(keys[k]):
                errors.append(f"{path.name}: {k}: zmienne {placeholders(v)} zamiast {placeholders(keys[k])}")
            elif k in LISTS and len(v.split(",")) != LISTS[k]:
                errors.append(f"{path.name}: {k}: lista ma mieć {LISTS[k]} pozycji")
        for k in ("_locale", "_dec", "_q"):
            if k not in d:
                warnings.append(f"{path.name}: brak {k} (zostanie wartość angielska)")
        if "{s}" not in d.get("_q", "{s}"):
            errors.append(f"{path.name}: _q musi zawierać {{s}}")
        for pair in d.get("_fwRe", []):
            try:
                re.compile(pair[0])
            except (re.error, IndexError, TypeError) as e:
                errors.append(f"{path.name}: _fwRe {pair!r}: {e}")
    for w in warnings:
        print("uwaga:", w)
    for e in errors:
        print("BŁĄD:", e)
    print(f"{len(keys)} kluczy na stronie, języki: {', '.join(langs)}")
    return 1 if errors else 0


def template():
    keys, _ = source_keys()
    out = {"_locale": "en-GB", "_dec": ".", "_q": "“{s}”"}
    out.update(keys)
    ref = dictionaries().get("pl", (None, {}))[1]
    if isinstance(ref, dict):
        out["_fw"] = {k: k for k in ref.get("_fw", {})}
        out["_fwRe"] = ref.get("_fwRe", [])
    print(json.dumps(out, ensure_ascii=False, indent=0))


def missing_keys(code):
    keys, _ = source_keys()
    d = dictionaries().get(code, (None, {}))[1]
    d = d if isinstance(d, dict) else {}
    print(json.dumps({k: v for k, v in keys.items() if k not in d}, ensure_ascii=False, indent=0))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    cmd = sys.argv[1] if len(sys.argv) > 1 else "check"
    if cmd == "check":
        sys.exit(check())
    if cmd == "template":
        template()
    elif cmd == "keys" and len(sys.argv) > 2:
        missing_keys(sys.argv[2])
    else:
        print(__doc__)
        sys.exit(2)
