"""Wspólne dla voices.py i narrate.py: model VoxCPM2, pomiary nagrań, ffmpeg.

Model i venv są te same co przy filmach UIAutomationTool (lektor-A2). Katalog z modelem: zmienna VOXCPM_DIR,
domyślnie D:/c#/Prywatne/UIAutomationTool-film/narzedzia/voxcpm2. Skrypty uruchamia python z tego venv:
    & "$env:VOXCPM_DIR\\venv\\Scripts\\python.exe" video\\narrate.py
"""
import json, os, subprocess, sys
from pathlib import Path

os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"
sys.stdout.reconfigure(encoding="utf-8")
import numpy as np

HERE = Path(__file__).resolve().parent
WORK = HERE / "work"
VOICE_DIR = HERE / "voice"
VOXCPM_DIR = Path(os.environ.get("VOXCPM_DIR", r"D:/c#/Prywatne/UIAutomationTool-film/narzedzia/voxcpm2"))

# Zdanie, które czyta każdy kandydat na głos; potem jest tekstem wzorca (prompt_text) przy klonowaniu.
REFERENCE_TEXT = ("Hello. In this video I'll show you how to set up the radio. First we connect it to Wi-Fi, "
                  "then we look at the buttons. Finally, we go through the web panel.")
# Tak jak przy lektorze A2: opis studyjny, bez tła.
STUDIO = ", recorded in a soundproof studio, dry close-mic sound, completely silent background, no noise"

CFG = 2.0
STEPS = 20


def load_model():
    from voxcpm import VoxCPM
    model = VoxCPM.from_pretrained(str(VOXCPM_DIR / "model"), load_denoiser=False, optimize=False)
    return model, model.tts_model.sample_rate


def end_db(x, sr):
    """Poziom ostatnich 50 ms; głośna końcówka = możliwe ucięte słowo."""
    return float(20 * np.log10(np.sqrt(np.mean(x[-int(sr * 0.05):] ** 2)) + 1e-9))


def background_db(x, sr):
    """Tło w przerwach względem mowy (dB); im niżej, tym czyściej. Jak szum() w powtorz.py."""
    n = int(sr * 0.04)
    X = np.array([x[i:i + n] for i in range(0, len(x) - n, n // 2)])
    e = 10 * np.log10((X ** 2).mean(1) + 1e-14)
    z = e > -85
    if not z.any():
        return -120.0
    return float(np.percentile(e[z], 8) - np.percentile(e, 90))


def loudness(path):
    """Zintegrowana głośność i szczyt (ffmpeg loudnorm, pierwszy przebieg)."""
    m = subprocess.run(["ffmpeg", "-hide_banner", "-nostdin", "-i", str(path), "-af", "loudnorm=I=-20:TP=-3:print_format=json",
                        "-f", "null", "-"], check=True, capture_output=True).stderr.decode("utf-8", "replace")
    j = json.loads(m[m.rindex("{"):m.rindex("}") + 1])
    return float(j["input_i"]), float(j["input_tp"])


def master(src, dst, pad=0.35):
    """48 kHz mono 16 bit, stałe wzmocnienie do -20 LUFS (szczyt najwyżej -2 dB), cisza na końcu. Jak przygotuj.py."""
    i, tp = loudness(src)
    gain = min(-20 - i, -2 - tp)
    subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y", "-i", str(src), "-af", f"volume={gain:.2f}dB,apad=pad_dur={pad}",
                    "-ar", "48000", "-ac", "1", "-c:a", "pcm_s16le", str(dst)], check=True)


def mp3_bytes(path):
    return subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", str(path), "-ac", "1", "-b:a", "96k", "-f", "mp3", "-"],
                          check=True, capture_output=True).stdout
