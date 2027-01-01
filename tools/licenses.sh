#!/bin/sh
# The licenses of what goes with zysu.
#   put TARGET FOLDER               copies the texts for this system to FOLDER
#   check TARGET TOOLCHAIN FOLDER   fails unless FOLDER has, whole, the text of
#                                   each file of TOOLCHAIN, and TOOLCHAIN only
#                                   has the versions those texts were read for
# third_party/licenses/libraries says which file has which texts.
set -eu
usage() {
	echo "usage: tools/licenses.sh put TARGET FOLDER | check TARGET TOOLCHAIN FOLDER" >&2
	exit 2
}
[ $# -ge 3 ] || usage
root=$(cd "$(dirname "$0")/.." && pwd)
texts=$root/third_party/licenses
case "$2" in
	*-macos) system=macos ;;
	*-linux*) system=linux ;;
	*) echo "licenses: no system of a release in $2" >&2; exit 1 ;;
esac

# Name in the package and place in the repository of what goes with every zysu.
always() {
	cat <<-END
		LICENSE $root/LICENSE
		THIRD_PARTY.md $root/THIRD_PARTY.md
		boringssl.txt $root/third_party/boringssl/src/LICENSE
		fiat-crypto.txt $root/third_party/boringssl/LICENSE.fiat
		unicode.txt $root/third_party/unicode/data/license.txt
	END
}

of_system() {
	awk -v os="$system" '$1 == os { for (i = 4; i <= NF; i++) print $i }' "$texts/libraries" | sort -u |
		while read -r name; do echo "$name.txt $texts/$name.txt"; done
}

put() {
	mkdir -p "$1"
	{ always; of_system; } | while read -r name source; do cp "$source" "$1/$name"; done
}

digest() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | awk '{ print $1 }'
}

known_version() {
	awk -v os="$system" -v file="$(basename "$1")" '$1 == os && $3 == file { print $2 }' "$texts/libraries" |
		while read -r version; do
			case "$version" in
				-) echo yes ;;
				text:*) if LC_ALL=C grep -aqF -- "${version#text:}" "$1"; then echo yes; fi ;;
				sha256:*) if [ "$(digest "$1")" = "${version#sha256:}" ]; then echo yes; fi ;;
			esac
		done
}

problems() {
	{ always; of_system; } | while read -r name source; do
		[ -s "$source" ] || echo "$source is missing or empty"
		cmp -s "$source" "$2/$name" || echo "$2 does not have the whole text of $name"
	done
	for file in "$1"/*; do
		name=$(basename "$file")
		if [ "$name" = licenses ]; then
			continue
		elif ! awk -v os="$system" -v file="$name" '$1 == os && $3 == file { found = 1 } END { exit !found }' "$texts/libraries"; then
			echo "$name has no license in third_party/licenses/libraries"
		elif [ -z "$(known_version "$file")" ]; then
			echo "$name is not the version of the texts in third_party/licenses"
		fi
	done
}

case "$1-$#" in
	put-3) put "$3" ;;
	check-4)
		[ -d "$3" ] || { echo "licenses: $3 is not a folder" >&2; exit 1; }
		found=$(problems "$3" "$4")
		if [ -n "$found" ]; then
			printf '%s\n' "$found" | sed 's/^/licenses: /' >&2
			exit 1
		fi
		;;
	*) usage ;;
esac
