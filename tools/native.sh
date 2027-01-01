#!/bin/sh
# Makes a native library of zysu: toolchain, the folder with LLVM and LLD, or
# boringssl. The release has them ready, and the name of each file there has a
# hash of its sources. So a library is downloaded while its sources are the ones
# of the release, and built here, with clang, once they change or when the
# release has none for the system. Without OUTPUT, prints the name of the file.
set -eu
if [ $# -lt 2 ]; then
	echo "usage: tools/native.sh toolchain|boringssl TARGET [OUTPUT]" >&2
	exit 2
fi
library=$1
target=$2
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

key() {
	find "$@" -type f | LC_ALL=C sort | xargs cat |
		if command -v sha256sum >/dev/null 2>&1; then sha256sum; else shasum -a 256; fi | cut -c1-12
}

case "$library" in
	toolchain) file=toolchain-$(key tools/toolchain)-$target.tar.gz ;;
	boringssl) file=boringssl-$(key third_party/boringssl/src third_party/boringssl/lists tools/boringssl.sh)-$target.a ;;
	*) echo "native: no library named $library" >&2; exit 2 ;;
esac
if [ $# -eq 2 ]; then
	echo "$file"
	exit 0
fi
output=$3
mkdir -p "$(dirname "$output")"

if ! grep -q " $file\$" compiler/release/SHA256SUMS; then
	echo "$library: not in the release for these sources and $target; building it with ${CLANG:-clang}"
	case "$library" in
		toolchain) exec sh tools/toolchain/build.sh "$output" ;;
		boringssl) exec sh tools/boringssl.sh "$target" "$output" ;;
	esac
fi

sh tools/download.sh "$file"
case "$library" in
	toolchain)
		rm -rf "$output" "$output.part"
		mkdir "$output.part"
		tar -xzmf "compiler/release/$file" -C "$output.part"
		mv "$output.part" "$output"
		;;
	boringssl) cp "compiler/release/$file" "$output" ;;
esac
