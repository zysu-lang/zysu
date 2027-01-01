#!/bin/sh
# Downloads a file of the zysu RELEASE, from RELEASE_URL, into compiler/release
# or FOLDER, and checks its SHA-256. A file that is already there with the
# right sum is kept.
set -u
if [ $# -lt 1 ]; then
	echo "usage: RELEASE=VERSION RELEASE_URL=ADDRESS tools/download.sh FILE [FOLDER]" >&2
	exit 2
fi
name=$1
tag=v$RELEASE
base=$RELEASE_URL
root=$(cd "$(dirname "$0")/.." && pwd)
dir=${2:-$root/compiler/release}
tmp="$dir/.$name.tmp"

sum_of() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | awk '{ print $1 }'
}

fail() {
	rm -f "$tmp"
	echo "error: $1" >&2
	[ -z "${2:-}" ] || echo "hint: $2" >&2
	exit 1
}

sum=$(awk -v n="$name" '$2 == n { print $1 }' "$root/compiler/release/SHA256SUMS")
[ -n "$sum" ] || fail "no checksum for $name in compiler/release/SHA256SUMS"
if [ -f "$dir/$name" ] && [ "$(sum_of "$dir/$name")" = "$sum" ]; then
	touch "$dir/$name"
	exit 0
fi
mkdir -p "$dir"
rm -f "$tmp"
if ! curl -fsSL "$base/$name" -o "$tmp" >/dev/null 2>&1; then
	rm -f "$tmp"
	if command -v gh >/dev/null 2>&1 && gh auth status >/dev/null 2>&1; then
		gh release download "$tag" --repo zysu-lang/zysu --pattern "$name" -O "$tmp" >/dev/null 2>&1 || rm -f "$tmp"
	fi
fi
[ -s "$tmp" ] || fail "could not download $name from release $tag" \
	"the file comes from the GitHub release; on a private repository run 'gh auth login', or download $base/$name into compiler/release/"
got=$(sum_of "$tmp")
[ "$got" = "$sum" ] || fail "checksum mismatch for $name: expected $sum, got $got" \
	"the file comes from release $tag; download it again into compiler/release/"
case "$name" in
	zysu-*) chmod +x "$tmp" ;;
esac
mv "$tmp" "$dir/$name"
