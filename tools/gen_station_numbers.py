"""Generuje nagrania liczebników 1..N (krótkie MP3) dla zapowiedzi numeru stacji.

Dwa wyjścia, do wyboru (co najmniej jedno):
  --header <plik.h>  nagłówek C z nagrania wkompilowanymi w firmware (komplet domyślny, offline).
  --pack   <plik.bin> binarna paczka do pobrania na FFat (inne języki, wariant B).

MP3, a nie Ogg Opus: ESP32-audioI2S 4.0.0 przy każdym pliku Ogg mniejszym niż 64 KB czeka 3 s
w getLastGranulePosition() (próbuje przeczytać ostatnie 64 KB z limitem 3000 ms).
Bez ramki Xing/Info: ta sama biblioteka liczy z niej czas trwania w pełnych sekundach i dzieli
przez niego, więc plik krótszy niż 1 s kończy się dzieleniem przez zero.

Synteza lokalna (Piper), bez usług w chmurze. Wymaga: piper-tts, soundfile, numpy, scipy
oraz modelu głosu Pipera w danym języku (np. pl_PL-gosia-medium.onnx albo en_US-lessac-medium.onnx
z huggingface.co/rhasspy/piper-voices).

    python tools/gen_station_numbers.py <model.onnx> --lang en --header radio/station_numbers.h
    python tools/gen_station_numbers.py <model.onnx> --lang en --pack firmware/numbers/numbers-en.bin
    python tools/gen_station_numbers.py <model.onnx> --lang pl --pack firmware/numbers/numbers-pl.bin

Format paczki (little-endian): "SNP1", format (u16=1), count (u16),
count×{len (u32), ms (u16)}, dalej count klipów MP3 po kolei (bez ID3, z wyzerowaną ramką Xing).
Za nimi dodatek z nagraniem „zero” (radio mówi nim liczby cyfra po cyfrze, np. koniec adresu IP):
"ZERO", len (u32), ms (u16), klip MP3. Wersje radia sprzed dodatku czytają tylko count klipów
i reszty pliku nie ruszają, więc numery stacji zostają dla nich bez zmian.

--keep zostawia nagrania, które już są w paczce (--pack), bajt w bajt i dogrywa tylko brakujące
(np. samo „zero”): kolejna synteza tego samego tekstu daje inne bajty, a pliki są w repozytorium.
"""

import argparse
import io
import os
import struct
import sys
import zlib

try:  # polskie znaki w komunikatach działają też na konsoli Windows (cp1252)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

import numpy as np
import soundfile as sf
from piper import PiperVoice
from scipy.signal import resample_poly

OUT_RATE = 16000  # MPEG-2 Layer III; do mowy wystarczy 16 kHz
MP3_QUALITY = 0.3  # compression_level w libsndfile: 0 = najlepsza jakość, 1 = najmniejszy plik
PACK_MAGIC = b"SNP1"
PACK_FORMAT = 1

