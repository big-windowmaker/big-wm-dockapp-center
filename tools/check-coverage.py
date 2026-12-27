#!/usr/bin/python3 -I
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compares the catalog with what is packaged and with what the ISO installs.

  check-coverage.py [--iso PACKAGE_LIST]... [--inventory CSV] SRCINFO...

SRCINFO: every package of big-dockapps must be in the catalog. PACKAGE_LIST: a
catalog package missing from the ISO, and an exception that no longer applies,
are errors unless catalog/exceptions.ini gives the reason. CSV: a list with the
columns Programa and "Pacote a conferir". Prints the totals.
"""
import argparse
import configparser
import csv
import os
import re
import sys
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read_ini(path, delimiters=("=",)):
    parser = configparser.ConfigParser(interpolation=None, delimiters=delimiters, strict=True)
    parser.optionxform = str
    with open(path, encoding="utf-8") as f:
        parser.read_file(f)
    return parser


def package_list(path):
    with open(path, encoding="utf-8") as f:
        lines = (line.split("#", 1)[0].strip() for line in f)
        return {re.split(r"[\s<>=]", line, maxsplit=1)[0] for line in lines if line}


def main():
    arguments = argparse.ArgumentParser(usage=__doc__)
    arguments.add_argument("--iso", action="append", default=[])
    arguments.add_argument("--inventory")
    arguments.add_argument("srcinfo", nargs="+")
    options = arguments.parse_args()

    catalog = read_ini(os.path.join(ROOT, "catalog", "dockapps.desktop.in"))
    dockapps = {name: catalog[name] for name in catalog.sections()
                if name != "Catalog" and not name.startswith("Group ")}
    exceptions = read_ini(os.path.join(ROOT, "catalog", "exceptions.ini"))
    in_catalog = {entry["Package"] for entry in dockapps.values()}
    problems = []

    packaged = set()
    for path in options.srcinfo:
        with open(path, encoding="utf-8") as f:
            packaged.update(re.findall(r"^pkgname = (\S+)$", f.read(), re.M))
    for package in sorted(packaged - in_catalog - set(exceptions["packages"])):
        problems.append(f"{package}: packaged, but not in the catalog")
    for package in exceptions["packages"]:
        if package in in_catalog or package not in packaged:
            problems.append(f"{package}: this exception no longer applies")

    if options.iso:
        installed = set().union(*map(package_list, options.iso))
        absent = exceptions["not in the ISO"]
        for package in sorted(in_catalog - installed - set(absent)):
            problems.append(f"{package}: in the catalog, but not in the ISO")
        for package in absent:
            if package in installed or package not in in_catalog:
                problems.append(f"{package}: this ISO exception no longer applies")

    if options.inventory:
        with open(options.inventory, encoding="utf-8-sig", newline="") as f:
            programs = {row["Programa"].strip() for row in csv.DictReader(f)}
        known = set(dockapps) | {entry.get("Program") for entry in dockapps.values()}
        for program in sorted(programs - known):
            problems.append(f"{program}: in the inventory, but not in the catalog")

    commands = Counter(entry["Command"] for entry in dockapps.values())
    problems += [f"{command}: in the catalog {n} times" for command, n in commands.items() if n > 1]

    sessions = Counter(kind for entry in dockapps.values()
                       for kind in entry["Sessions"].rstrip(";").split(";"))
    print("products", len({entry.get("Product", name) for name, entry in dockapps.items()}))
    print("variants", len(dockapps))
    print("packages", len(in_catalog))
    for kind in ("x11", "xwayland", "wayland"):
        print(kind, sessions[kind])
    for kind, n in sorted(Counter(entry["Preview"] for entry in dockapps.values()).items()):
        print("preview", kind, n)
    for problem in problems:
        print("error:", problem, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
