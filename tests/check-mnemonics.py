#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Checks the Alt shortcuts of the labels, in English and in every translation.

  check-mnemonics.py SOURCE.c... LANGUAGE.po...

Window Maker and wlmaker take Alt+H (hide), Alt+M (miniaturize) and Alt+V
(narrator) before any window sees them. Two controls that show at the same time
cannot share a letter either: the second one would never answer.
"""

import re
import subprocess
import sys

TAKEN = "hmv"
SOURCE = re.compile(r'_\("((?:[^"\\]|\\.)*)"\)')
MNEMONIC = re.compile(r"(?<!_)_(\w)")

# What shows together. The labels of one control, which take turns, are in one tuple.
MAIN = [
    ("U_ninstall package…", "F_orget…"),
    ("_Test here", "Stop _test"),
    ("_Undo",), ("Mor_e",), ("Sho_w all",), ("_Clear the filters",), ("_Details…",),
    ("Confi_gure…",), ("_Favorite",), ("In every wor_kspace",), ("Start with the _session",),
]
SCREENS = {
    "main window, dockapp in place": MAIN + [
        ("_Remove from the Dock", "_Remove from the Clip", "_Remove from the drawer"),
        ("F_ind or move…",),
    ],
    "main window, dockapp out": MAIN + [
        ("_Add to the Dock", "_Add to the Clip", "_Install"),
        ("First free p_lace",),
    ],
    "menu": [
        ("Add a _local dockapp…",), ("_Restore volume and music in the Dock",),
        ("About _X11 dockapps",), ("_About",),
    ],
    "local dockapp": [
        ("_Cancel",), ("A_dd to My dockapps",), ("_File:",), ("_Name:",), ("_Program:",),
        ("A_rguments:",), ("_Icon:",), ("Ca_tegory:",), ("Made f_or:",),
    ],
    "preferences": [("_Defaults",), ("_Cancel",), ("_Save",), ("_Edit its file",)],
}


def translations(path):
    """msgid -> msgstr, without the fuzzy and the empty ones."""
    text = subprocess.run(["msgattrib", "--translated", "--no-fuzzy", "--no-obsolete", "--no-wrap", path],
                          check=True, capture_output=True, encoding="utf-8").stdout
    return dict(re.findall(r'^msgid "(.+)"\nmsgstr "(.+)"$', text, re.M))


def letters(label):
    return {letter.lower() for letter in MNEMONIC.findall(label)}


wrong = []
used = set()
languages = {}
for file in sys.argv[1:]:
    if file.endswith(".c"):
        with open(file, encoding="utf-8") as source:
            used.update(SOURCE.findall(source.read()))
    else:
        languages[file] = translations(file)
languages["English"] = {label: label for label in used}

for screen, controls in SCREENS.items():
    wrong += [f"{screen}: no source has {label!r}" for labels in controls for label in labels
              if label not in used]

for language, translated in languages.items():
    wrong += [f"{language}: {label}: the desktop takes this shortcut"
              for msgid, label in translated.items() if msgid in used and letters(label) & set(TAKEN)]
    for screen, controls in SCREENS.items():
        owner = {}
        for number, labels in enumerate(controls):
            for label in (translated.get(msgid, msgid) for msgid in labels):
                for letter in letters(label):
                    other, first = owner.setdefault(letter, (number, label))
                    if other != number:
                        wrong.append(f"{language}: {screen}: {label!r} and {first!r} share Alt+{letter.upper()}")

print("\n".join(wrong))
sys.exit(bool(wrong))
