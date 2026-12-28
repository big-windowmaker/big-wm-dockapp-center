#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Downloads each PACKAGE and the dependencies this computer lacks, verified
# against the system's own keys, and unpacks them in DIRECTORY/root.
#
#   fetch-package DIRECTORY PACKAGE...
set -euo pipefail
export LC_ALL=C.UTF-8

directory=$1
shift
database=$(pacman-conf DBPath)
keys=$(pacman-conf GPGDir)

mkdir -p "$directory"/{db/sync,cache,gnupg,root}
chmod 700 "$directory/gnupg"
ln -s "$database/local" "$directory/db/local"
# Not every database is signed.
cp "$database"/sync/*.db{,.sig} "$directory/db/sync/" 2>/dev/null || true
cp "$keys"/{pubring.gpg,trustdb.gpg} "$directory/gnupg/"

pacman -Sw --noconfirm --disable-sandbox --dbpath "$directory/db" --cachedir "$directory/cache" \
	--gpgdir "$directory/gnupg" --logfile /dev/null -- "$@"

for file in "$directory"/cache/*.pkg.tar*; do
	[[ $file == *.sig ]] || bsdtar -xf "$file" -C "$directory/root" --no-same-owner usr etc 2>/dev/null ||
		bsdtar -xf "$file" -C "$directory/root" --no-same-owner usr
done