# Tablice liczebników: [jednostki 0..9], [nastki 10..19], [dziesiątki 0,10,20..90].
WORDS = {
    "pl": {
        "zero": "zero",
        "units": ["", "jeden", "dwa", "trzy", "cztery", "pięć", "sześć", "siedem", "osiem", "dziewięć"],
        "teens": ["dziesięć", "jedenaście", "dwanaście", "trzynaście", "czternaście", "piętnaście",
                  "szesnaście", "siedemnaście", "osiemnaście", "dziewiętnaście"],
        "tens": ["", "", "dwadzieścia", "trzydzieści", "czterdzieści", "pięćdziesiąt",
                 "sześćdziesiąt", "siedemdziesiąt", "osiemdziesiąt", "dziewięćdziesiąt"],
    },
    "en": {
        "zero": "zero",
        "units": ["", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"],
        "teens": ["ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen",
                  "sixteen", "seventeen", "eighteen", "nineteen"],
        "tens": ["", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"],
    },
}


def number_words(w: dict, n: int) -> str:
    if n < 10:
        return w["units"][n]
    if n < 20:
        return w["teens"][n - 10]
    tens, units = divmod(n, 10)
    return f"{w['tens'][tens]} {w['units'][units]}".strip()


def synthesize(voice: PiperVoice, text: str) -> tuple[np.ndarray, int]:
    chunks = list(voice.synthesize(text))
    audio = np.concatenate([c.audio_int16_array for c in chunks]).astype(np.float32) / 32768
    return audio, chunks[0].sample_rate


def prepare(audio: np.ndarray, rate: int) -> np.ndarray:
    # obcięcie ciszy, zmiana częstotliwości, normalizacja do -1 dBFS i krótkie marginesy
    loud = np.flatnonzero(np.abs(audio) > 0.02)
    if loud.size:
        audio = audio[max(0, loud[0] - rate // 50): loud[-1] + rate // 20]
    g = np.gcd(OUT_RATE, rate)
    audio = resample_poly(audio, OUT_RATE // g, rate // g)
    audio *= 0.89 / max(1e-6, np.max(np.abs(audio)))
    pad = np.zeros(OUT_RATE // 20, dtype=np.float32)
    return np.concatenate([pad, audio, pad])


MP3_BITRATES = {  # kb/s dla Layer III: MPEG-1 oraz MPEG-2/2.5
    3: [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320],
    2: [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160],
}
MP3_RATES = {3: [44100, 48000, 32000], 2: [22050, 24000, 16000], 0: [11025, 12000, 8000]}


def strip_xing_frame(data: bytes) -> bytes:
    """Usuwa pierwszą ramkę, jeśli to ramka metadanych Xing/Info (bez dźwięku)."""
    hdr = int.from_bytes(data[:4], "big")
    if hdr & 0xFFE00000 != 0xFFE00000:
        raise ValueError("MP3 nie zaczyna się od ramki")
    version = (hdr >> 19) & 3
    bitrate = MP3_BITRATES[3 if version == 3 else 2][(hdr >> 12) & 0xF] * 1000
    rate = MP3_RATES[version][(hdr >> 10) & 3]
    padding = (hdr >> 9) & 1
    frame_len = (144 if version == 3 else 72) * bitrate // rate + padding
    first = data[:frame_len]
    if b"Xing" in first or b"Info" in first:
        return data[frame_len:]
    return data


def encode_mp3(audio: np.ndarray) -> bytes:
    buf = io.BytesIO()
    sf.write(buf, audio, OUT_RATE, format="MP3", subtype="MPEG_LAYER_III", compression_level=MP3_QUALITY)
    return strip_xing_frame(buf.getvalue())


def c_array(name: str, data: bytes) -> str:
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 20]) for i in range(0, len(data), 20)]
    return f"static const uint8_t {name}[] = {{\n  " + ",\n  ".join(rows) + "\n};\n"


def write_header(path: str, lang: str, clips: list[bytes], durations: list[int], zero: tuple[bytes, int],
                 crc: int) -> None:
    count = len(clips)
    parts = [
        "#pragma once\n",
        "// Wygenerowane przez tools/gen_station_numbers.py — nie edytuj ręcznie.\n",
        f"// Liczebniki 1..{count} w języku „{lang}” (Piper, MP3 {OUT_RATE // 1000} kHz mono), "
        f"razem {sum(map(len, clips))} B.\n\n",
        "#include <stdint.h>\n#include <stddef.h>\n\n",
    ]
    parts += [c_array(f"STATION_NUMBER_{n}", c) + "\n" for n, c in enumerate(clips, 1)]
    parts.append("struct NumberClip {\n  const uint8_t* data;\n  size_t len;\n  uint16_t ms;  // długość nagrania\n};\n\n")
    parts.append("// Indeks 0 = „jeden”.\nstatic const NumberClip STATION_NUMBER_CLIPS[] = {\n")
    parts += [f"  {{STATION_NUMBER_{n}, sizeof(STATION_NUMBER_{n}), {d}}},\n"
              for n, d in zip(range(1, count + 1), durations)]
    parts.append("};\n\n")
    parts.append("// „Zero”: do liczb mówionych cyfra po cyfrze, poza numerami stacji.\n")
    parts.append(c_array("STATION_NUMBER_0", zero[0]))
    parts.append(f"static const NumberClip STATION_NUMBER_ZERO = {{STATION_NUMBER_0, sizeof(STATION_NUMBER_0), {zero[1]}}};\n\n")
    parts.append(f"constexpr int STATION_NUMBER_COUNT = {count};\n")
    parts.append(f'constexpr const char* STATION_NUMBER_LANG = "{lang}";\n')
    parts.append('constexpr const char* STATION_NUMBER_EXT = ".mp3";\n')
    parts.append(f"constexpr uint32_t STATION_NUMBER_CLIPS_CRC = 0x{crc:08x};\n")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(parts))
    print(f"zapisano {path}, razem {sum(map(len, clips)) + len(zero[0])} B")


ZERO_TAG = b"ZERO"


def write_pack(path: str, clips: list[bytes], durations: list[int], zero: tuple[bytes, int]) -> None:
    count = len(clips)
    out = bytearray(PACK_MAGIC)
    out += struct.pack("<HH", PACK_FORMAT, count)
    for c, d in zip(clips, durations):
        out += struct.pack("<IH", len(c), d)
    for c in clips:
        out += c
    out += ZERO_TAG + struct.pack("<IH", len(zero[0]), zero[1]) + zero[0]
    with open(path, "wb") as f:
        f.write(out)
    print(f"zapisano {path}, {len(out)} B")


def read_pack(path: str) -> tuple[list[bytes], list[int], tuple[bytes, int] | None]:
    """Nagrania z istniejącej paczki: (klipy, długości, zero albo None)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != PACK_MAGIC or struct.unpack_from("<H", data, 4)[0] != PACK_FORMAT:
        raise ValueError(f"{path}: to nie jest paczka SNP w formacie {PACK_FORMAT}")
    count = struct.unpack_from("<H", data, 6)[0]
    entries = [struct.unpack_from("<IH", data, 8 + i * 6) for i in range(count)]
    pos = 8 + count * 6
    clips = []
    for length, _ in entries:
        clips.append(data[pos:pos + length])
        pos += length
    zero = None
    if data[pos:pos + 4] == ZERO_TAG:
        length, ms = struct.unpack_from("<IH", data, pos + 4)
        zero = (data[pos + 10:pos + 10 + length], ms)
    return clips, [ms for _, ms in entries], zero


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("model")
    ap.add_argument("--lang", choices=sorted(WORDS), required=True)
    ap.add_argument("--header", help="ścieżka nagłówka C (komplet wkompilowany)")
    ap.add_argument("--pack", help="ścieżka paczki binarnej (do pobrania na FFat)")
    ap.add_argument("--count", type=int, default=40)
    ap.add_argument("--keep", action="store_true",
                    help="zostaw nagrania, które już są w paczce (--pack), dograj tylko brakujące")
    args = ap.parse_args()
    if not args.header and not args.pack:
        ap.error("podaj --header, --pack albo oba")

    words = WORDS[args.lang]
    voice = PiperVoice.load(args.model)

    def record(text: str) -> tuple[bytes, int]:
        audio = prepare(*synthesize(voice, text))
        return encode_mp3(audio), round(len(audio) * 1000 / OUT_RATE)

    clips, durations, zero = [], [], None
    if args.keep and args.pack and os.path.exists(args.pack):
        clips, durations, zero = read_pack(args.pack)
        clips, durations = clips[:args.count], durations[:args.count]
        print(f"z paczki {args.pack}: {len(clips)} nagrań{', zero' if zero else ''}")
    for n in range(len(clips) + 1, args.count + 1):
        text = number_words(words, n)
        clip, ms = record(text)
        clips.append(clip)
        durations.append(ms)
        print(f"{n:2} {text:24} {len(clip)} B, {ms} ms")
    if zero is None:
        zero = record(words["zero"])
        print(f" 0 {words['zero']:24} {len(zero[0])} B, {zero[1]} ms")

    crc = 0
    for c in clips + [zero[0]]:
        crc = zlib.crc32(c, crc)
    if args.header:
        write_header(args.header, args.lang, clips, durations, zero, crc)
    if args.pack:
        write_pack(args.pack, clips, durations, zero)


if __name__ == "__main__":
    main()
