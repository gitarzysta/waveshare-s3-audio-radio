"""Sprawdzenie, czy lektor powiedział to, co w scenariuszu: Whisper large-v3-turbo rozpoznaje każdą wypowiedź
i porównuje słowa z „text” i z „speech”. Jak sprawdz_slowa.py przy filmach UIAutomationTool.

Użycie: & "$env:VOXCPM_DIR\\venv\\Scripts\\python.exe" video\\check_words.py
Wynik:  video/work/narration/words.json; wypisuje tylko wypowiedzi z różnicami wobec obu wersji tekstu.
        Nagranie już sprawdzone (ten sam hash i take w raw/<id>.json) jest pomijane.
"""
import difflib, re
from vox import *

NARR = WORK / "narration"
MODEL = VOXCPM_DIR.parent / "whisper-large-v3-turbo"
NUM = {"0": "zero", "1": "one", "2": "two", "3": "three", "4": "four", "5": "five", "6": "six", "7": "seven", "8": "eight",
       "9": "nine", "10": "ten", "15": "fifteen", "30": "thirty", "60": "sixty", "90": "ninety", "99": "ninety nine"}


def words(t):
    t = t.lower().replace("-", " ").replace("’", "'")
    return [NUM.get(w, w) for w in re.findall(r"[\w']+", t)]


def diff(want, got):
    a, b = words(want), words(got)
    return [(" ".join(a[i:j]), " ".join(b[k:l])) for op, i, j, k, l in
            difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes() if op != "equal"]


def main():
    import librosa, soundfile as sf, torch
    from transformers import WhisperForConditionalGeneration, WhisperProcessor
    script = json.loads((HERE / "script.json").read_text(encoding="utf-8"))
    out_path = NARR / "words.json"
    result = json.loads(out_path.read_text(encoding="utf-8")) if out_path.exists() else {}
    dev = "cuda" if torch.cuda.is_available() else "cpu"
    proc = WhisperProcessor.from_pretrained(str(MODEL))
    model = WhisperForConditionalGeneration.from_pretrained(str(MODEL), dtype=torch.float16 if dev == "cuda" else torch.float32).to(dev).eval()
    bad = 0
    for seg in script:
        i = seg["id"]
        mp = NARR / "raw" / f"{i}.json"
        if not mp.exists():
            print(f"{i}: brak nagrania")
            continue
        m = json.loads(mp.read_text(encoding="utf-8"))
        h = f"{m['hash']}/{m['take']}"  # nowy take (--redo) ma ten sam hash tekstu
        if result.get(i, {}).get("hash") != h:
            x, sr = sf.read(NARR / "raw" / f"{i}.wav", dtype="float32")
            feats = proc(librosa.resample(x, orig_sr=sr, target_sr=16000), sampling_rate=16000, return_tensors="pt")
            with torch.no_grad():
                ids = model.generate(feats.input_features.to(dev, model.dtype), language="en", task="transcribe", max_new_tokens=200)
            heard = proc.batch_decode(ids, skip_special_tokens=True)[0].strip()
            result[i] = {"hash": h, "heard": heard}
        r = result[i]
        r["vs_text"] = diff(seg["text"], r["heard"])
        r["vs_speech"] = diff(seg.get("speech", seg["text"]), r["heard"])
        if r["vs_text"] and r["vs_speech"]:
            bad += 1
            best = min(r["vs_text"], r["vs_speech"], key=len)
            print(f"{i}: {best}\n    słychać: {r['heard']}", flush=True)
        out_path.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"sprawdzone {len(script)}, z różnicami {bad}")


if __name__ == "__main__":
    main()
