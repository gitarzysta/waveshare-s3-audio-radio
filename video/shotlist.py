"""Lista ujęć do nagrania z script.json: co pokazać, co mówi lektor i jak długo (gdy lektor jest już nagrany).

Użycie: python video/shotlist.py   ->  video/shotlist.md
Nie potrzebuje modelu ani venv; czasy bierze z video/work/narration/timings.json, jeśli jest.
"""
import json, sys
from pathlib import Path

sys.stdout.reconfigure(encoding="utf-8")
HERE = Path(__file__).resolve().parent
KIND = {"camera": "🎥 kamera", "screen": "🖥️ ekran", "phone": "📱 telefon"}

script = json.loads((HERE / "script.json").read_text(encoding="utf-8"))
tp = HERE / "work" / "narration" / "timings.json"
timings = json.loads(tp.read_text(encoding="utf-8")) if tp.exists() else {}

lines = ["# Film instruktażowy (EN) — lista ujęć", "",
         "Wygenerowane z `script.json` przez `shotlist.py`; nie edytuj ręcznie. "
         "Czas = długość wypowiedzi lektora, ujęcie powinno być co najmniej tak długie.", ""]
total = 0.0
for seg in script:
    t = timings.get(seg["id"])
    total += t or 0
    lines += [f"### `{seg['id']}` — {KIND.get(seg['shot'], seg['shot'])}" + (f" — {t:.1f} s" if t else ""), "",
              f"**Pokaż:** {seg['show']}", "", f"> {seg['text']}", ""]
if timings:
    lines.insert(4, f"Razem lektor: {total / 60:.1f} min w {len(script)} wypowiedziach.\n")
(HERE / "shotlist.md").write_text("\n".join(lines), encoding="utf-8")
print(f"{len(script)} ujęć -> {HERE / 'shotlist.md'}")
