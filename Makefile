CLANG   ?= clang
PREFIX  ?= $(HOME)/.local
# The zysu that builds this one, and the native libraries, come from this release.
RELEASE ?= 0.5.6
RELEASE_URL ?= https://github.com/zysu-lang/zysu/releases/download/v$(RELEASE)
RELEASE_TARGETS = aarch64-macos x86_64-linux-gnu aarch64-linux-gnu

SYSTEM  := $(shell uname -s | tr A-Z a-z)
MACHINE := $(subst arm64,aarch64,$(shell uname -m))
TARGET  := $(if $(filter darwin,$(SYSTEM)),$(MACHINE)-macos,$(MACHINE)-linux-gnu)

SOURCES   = $(shell find compiler/src -name "*.sz")
LIBRARY   = $(shell find std/src -name "*.sz")
BORINGSSL = $(shell find third_party/boringssl/src third_party/boringssl/lists -type f)
TOOLCHAIN = build/lib/$(TARGET)/toolchain/libzysu_toolchain.$(if $(filter darwin,$(SYSTEM)),dylib,so)
TLS       = build/lib/$(TARGET)/libzysu_boringssl.a
NATIVE    = CLANG="$(CLANG)" RELEASE="$(RELEASE)" RELEASE_URL="$(RELEASE_URL)" sh tools/native.sh

all: build/zysu $(TLS)

build:
	mkdir -p build

compiler/release/zysu-$(RELEASE)-%: compiler/release/SHA256SUMS
	@RELEASE="$(RELEASE)" RELEASE_URL="$(RELEASE_URL)" sh tools/download.sh zysu-$(RELEASE)-$*

ifneq ($(filter $(TARGET),$(RELEASE_TARGETS)),)
build/zysu0: compiler/release/zysu-$(RELEASE)-$(TARGET) | build
	cp $< $@
	chmod +x $@
else
build/zysu0: | build
	@echo "error: zysu $(RELEASE) has no executable for $(TARGET); it has: $(RELEASE_TARGETS)" >&2; exit 1
endif

build/std: $(LIBRARY) | build
	rm -rf build/std && cp -r std/src build/std

$(TOOLCHAIN): tools/toolchain/bridge.cpp tools/toolchain/lines.cpp tools/toolchain/lines.h tools/toolchain/build.sh
	$(NATIVE) toolchain $(TARGET) $(@D)

$(TLS): $(BORINGSSL) tools/boringssl.sh
	$(NATIVE) boringssl $(TARGET) $@

# The released compiler builds zysu1, and zysu1 builds the one to install.
build/zysu1: build/zysu0 $(SOURCES) build/std | $(TOOLCHAIN)
	build/zysu0 build --root compiler/src --entry terminal.Main -o $@ --home build --clang $(CLANG)

build/zysu: build/zysu1
	build/zysu1 build --root compiler/src --entry terminal.Main -o $@ --home build --clang $(CLANG)

build/zysu-lsp: build/zysu1 $(wildcard editor/lsp/*.sz)
	build/zysu1 build --root compiler/src --root editor --entry lsp.Server -o $@ --home build --clang $(CLANG)

install: all build/zysu-lsp
	sh tools/install.sh build/zysu "$(PREFIX)"

uninstall:
	rm -f "$(PREFIX)/bin/zysu" "$(PREFIX)/bin/zysu-lsp"
	rm -rf "$(PREFIX)/lib/zysu"
	rm -f "$(HOME)/.zysu/std"

clean:
	rm -rf build

.PHONY: all install uninstall clean
