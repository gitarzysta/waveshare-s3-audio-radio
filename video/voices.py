"""Kandydaci na angielskiego lektora (VoxCPM2) i strona do porównania.

Jak przy lektorze A2 w filmach UIAutomationTool: głos z opisu (voice design), kilka ziaren, wybór najczystszego tła,
a potem każdy wybrany czyta dwa zdania ze scenariusza, już jako klon (tak powstanie cały film).
Dodatkowo „A2-EN”: sam głos A2 (polski) czytający po angielsku.

Użycie:  & "$env:VOXCPM_DIR\\venv\\Scripts\\python.exe" video\\voices.py
Wynik:   video/work/voices/*.wav i video/work/voices/porownanie.html
Wybór:   video/voices.py --pick <nazwa>, np. --pick US-F2  -> video/voice/narrator.wav + narrator.txt
"""
import base64, html, json, shutil, sys
from vox import *

OUT = WORK / "voices"
A2 = VOXCPM_DIR / "glos" / "lektor-A2.wav"

DESIGN = {
    "US-F": "American woman, around 30, friendly and clear voice, natural lively intonation",
    "UK-F": "British woman, around 35, warm professional voice-over, calm and precise articulation",
    "US-M": "American man, around 40, warm clear voice, e-learning course narrator",
    "UK-M": "British man, around 30, friendly natural voice, precise articulation",
}
SEEDS = (1, 2, 3)
TRY_LINES = ("intro-hook", "key-sleep-timer")


def pick(name):
    src = OUT / f"{name}.wav"
    if not src.exists():
        sys.exit(f"brak {src}")
    VOICE_DIR.mkdir(exist_ok=True)
    shutil.copyfile(src, VOICE_DIR / "narrator.wav")
    (VOICE_DIR / "narrator.txt").write_text(REFERENCE_TEXT + "\n", encoding="utf-8")
    (VOICE_DIR / "narrator.json").write_text(json.dumps({"candidate": name, "description": describe(name)}, indent=2), encoding="utf-8")
    print(f"lektor: {name} -> {VOICE_DIR / 'narrator.wav'}")


def describe(name):
    if name.startswith("A2en"):
        return "głos A2 z filmów UIAutomationTool (polski wzorzec) czytający po angielsku"
    return DESIGN[name.rstrip("0123456789")] + STUDIO


def main():
    import torch, soundfile as sf
    OUT.mkdir(parents=True, exist_ok=True)
    script = {s["id"]: s.get("speech", s["text"]) for s in json.loads((HERE / "script.json").read_text(encoding="utf-8"))}
    model, sr = load_model()
    noise = {}

    def gen(path, seed, **kw):
        torch.manual_seed(seed)
        x = np.asarray(model.generate(cfg_value=CFG, inference_timesteps=STEPS, **kw))
        sf.write(path, x, sr, subtype="PCM_24")
        return x

    # Głosy z opisu.
    for k, d in DESIGN.items():
        for s in SEEDS:
            p = OUT / f"{k}{s}.wav"
            x = gen(p, 300 + s, text=f"({d}{STUDIO}){REFERENCE_TEXT}")
            noise[f"{k}{s}"] = background_db(x, sr)
            print(f"{k}{s}: {len(x) / sr:.1f} s, tło {noise[f'{k}{s}']:.1f} dB", flush=True)
    # A2 po angielsku: sama barwa z wzorca (reference), bez polskiego tekstu wzorca, żeby nie przejmował akcentu.
    for s in (1, 2):
        p = OUT / f"A2en{s}.wav"
        x = gen(p, 300 + s, text=REFERENCE_TEXT, reference_wav_path=str(A2))
        noise[f"A2en{s}"] = background_db(x, sr)
        print(f"A2en{s}: {len(x) / sr:.1f} s, tło {noise[f'A2en{s}']:.1f} dB", flush=True)

    best = [min((n for n in noise if n.rstrip("0123456789") == k), key=noise.get) for k in DESIGN]
    best.append(min((n for n in noise if n.startswith("A2en")), key=noise.get))
    print("najczystsze:", best, flush=True)

    # Wybrane czytają zdania ze scenariusza jako klon, dokładnie tak jak narrate.py.
    for name in best:
        ref = str(OUT / f"{name}.wav")
        for line in TRY_LINES:
            x = gen(OUT / f"{name}_{line}.wav", 2001, text=script[line], reference_wav_path=ref, prompt_wav_path=ref,
                    prompt_text=REFERENCE_TEXT)
            print(f"{name}_{line}: {len(x) / sr:.1f} s, koniec {end_db(x, sr):.0f} dB, tło {background_db(x, sr):.1f} dB", flush=True)

    json.dump({"noise": noise, "best": best}, open(OUT / "pomiar.json", "w"), indent=2)
    page(best, noise)


def audio_tag(path):
    return f'<audio controls preload="none" src="data:audio/mpeg;base64,{base64.b64encode(mp3_bytes(path)).decode()}"></audio>'


def page(best, noise):
    rows = []
    for name in best:
        rows.append(f"<h2>{html.escape(name)}</h2><p class=d>{html.escape(describe(name))}<br>tło {noise[name]:.1f} dB "
                    f"&nbsp;·&nbsp; wybór: <code>video\\voices.py --pick {html.escape(name)}</code></p>")
        rows.append(f"<p>Wzorzec: {audio_tag(OUT / f'{name}.wav')}</p>")
        for line in TRY_LINES:
            rows.append(f"<p>{html.escape(line)}: {audio_tag(OUT / f'{name}_{line}.wav')}</p>")
    others = [n for n in noise if n not in best]
    rows.append("<h2>Pozostałe ziarna</h2>" + "".join(f"<p>{n} (tło {noise[n]:.1f} dB): {audio_tag(OUT / f'{n}.wav')}</p>" for n in others))
    (OUT / "porownanie.html").write_text(
        "<!DOCTYPE html><meta charset=utf-8><title>Lektor EN — kandydaci</title><style>body{font:16px system-ui;max-width:760px;"
        "margin:2em auto;padding:0 1em}h2{margin:1.6em 0 .2em}.d{color:#555;margin:.2em 0 .6em}audio{vertical-align:middle;height:32px}"
        "</style><h1>Lektor EN — kandydaci (VoxCPM2)</h1><p>Wzorzec czyta zdanie referencyjne; dwa kolejne nagrania to zdania ze "
        "scenariusza czytane już jako klon — tak zabrzmi cały film.</p>" + "".join(rows), encoding="utf-8")
    print("strona:", OUT / "porownanie.html", flush=True)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--pick":
        pick(sys.argv[2])
    else:
        main()
