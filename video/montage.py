"""Montaż filmu: ujęcia z work/clips w kolejności scenariusza, pod każdym wypowiedź lektora.

Lektor zaczyna się LEAD sekund po początku ujęcia; ujęcie trwa co najmniej do końca wypowiedzi + TAIL.
Bez napisów. Wynik: work/radio-tutorial-en.mp4.
    python video/montage.py
"""
import json
import subprocess
from pathlib import Path

HERE = Path(__file__).parent
WORK = HERE / "work"
CLIPS, NARR, SEG = WORK / "clips", WORK / "narration", WORK / "segments"
OUT = WORK / "radio-tutorial-en.mp4"
LEAD, TAIL, FADE = 0.4, 0.15, 0.2

script = [json.loads(l.rstrip(",\n")) for l in (HERE / "script.json").open(encoding="utf-8") if l.strip().startswith("{")]
timings = json.loads((NARR / "timings.json").read_text(encoding="utf-8"))
SEG.mkdir(exist_ok=True)


def dur(f):
    return float(subprocess.check_output(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(f)]))


def run(args):
    subprocess.run(["ffmpeg", "-v", "error", "-y", *args], check=True)


parts, total = [], 0.0
for i, s in enumerate(script):
    id = s["id"]
    clip, wav, seg = CLIPS / f"{id}.mp4", NARR / f"{id}.wav", SEG / f"{i:02d}-{id}.mp4"
    d = max(dur(clip), timings[id] + LEAD + TAIL)
    # Animacja płytki ma własne przejścia; panel i telefon dostają krótkie wejście i wyjście z czerni.
    vf = "fps=30,scale=1920:1080,format=yuv420p,tpad=stop_mode=clone:stop_duration=5"
    if s["shot"] != "camera":
        vf += f",fade=t=in:st=0:d={FADE},fade=t=out:st={d - FADE:.3f}:d={FADE}"
    if i == 0:
        vf += ",fade=t=in:st=0:d=0.6"
    af = f"adelay={int(LEAD * 1000)}:all=1,apad,atrim=0:{d:.3f},aformat=sample_rates=48000:channel_layouts=stereo"
    if not seg.exists() or seg.stat().st_mtime < max(clip.stat().st_mtime, wav.stat().st_mtime):
        run(["-i", str(clip), "-i", str(wav), "-filter_complex", f"[0:v]{vf}[v];[1:a]{af}[a]", "-map", "[v]", "-map", "[a]",
             "-t", f"{d:.3f}", "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-r", "30",
             "-c:a", "aac", "-b:a", "160k", str(seg)])
    parts.append(seg)
    total += d

lst = SEG / "list.txt"
lst.write_text("".join(f"file '{p.name}'\n" for p in parts), encoding="utf-8")
run(["-f", "concat", "-safe", "0", "-i", str(lst), "-c", "copy", "-movflags", "+faststart", str(OUT)])
print(f"{len(parts)} ujęć, {total / 60:.2f} min (plik {dur(OUT) / 60:.2f} min): {OUT}")
