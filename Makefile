# RAV4 head unit (Windows CE 6.0, ARM) - build, test, package
# Needs: clang + ld.lld (LLVM), python3 with pyelftools and pefile; tests also need Pillow.
# macOS:  brew install llvm lld && pip3 install pyelftools pefile pillow
#         make CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld

CLANG ?= clang
LLD   ?= ld.lld
PY    ?= python3
CC_HOST ?= cc
BUILD := CLANG="$(CLANG)" LLD="$(LLD)" $(PY) tools/build.py

CEPROBE_SRC := $(wildcard apps/ceprobe/*.c apps/ceprobe/*.h)
HELLO_SRC   := $(wildcard apps/hello/*.c apps/hello/*.h)

.PHONY: all test package clean

all: dist/GOCE.exe dist/Hello.exe

# CE Probe is shipped as GOCE.exe: the head unit's NAVI button starts \SDMMC\GOCE.exe
dist/GOCE.exe: $(CEPROBE_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/ceprobe/ceprobe.c $@

dist/Hello.exe: $(HELLO_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/hello/hello.c $@

test: dist/GOCE.exe
	@mkdir -p build/host build/fixtures
	$(PY) tests/host/gen_stubs.py apps/ceprobe/imports.h build/host/stubs.inc
	$(PY) tests/host/make_fixtures.py build/fixtures
	cp dist/GOCE.exe build/fixtures/GOCE.exe
	$(CC_HOST) -O1 -fshort-wchar -w -Iapps/ceprobe -Ibuild/host tests/host/harness.c -o build/host/harness
	CEROOT=$(CURDIR)/build/fixtures build/host/harness

package: dist/GOCE.exe
	@rm -rf build/pkg && mkdir -p build/pkg
	cp dist/GOCE.exe build/pkg/GOCE.exe
	cp docs/ceprobe.md build/pkg/README.md
	cd build/pkg && zip -qr ../../dist/CEProbe-sdcard.zip .
	@echo "dist/CEProbe-sdcard.zip: copy GOCE.exe to the SD card root"

clean:
	rm -rf build dist
