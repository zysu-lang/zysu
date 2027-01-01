#!/bin/sh
# Builds the library that puts LLVM and LLD inside the zysu compiler, and copies
# next to it the libraries it needs that are not of the system, so that the
# folder works alone in any place. On Linux the system is glibc, and the library
# asks for every copy by itself: a copy with a DT_RUNPATH of its own would look
# for the others in the system, but uses the ones that are already loaded. On
# macOS the copies are changed to look for each other in their own folder, and
# signed again. The runtimes of ZYSU_SANITIZE go too, when this computer has them.
set -eu
if [ $# -ne 1 ]; then
	echo "usage: tools/toolchain/build.sh FOLDER" >&2
	exit 2
fi
fail() {
	echo "toolchain: $1" >&2
	exit 1
}
folder=$1
here=$(cd "$(dirname "$0")" && pwd)
system=$(uname -s)
hint="install LLVM 23 and LLD 23 with their headers, or use clang with make ZYSU_TOOLCHAIN=clang"
if [ "$system" = Darwin ] && command -v brew >/dev/null 2>&1; then
	LLVM_CONFIG=${LLVM_CONFIG:-$(brew --prefix llvm)/bin/llvm-config}
	LLD_PREFIX=${LLD_PREFIX:-$(brew --prefix lld)}
fi
LLVM_CONFIG=${LLVM_CONFIG:-llvm-config}
command -v "$LLVM_CONFIG" >/dev/null 2>&1 || fail "$LLVM_CONFIG not found; $hint"
LLD_PREFIX=${LLD_PREFIX:-$("$LLVM_CONFIG" --prefix)}
versions=$LLD_PREFIX/lib/cmake/lld/LLDConfigVersion.cmake
[ -f "$LLD_PREFIX/include/lld/Common/Driver.h" ] && [ -f "$versions" ] || fail "LLD not found in $LLD_PREFIX; $hint"
llvm=$("$LLVM_CONFIG" --version)
lld=$(sed -n 's/^set(PACKAGE_VERSION "\(.*\)")$/\1/p' "$versions")
[ "${llvm%%.*}" = 23 ] || fail "found LLVM $llvm; $hint"
[ "${llvm%.*}" = "${lld%.*}" ] || fail "LLVM $llvm and LLD $lld are not of the same release"
llvm_libraries=$("$LLVM_CONFIG" --libdir)

mkdir -p "$(dirname "$folder")"
stage=$(cd "$(dirname "$folder")" && pwd)/$(basename "$folder").part
rm -rf "$stage"
mkdir "$stage"

# LLVM writes the place of its headers in some messages: no folder of this computer goes in the library.
link() {
	"${CLANG:-clang}" --driver-mode=g++ $("$LLVM_CONFIG" --cxxflags) -O2 -fPIC -fvisibility=hidden -w \
		-ffile-prefix-map="$("$LLVM_CONFIG" --includedir)"=llvm -ffile-prefix-map="$LLD_PREFIX/include"=lld \
		-ffile-prefix-map="$here"=toolchain -I"$LLD_PREFIX/include" -shared -o "$library" "$here/bridge.cpp" "$here/lines.cpp" "$@" \
		-L"$LLD_PREFIX/lib" -L"$llvm_libraries" -llldELF -llldCommon -lLLVM
}

needed_on_linux() {
	ldd "$1" | awk '$2 == "=>" && $1 !~ /(^|\/)(ld-linux.*|libc|libm|libdl|libpthread|librt)\.so/ { print $1, $3 }'
}

package_on_linux() {
	library=$stage/libzysu_toolchain.so
	link
	LD_LIBRARY_PATH="$LLD_PREFIX/lib:$llvm_libraries" needed_on_linux "$library" | while read -r name path; do
		[ -f "$path" ] || fail "$name not found; $hint"
		cp -L "$path" "$stage/$name"
	done
	rm "$library"
	link -Wl,--disable-new-dtags,-rpath,'$ORIGIN' -Wl,--no-as-needed "$stage"/*
	needed_on_linux "$library" | while read -r name path; do
		[ "$path" = "$stage/$name" ] || fail "$name is loaded from $path, not from the folder"
	done
}

needed_on_macos() {
	otool -L "$1" | awk 'NR > 1 && $1 !~ /^\/(usr\/lib|System)\// && $1 !~ /^@loader_path\/[^\/]*$/ { print $1 }'
}

package_on_macos() {
	codesign --remove-signature "$1"
	for path in $(needed_on_macos "$1"); do
		name=$(basename "$path")
		if [ ! -f "$stage/$name" ]; then
			case "$path" in
				@rpath/*) cp -L "$LLD_PREFIX/lib/$name" "$stage/$name" ;;
				*) cp -L "$path" "$stage/$name" ;;
			esac
			chmod u+w "$stage/$name"
			(package_on_macos "$stage/$name")
		fi
		install_name_tool -id "@loader_path/$(basename "$1")" -change "$path" "@loader_path/$name" "$1"
	done
	codesign --force --sign - "$1" 2>/dev/null
	[ -z "$(needed_on_macos "$1")" ] || fail "$1 still loads $(needed_on_macos "$1")"
}

runtimes=$llvm_libraries/clang/${llvm%%.*}/lib

copy_runtimes_on_linux() {
	for file in asan_static-$1.a asan-$1.a asan-$1.a.syms tsan-$1.a tsan-$1.a.syms; do
		cp -L "$runtimes/linux/libclang_rt.$file" "$stage" 2>/dev/null || return 1
	done
}

copy_runtimes_on_macos() {
	for name in libclang_rt.asan_osx_dynamic.dylib libclang_rt.tsan_osx_dynamic.dylib; do
		lipo -thin arm64 "$runtimes/darwin/$name" -output "$stage/$name" 2>/dev/null &&
			codesign --remove-signature "$stage/$name" &&
			install_name_tool -id "@rpath/$name" "$stage/$name" &&
			codesign --force --sign - "$stage/$name" 2>/dev/null || return 1
	done
}

if [ "$system" = Darwin ]; then
	library=$stage/libzysu_toolchain.dylib
	link -Wl,-install_name,@loader_path/libzysu_toolchain.dylib -Wl,-headerpad_max_install_names \
		-L"$LLD_PREFIX/lib" -llldMachO
	package_on_macos "$library"
	copy_runtimes_on_macos || no_runtimes=1
else
	package_on_linux
	copy_runtimes_on_linux "$(uname -m)" || no_runtimes=1
fi
if [ -n "${no_runtimes:-}" ]; then echo "toolchain: no sanitizer runtimes in $runtimes; ZYSU_SANITIZE will need clang" >&2; fi
rm -rf "$folder"
mv "$stage" "$folder"
echo "toolchain: $folder with LLVM $llvm and LLD $lld, $(du -sh "$folder" | awk '{ print $1 }')"
