"""Tabela stref czasowych dla radia: radio/timezones.h (nie edytuj go ręcznie).

Radio ustawia strefę przez configTzTime(), a ta chce reguły POSIX (np. "CET-1CEST,M3.5.0,M10.5.0/3"),
nie nazwy IANA ("Europe/Warsaw"). Przeglądarka i usługa geolokalizacji podają nazwę IANA, więc
radio trzyma tabelę nazwa → reguła. Reguła to ostatni wiersz pliku TZif z bazy tzdata
(/usr/share/zoneinfo); strefy z zone.tab (po jednej na region kraju) plus UTC.

Format (jeden napis w PROGMEM, wiersze rozdzielone \\n, pola tabulatorem):
    Europe/Warsaw<TAB>CET-1CEST,M3.5.0,M10.5.0/3
    Europe/Kiev<TAB>=Europe/Kyiv        stara nazwa (przeglądarki z ICU wciąż je podają)

Użycie:
    python tools/gen_timezones.py [--zoneinfo /usr/share/zoneinfo] [--out radio/timezones.h]
"""

import argparse
import os
import sys

# Stare nazwy, które przeglądarki (ICU) i usługi geolokalizacji wciąż zwracają. Debian nie instaluje
# już dowiązań z pliku "backward" (są w tzdata-legacy), więc lista jest tutaj.
ALIASES = {
    "America/Buenos_Aires": "America/Argentina/Buenos_Aires",
    "America/Catamarca": "America/Argentina/Catamarca",
    "America/Cordoba": "America/Argentina/Cordoba",
    "America/Godthab": "America/Nuuk",
    "America/Indianapolis": "America/Indiana/Indianapolis",
    "America/Louisville": "America/Kentucky/Louisville",
    "America/Mendoza": "America/Argentina/Mendoza",
    "Asia/Calcutta": "Asia/Kolkata",
    "Asia/Katmandu": "Asia/Kathmandu",
    "Asia/Rangoon": "Asia/Yangon",
    "Asia/Saigon": "Asia/Ho_Chi_Minh",
    "Atlantic/Faeroe": "Atlantic/Faroe",
    "Europe/Kiev": "Europe/Kyiv",
    "Etc/UTC": "UTC",
    "Etc/GMT": "UTC",
    "GMT": "UTC",
    "Pacific/Ponape": "Pacific/Pohnpei",
    "Pacific/Truk": "Pacific/Chuuk",
}


def posix_rule(path):
    """Ostatni wiersz pliku TZif w wersji ≥ 2: reguła POSIX na czas po ostatnim przejściu."""
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(b"TZif") or data[4:5] < b"2" or not data.endswith(b"\n"):
        return None
    rule = data[data.rindex(b"\n", 0, len(data) - 1) + 1 : -1].decode("ascii")
    return rule or None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--zoneinfo", default="/usr/share/zoneinfo")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "radio", "timezones.h"))
    args = ap.parse_args()

    names = {"UTC"}
    with open(os.path.join(args.zoneinfo, "zone.tab"), encoding="utf-8") as f:
        for line in f:
            if line.strip() and not line.startswith("#"):
                names.add(line.split("\t")[2].strip())

    rows, skipped = [], []
    for name in sorted(names):
        rule = posix_rule(os.path.join(args.zoneinfo, name))
        if rule:
            rows.append(f"{name}\t{rule}")
        else:
            skipped.append(name)
    zones = len(rows)
    known = {r.split("\t")[0] for r in rows}
    rows += [f"{a}\t={c}" for a, c in sorted(ALIASES.items()) if c in known and a not in known]

    version = "?"
    zi = os.path.join(args.zoneinfo, "tzdata.zi")
    if os.path.exists(zi):
        with open(zi, encoding="utf-8") as f:
            version = f.readline().split()[-1]  # "# version 2026e"

    text = "".join(r + "\n" for r in rows)
    out = [
        "// Wygenerowane przez tools/gen_timezones.py, nie edytuj ręcznie.",
        f"// Źródło: tzdata {version}, {zones} stref (zone.tab i UTC) i {len(rows) - zones} starych nazw.",
        "// Wiersz: nazwa IANA <TAB> reguła POSIX albo =nazwa (stara nazwa strefy).",
        "#pragma once",
        "#include <pgmspace.h>",
        "",
        "static const char TIMEZONES[] PROGMEM =",
    ]
    out += [f'    "{r.replace(chr(9), chr(92) + "t")}\\n"' for r in rows]
    out[-1] += ";"
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print(f"{len(rows)} wierszy, {len(text)} bajtów -> {args.out}")
    if skipped:
        print("bez reguły POSIX (pominięte):", ", ".join(skipped), file=sys.stderr)


if __name__ == "__main__":
    main()
