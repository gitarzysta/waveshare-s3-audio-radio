#!/usr/bin/env python3
"""Checks that the two builds of the radio have not drifted apart.

  python tools/check_builds.py                      versions only
  python tools/check_builds.py --arduino ~/.arduino15   also the partition table of the core

The arduino-cli build takes its versions from radio/sketch.yaml. The ESP-IDF build (idf/) has to
repeat them, because its tools read other files:

  core version       idf/main/idf_component.yml (espressif/arduino-esp32)
  library versions   idf/components/<library>/CMakeLists.txt (arduino_library_fetch <url> <tag> ...)
  partition table    idf/partitions.csv, a copy of the core's table named by PartitionScheme

Run by the workflows that build either variant, so a version changed in one place only fails the
build instead of going unnoticed. Exit code 1 and a list of differences when something is off.
"""
import argparse
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def norm(name):
    """Library name as a folder would spell it: "ESP32-audioI2S-master" and "Adafruit NeoPixel"
    against idf/components/ESP32-audioI2S and Adafruit_NeoPixel."""
    return re.sub(r"[^a-z0-9]", "", re.sub(r"-master$", "", name).lower())


def partition_rows(text):
    rows = []
    for line in text.splitlines():
        line = line.split("#")[0].strip()
        if not line:
            continue
        f = [x.strip() for x in line.split(",")]
        f += [""] * (6 - len(f))
        rows.append((f[0], f[1], f[2], int(f[3], 0), int(f[4], 0), f[5]))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--arduino", metavar="DIR", help="arduino-cli data folder with the core installed")
    a = ap.parse_args()
    errors = []

    sketch = read("radio/sketch.yaml")
    core = re.search(r"platform:\s*esp32:esp32\s*\(([^)]+)\)", sketch)
    libs = dict(re.findall(r"^\s*-\s*([^\n(#]+?)\s*\(([^)]+)\)\s*$", sketch.split("libraries:")[1].split("\n\n")[0], re.M))
    scheme = re.search(r"PartitionScheme=([A-Za-z0-9_]+)", sketch)
    if not core or not libs or not scheme:
        sys.exit("radio/sketch.yaml: cannot find the core version, the libraries or PartitionScheme")
    core = core.group(1)

    idf_core = re.search(r'espressif/arduino-esp32:\s*"([^"]+)"', read("idf/main/idf_component.yml"))
    if not idf_core or idf_core.group(1) != core:
        errors.append(f"core: radio/sketch.yaml has {core}, idf/main/idf_component.yml has "
                      f"{idf_core.group(1) if idf_core else 'nothing'}")

    fetched = {}
    for cm in sorted(glob.glob(os.path.join(ROOT, "idf/components/*/CMakeLists.txt"))):
        m = re.search(r"arduino_library_fetch\(\s*\S+\s+(\S+)\s+([0-9a-f]{40})\s*\)", open(cm, encoding="utf-8").read())
        if m:
            fetched[norm(os.path.basename(os.path.dirname(cm)))] = (m.group(1), os.path.relpath(cm, ROOT))
    for name, version in libs.items():
        got = fetched.pop(norm(name), None)
        if not got:
            errors.append(f"library {name}: in radio/sketch.yaml, but no idf/components/*/CMakeLists.txt fetches it")
        elif got[0] != version:
            errors.append(f"library {name}: radio/sketch.yaml has {version}, {got[1]} has {got[0]}")
    for _, (tag, path) in fetched.items():
        errors.append(f"{path} fetches a library ({tag}) that radio/sketch.yaml does not list")

    checked = f"core {core}, libraries " + ", ".join(f"{n} {v}" for n, v in libs.items())
    if a.arduino:
        found = [p for p in glob.glob(os.path.join(os.path.expanduser(a.arduino), "**", "tools", "partitions",
                                                   scheme.group(1) + ".csv"), recursive=True) if core in p]
        if not found:
            errors.append(f"partition table {scheme.group(1)}.csv of core {core} not found under {a.arduino}")
        elif partition_rows(open(found[0], encoding="utf-8").read()) != partition_rows(read("idf/partitions.csv")):
            errors.append(f"partition table: idf/partitions.csv differs from the core's {scheme.group(1)}.csv ({found[0]})")
        else:
            checked += f", partition table {scheme.group(1)}"

    if errors:
        print("The arduino-cli build and the ESP-IDF build differ:")
        for e in errors:
            print("  - " + e)
        sys.exit(1)
    print("Both builds agree: " + checked)


if __name__ == "__main__":
    main()
