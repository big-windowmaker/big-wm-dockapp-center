#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fails when a label asks for an Alt shortcut the desktop keeps for itself.

Window Maker and wlmaker take Alt+H (hide), Alt+M (miniaturize) and Alt+V
(narrator) before any window sees them.
"""

import re
import sys

TAKEN = "hmv"
STRING = re.compile(r'"((?:[^"\\]|\\.)*)"')
MNEMONIC = re.compile(r"(?<!_)_(\w)")


def labels(path):
    with open(path, encoding="utf-8") as file:
        for number, line in enumerate(file, 1):
            if path.endswith(".c"):
                texts = re.findall(r'_\("((?:[^"\\]|\\.)*)"\)', line)
            else:
                texts = STRING.findall(line) if line.startswith("msgstr") else []
            for text in texts:
                yield number, text


wrong = [
    f"{path}:{number}: {text}"
    for path in sys.argv[1:]
    for number, text in labels(path)
    for letter in MNEMONIC.findall(text)
    if letter.lower() in TAKEN
]
print("\n".join(wrong))
sys.exit(bool(wrong))
