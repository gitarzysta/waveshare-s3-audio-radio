#!/usr/bin/env python3
"""Turn an Arduino sketch (.ino) into a C++ file the way arduino-cli does.

  python tools/ino2cpp.py radio/radio.ino build/radio.ino.cpp

Adds `#include <Arduino.h>` and prototypes of the sketch's functions in front of the first
function, so functions can be used before they are defined. Used by the ESP-IDF build (idf/).
"""
import re
import sys

KEYWORDS = {"if", "else", "for", "while", "switch", "return", "do", "catch", "sizeof", "defined"}
# A function definition that starts in column 0: return type, name, parameters, opening brace.
DEF = re.compile(
    r"^(?P<head>(?:[A-Za-z_][\w:<>,\*& ]*?[\s\*&]+))(?P<name>[A-Za-z_]\w*)\s*"
    r"\((?P<params>[^;{}()]*(?:\([^;{}()]*\)[^;{}()]*)*)\)\s*\{",
    re.M)


def strip_comments(src):
    """Blank out comments and string/char literals, keeping every newline and offset."""
    out = []
    i, n = 0, len(src)
    while i < n:
        two = src[i:i + 2]
        if two == "//":
            j = src.find("\n", i)
            j = n if j < 0 else j
        elif two == "/*":
            j = src.find("*/", i)
            j = n if j < 0 else j + 2
        elif src.startswith('R"', i) and re.match(r'R"([^(\s]*)\(', src[i:]):
            delim = re.match(r'R"([^(\s]*)\(', src[i:]).group(1)
            j = src.find(")" + delim + '"', i)
            j = n if j < 0 else j + len(delim) + 2
        elif src[i] in "\"'":
            q, j = src[i], i + 1
            while j < n and src[j] != q:
                j += 2 if src[j] == "\\" else 1
            j += 1
        else:
            out.append(src[i])
            i += 1
            continue
        out.append("".join(c if c == "\n" else " " for c in src[i:j]))
        i = j
    return "".join(out)


def without_defaults(params):
    parts, depth, cur = [], 0, ""
    for c in params:
        if c in "(<[{":
            depth += 1
        elif c in ")>]}":
            depth -= 1
        if c == "," and depth == 0:
            parts.append(cur)
            cur = ""
        else:
            cur += c
    parts.append(cur)
    return ", ".join(" ".join(p.split("=")[0].split()) for p in parts)


def main():
    src_path, dst_path = sys.argv[1], sys.argv[2]
    src = open(src_path, encoding="utf-8").read()
    clean = strip_comments(src)
    protos, first = [], None
    for m in DEF.finditer(clean):
        head, name = " ".join(m.group("head").split()), m.group("name")
        words = set(re.findall(r"[A-Za-z_]\w*", head))
        if name in KEYWORDS or words & (KEYWORDS | {"struct", "class", "enum", "namespace", "new", "typedef", "using"}):
            continue
        if "::" in head.split()[-1] or head.endswith("::") or "template" in words or "operator" in words:
            continue
        if first is None:
            first = m.start()
        protos.append(f"{head} {name}({without_defaults(m.group('params'))});")
    if first is None:
        first = len(src)
    line = src.count("\n", 0, first) + 1
    with open(dst_path, "w", encoding="utf-8") as f:
        f.write(f'#include <Arduino.h>\n#line 1 "{src_path}"\n')
        f.write(src[:first])
        f.write("\n".join(protos))
        f.write(f'\n#line {line} "{src_path}"\n')
        f.write(src[first:])


if __name__ == "__main__":
    main()
