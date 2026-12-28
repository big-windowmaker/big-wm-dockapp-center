#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# What dockapp-install does to what was there: test-install.sh DOCKAPP-INSTALL
set -u
install=$1
bwrap --unshare-all --ro-bind / / true 2>/dev/null || { echo "no sandbox here"; exit 77; }
work=$(mktemp -d) || exit 1
trap 'chmod -R u+rwX -- "$work"; rm -rf -- "${work:?}"' EXIT
export XDG_CACHE_HOME=$work/cache
apps=$work/apps dest=$work/apps/tile
failures=0

expect() {
	[ "$2" = "$3" ] || { echo "$1: \"$2\", not \"$3\""; failures=$((failures + 1)); }
}

# archive NAME: a source whose Makefile is the standard input.
archive() {
	mkdir -p "$work/$1-1"
	cat >"$work/$1-1/Makefile"
	tar -C "$work" -czf "$work/$1.tar.gz" "$1-1"
}

build() {
	"$install" "$dest" "" "${2:-}" "$work/$1.tar.gz" 2>"$work/log"
}

kept() {
	expect "$1: the version before" "$(cat "$dest/mark" 2>/dev/null)" old
	expect "$1: what is left" \
		"$(cd "$work" && find apps cache/big-wm-dockapp-build -mindepth 1 -maxdepth 1 | sort | tr '\n' ' ')" \
		"apps/tile cache/big-wm-dockapp-build/lock "
}

archive good <<'EOF'
all:
	printf 'program\t/etc/passwd\nprogram\t$(PREFIX)/start/../../x\n' >&3
	printf '#!/bin/sh\n' >good
	chmod +x good
EOF
archive broken <<'EOF'
all:
	mkdir -p $(PREFIX)/locked/inside
	chmod 000 $(PREFIX)/locked
	false
EOF
archive slow <<'EOF'
all:
	sleep 20
EOF

build broken
expect "nothing before, nothing after" "$(ls "$apps")" ""
expect "only what is in its place" "$(build good)" "program	$dest/start/good"

# Objects of the author's machine, beside the directory with the Makefile.
mkdir -p "$work/nested-1/program" "$work/nested-1/common"
echo stale >"$work/nested-1/common/part.o"
cat >"$work/nested-1/program/Makefile" <<'EOF'
all:
	test ! -e ../common/part.o
	printf '#!/bin/sh\n' >nested
	chmod +x nested
EOF
tar -C "$work" -czf "$work/nested.tar.gz" nested-1
expect "objects that came in the archive" "$(build nested)" "program	$dest/start/nested"

echo old >"$dest/mark"

build broken
expect "a build that fails" $? 3
kept "a build that fails"

build good 0000
expect "another file" $? 7
kept "another file"

"$install" "$dest" "" "" "$work/slow.tar.gz" 2>/dev/null &
running=$!
until [ -e "$apps/.tile.before" ]; do sleep 0.1; done
kill "$running"
wait "$running"
expect "a cancelled build" $? 130
kept "a cancelled build"

# As a power cut leaves it.
mv "$dest" "$apps/.tile.before"
mkdir "$dest" "$XDG_CACHE_HOME/big-wm-dockapp-build/build.old"
build broken
kept "after one that was cut short"
exit $((failures > 0))
