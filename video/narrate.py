"""Lektor filmu: każda wypowiedź z script.json głosem z video/voice/narrator.wav (VoxCPM2, klon jak lektor-A2).

Użycie (python z venv VoxCPM2, patrz vox.py):
    narrate.py                 nagrywa brakujące i zmienione wypowiedzi, potem przygotowuje pliki do montażu
    narrate.py --redo id ...   nagrywa te wypowiedzi od nowa z innym ziarnem (dogrywka, gdy brzmią źle)
    narrate.py --status        tylko pokazuje, co jest nagrane, co zmienione, czego brakuje

Wypowiedzi rozpoznaje się po id, nie po kolejności: nową wstawia się w dowolne miejsce script.json,
a nagrywa się tylko ona. Zmiana tekstu („speech”, a bez niego „text”) albo głosu = nowe nagranie tej wypowiedzi.

Wyniki w video/work/narration/:
    raw/<id>.wav + raw/<id>.json   surowe nagranie z modelu (24 bit) i jego pomiary
    <id>.wav                       48 kHz mono, -20 LUFS, 0,35 s ciszy na końcu — do montażu
    timings.json                   czas każdej wypowiedzi w kolejności scenariusza
    _preview.wav, _preview.srt     cały lektor po kolei z przerwami, do odsłuchu i sprawdzenia
"""
import hashlib, json, sys, time, wave
from vox import *

OUT = WORK / "narration"
RAW = OUT / "raw"
GAP = 0.6  # przerwa między wypowiedziami w podglądzie (s)


def speech(seg):
    return seg.get("speech", seg["text"])


def voice():
    wav, txt = VOICE_DIR / "narrator.wav", VOICE_DIR / "narrator.txt"
    if not wav.exists():
        sys.exit("Brak lektora: najpierw voices.py, potem voices.py --pick <nazwa>")
    return wav, txt.read_text(encoding="utf-8").strip()


def take_hash(seg, voice_wav):
    h = hashlib.sha1()
    h.update(speech(seg).encode())
    h.update(voice_wav.read_bytes())
    h.update(f"{CFG}/{STEPS}".encode())
    return h.hexdigest()[:12]


def meta(i):
    p = RAW / f"{i}.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.exists() else None


