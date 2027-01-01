#!/bin/sh
set -eu
if [ $# -ne 2 ]; then
	echo "usage: tools/boringssl.sh TARGET OUTPUT.a" >&2
	exit 2
fi
target=$1
out=$2
root=$(cd "$(dirname "$0")/.." && pwd)
src="$root/third_party/boringssl/src"
lists="$root/third_party/boringssl/lists"
cc=${CLANG:-clang}
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu)}
case "$target" in
	aarch64-macos) triple=arm64-apple-macos; flavor=apple ;;
	x86_64-macos) triple=x86_64-apple-macos; flavor=apple ;;
	x86_64-linux-gnu) triple=x86_64-unknown-linux-gnu; flavor=linux ;;
	aarch64-linux-gnu) triple=aarch64-unknown-linux-gnu; flavor=linux ;;
	*) echo "boringssl: target $target is not supported yet" >&2; exit 1 ;;
esac
work="$out.work"
rm -rf "$work"
mkdir -p "$work/obj"
common="--target=$triple -O2 -DNDEBUG -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -ffile-prefix-map=$src=boringssl -I$src/include"
: >"$work/commands"
: >"$work/objects"
cat "$lists/crypto-$flavor.txt" "$lists/ssl.txt" | while read -r file; do
	object="$work/obj/$(echo "$file" | tr / _).o"
	case "$file" in
		*.cc) echo "$cc -x c++ -std=c++17 -fno-exceptions -fno-rtti $common -c $src/$file -o $object" ;;
		*.c) echo "$cc -std=c11 $common -c $src/$file -o $object" ;;
		*.S) echo "$cc $common -c $src/$file -o $object" ;;
		*) continue ;;
	esac >>"$work/commands"
	echo "$object" >>"$work/objects"
done
tr '\n' '\0' <"$work/commands" | xargs -0 -P "$jobs" -n 1 sh -c
rm -f "$out"
mkdir -p "$(dirname "$out")"
if [ "$(uname -s)" = Darwin ]; then
	ZERO_AR_DATE=1 ar rcs "$out" $(cat "$work/objects")
else
	ar rcsD "$out" $(cat "$work/objects")
fi
rm -rf "$work"
