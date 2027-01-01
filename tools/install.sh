#!/bin/sh
# Installs a zysu compiler with the std and the libraries it links with:
# BoringSSL and the embedded toolchain. PREFIX/lib/zysu is a whole home, found
# from the place of the executable, so PREFIX can be moved or copied. Old
# executables are removed first: macOS kills a signed one changed in place.
set -eu
if [ $# -ne 2 ]; then
	echo "usage: tools/install.sh ZYSU PREFIX" >&2
	exit 2
fi
zysu=$1
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$2/bin" "$2/lib/zysu" "$HOME/.zysu"
prefix=$(cd "$2" && pwd)
home=$prefix/lib/zysu
rm -f "$prefix/bin/zysu"
cp "$zysu" "$prefix/bin/zysu"
if [ -f "$root/build/zysu-lsp" ]; then
	rm -f "$prefix/bin/zysu-lsp"
	cp "$root/build/zysu-lsp" "$prefix/bin/zysu-lsp"
fi
rm -rf "$home/std" "$home/lib" "$home/licenses"
cp -R "$root/std/src" "$home/std"
if [ -d "$root/build/lib" ]; then
	mkdir "$home/lib"
	cp -R "$root/build/lib/." "$home/lib"
fi
case "$(uname -s)" in
	Darwin) sh "$root/tools/licenses.sh" put "$(uname -m)-macos" "$home/licenses" ;;
	*) sh "$root/tools/licenses.sh" put "$(uname -m)-linux-gnu" "$home/licenses" ;;
esac
rm -rf "$HOME/.zysu/std"
ln -s "$home/std" "$HOME/.zysu/std"