def main(argv):
    script = json.loads((HERE / "script.json").read_text(encoding="utf-8"))
    ids = [s["id"] for s in script]
    dup = {i for i in ids if ids.count(i) > 1}
    if dup:
        sys.exit(f"Powtórzone id w script.json: {', '.join(sorted(dup))}")
    redo = set(argv[1:]) if argv[:1] == ["--redo"] else set()
    if redo - set(ids):
        sys.exit(f"Nie ma w scenariuszu: {', '.join(sorted(redo - set(ids)))}")
    voice_wav, voice_text = voice()

    todo = []
    for seg in script:
        m, h = meta(seg["id"]), take_hash(seg, voice_wav)
        state = "redo" if seg["id"] in redo else "new" if m is None else "changed" if m["hash"] != h else "ok"
        if state != "ok":
            todo.append((seg, h, state, m))
        if argv[:1] == ["--status"]:
            extra = f"{m['seconds']:.1f} s, take {m['take']}" + ("" if m["ok"] else ", NIE spełnia warunków") if m else ""
            print(f"{state:8} {seg['id']:24} {extra}")
    if argv[:1] == ["--status"]:
        print(f"{len(script)} wypowiedzi, do nagrania {len(todo)}")
        return

    if todo:
        import torch, soundfile as sf
        RAW.mkdir(parents=True, exist_ok=True)
        print(f"do nagrania {len(todo)} z {len(script)}", flush=True)
        model, sr = load_model()
        ref, _ = sf.read(str(voice_wav))
        # Tło nie może być wyraźnie gorsze niż we wzorcu głosu; dla czystego wzorca jak A2 to ok. -60 dB jak dawniej.
        bg_limit = max(-60.0, background_db(np.asarray(ref, dtype=np.float32), sr) + 8)
        print(f"próg tła {bg_limit:.1f} dB", flush=True)
        start = time.time()
        for n, (seg, h, state, m) in enumerate(todo, 1):
            take = (m["take"] + 1) if m and state == "redo" else 1
            best = None
            for attempt in range(1, 5 if state == "redo" else 4):
                seed = 1901 + 100 * attempt + 1000 * (take - 1)
                torch.manual_seed(seed)
                x = np.asarray(model.generate(text=speech(seg), reference_wav_path=str(voice_wav), prompt_wav_path=str(voice_wav),
                                              prompt_text=voice_text, cfg_value=CFG, inference_timesteps=STEPS))
                e, b = end_db(x, sr), background_db(x, sr)
                ok = e < -55 and b < bg_limit  # cicha końcówka (nic nie ucięte) i tło nie gorsze niż we wzorcu
                score = (not ok, e)
                if best is None or score < best[0]:
                    best = (score, x, seed, e, b, ok)
                if ok:
                    break
            _, x, seed, e, b, ok = best
            tmp = RAW / f"{seg['id']}.tmp.wav"
            sf.write(tmp, x, sr, subtype="PCM_24")
            tmp.replace(RAW / f"{seg['id']}.wav")
            (RAW / f"{seg['id']}.json").write_text(json.dumps(
                {"hash": h, "take": take, "seed": seed, "seconds": round(len(x) / sr, 2), "end_db": round(e, 1),
                 "background_db": round(b, 1), "ok": ok, "speech": speech(seg)}, indent=2, ensure_ascii=False), encoding="utf-8")
            (OUT / f"{seg['id']}.wav").unlink(missing_ok=True)
            print(f"[{n}/{len(todo)}] {seg['id']}: {len(x) / sr:.1f} s, koniec {e:.0f} dB, tło {b:.0f} dB, prób {attempt}"
                  f"{'' if ok else ' — NIE spełnia warunków, posłuchaj'}, łącznie {(time.time() - start) / 60:.0f} min", flush=True)

    prepare(script)


def prepare(script):
    """Pliki do montażu, czasy i podgląd całości."""
    timings, missing = {}, []
    for seg in script:
        i = seg["id"]
        raw, dst = RAW / f"{i}.wav", OUT / f"{i}.wav"
        if not raw.exists():
            missing.append(i)
            continue
        if not dst.exists() or dst.stat().st_mtime < raw.stat().st_mtime:
            master(raw, dst)
        with wave.open(str(dst)) as w:
            timings[i] = round(w.getnframes() / w.getframerate(), 3)
    (OUT / "timings.json").write_text(json.dumps(timings, indent=2), encoding="utf-8")
    if missing:
        print("brak nagrań:", ", ".join(missing))
        return

    # Podgląd: wszystkie wypowiedzi po kolei z przerwą GAP i napisy z pola „text”.
    frames, srt, t = [], [], 0.0
    silence = b"\0\0" * int(48000 * GAP)
    for n, seg in enumerate(script, 1):
        with wave.open(str(OUT / f"{seg['id']}.wav")) as w:
            frames.append(w.readframes(w.getnframes()))
        d = timings[seg["id"]] - 0.35
        srt.append(f"{n}\n{stamp(t)} --> {stamp(t + d)}\n{seg['text']}\n")
        t += timings[seg["id"]] + GAP
        frames.append(silence)
    with wave.open(str(OUT / "_preview.wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
        w.writeframes(b"".join(frames))
    (OUT / "_preview.srt").write_text("\n".join(srt), encoding="utf-8")
    print(f"{len(script)} wypowiedzi, sam lektor {sum(timings.values()) / 60:.1f} min, podgląd {t / 60:.1f} min: {OUT / '_preview.wav'}")


def stamp(s):
    ms = int(round(s * 1000))
    return f"{ms // 3600000:02}:{ms // 60000 % 60:02}:{ms // 1000 % 60:02},{ms % 1000:03}"


if __name__ == "__main__":
    main(sys.argv[1:])
