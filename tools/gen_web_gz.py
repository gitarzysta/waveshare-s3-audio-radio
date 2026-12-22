"""Skompresowane teksty strony dla radia: radio/web_gz.h (plik roboczy, nie ma go w repozytorium).

Strona (radio/web_page.h), słowniki tłumaczeń (radio/i18n_<kod>.h) i tabela stref czasowych
(radio/timezones.h) są źródłem do edycji, ale do programu trafiają spakowane gzipem: radio
wysyła je przeglądarce tak, jak są (Content-Encoding: gzip), a klientowi bez gzip rozpakowuje
je w locie funkcją z ROM układu (radio/webgz.cpp). Program jest przez to mniejszy o ok. 88 KB.

Build ESP-IDF uruchamia ten skrypt sam (idf/main/CMakeLists.txt). Przed arduino-cli:
    python tools/gen_web_gz.py

Plik jest powtarzalny (gzip bez nazwy pliku i z czasem 0) i zapisywany tylko, gdy treść się zmienia.
"""

import ast
import gzip
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RADIO = ROOT / "radio"
OUT = RADIO / "web_gz.h"


def raw_string(path: Path, name: str) -> bytes:
    """Treść R"TAG(...)TAG" przypisana do zmiennej name."""
    text = path.read_text(encoding="utf-8")
    m = re.search(r"\b" + re.escape(name) + r'\[\]\s*PROGMEM\s*=\s*R"(\w*)\(', text)
    if not m:
        sys.exit(f"{path.name}: nie ma {name}")
    end = text.find(")" + m.group(1) + '"', m.end())
    if end < 0:
        sys.exit(f"{path.name}: {name} bez końca napisu")
    return text[m.end():end].encode("utf-8")


def string_literals(path: Path, name: str) -> bytes:
    """Treść zmiennej złożonej ze zwykłych napisów C ("..." "..." ...;)."""
    text = path.read_text(encoding="utf-8")
    m = re.search(r"\b" + re.escape(name) + r"\[\]\s*PROGMEM\s*=", text)
    if not m:
        sys.exit(f"{path.name}: nie ma {name}")
    body = text[m.end():text.index(";", m.end())]
    return "".join(ast.literal_eval(s) for s in re.findall(r'"(?:[^"\\]|\\.)*"', body)).encode("utf-8")


def sources() -> list[tuple[str, bytes]]:
    assets = [("INDEX_HTML", raw_string(RADIO / "web_page.h", "INDEX_HTML"))]
    for f in sorted(RADIO.glob("i18n_*.h")):
        var = "I18N_" + f.stem[len("i18n_"):].upper()
        assets.append((var, raw_string(f, var)))
    assets.append(("TIMEZONES", string_literals(RADIO / "timezones.h", "TIMEZONES")))
    return assets


def render(assets: list[tuple[str, bytes]]) -> str:
    out = [
        "// Wygenerowane przez tools/gen_web_gz.py z web_page.h, i18n_*.h i timezones.h; nie edytuj, nie dodawaj do git.",
        "#pragma once",
        '#include "webgz.h"',
        "",
    ]
    for name, data in assets:
        gz = gzip.compress(data, compresslevel=9, mtime=0)
        out.append(f"// {name}: {len(data)} B, spakowane {len(gz)} B")
        out.append(f"static const uint8_t {name}_GZ[] = {{")
        for i in range(0, len(gz), 20):
            out.append("    " + ",".join(str(b) for b in gz[i:i + 20]) + ",")
        out.append("};")
        out.append(f"static const webgz::Asset {name} = {{{name}_GZ, sizeof({name}_GZ), {len(data)}}};")
        out.append("")
    return "\n".join(out)


def main() -> int:
    assets = sources()
    text = render(assets)
    # bez zmian = bez zapisu, żeby build nie kompilował od nowa plików, które go dołączają
    if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
        OUT.write_text(text, encoding="utf-8", newline="\n")
    for name, data in assets:
        print(f"{name}: {len(data)} B -> {len(gzip.compress(data, 9, mtime=0))} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
