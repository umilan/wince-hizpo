# RAV4 head unit (Windows CE 6.0, ARM) - build, test, package
# Needs: clang + ld.lld (LLVM), python3 with pyelftools and pefile; tests also need Pillow;
# release also needs markdown and Chrome/Chromium; preview needs wasm-ld (part of LLVM's lld).
# macOS:  brew install llvm lld && pip3 install pyelftools pefile pillow
#         make CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld

CLANG ?= clang
LLD   ?= ld.lld
PY    ?= python3
CC_HOST ?= cc
BUILD := CLANG="$(CLANG)" LLD="$(LLD)" $(PY) tools/build.py

CEPROBE_SRC := $(wildcard apps/ceprobe/*.c apps/ceprobe/*.h)
HELLO_SRC   := $(wildcard apps/hello/*.c apps/hello/*.h)

.PHONY: all test package preview release clean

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
	$(PY) tests/host/test_osdpack.py

package: dist/GOCE.exe
	@rm -rf build/pkg && mkdir -p build/pkg
	cp dist/GOCE.exe build/pkg/GOCE.exe
	cp docs/sd-card-guide.md build/pkg/README.md
	cd build/pkg && zip -qr ../../dist/CEProbe-sdcard.zip .
	@echo "dist/CEProbe-sdcard.zip: copy GOCE.exe to the SD card root"

# Browser preview: CE Probe compiled to WebAssembly + simulated head unit, one self-contained HTML file
WASMLD ?= wasm-ld
preview: dist/preview.html
dist/preview.html: dist/GOCE.exe $(CEPROBE_SRC) preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/GOCE.exe

# release/ is committed: the SD-card exe, the zip and the instructions PDF (needs: pip3 install markdown, Chrome)
release: dist/GOCE.exe package dist/preview.html
	@mkdir -p release
	cp dist/preview.html release/preview.html
	cp dist/GOCE.exe release/GOCE.exe
	cp dist/CEProbe-sdcard.zip release/CEProbe-sdcard.zip
	$(PY) tools/make_pdf.py docs/sd-card-guide.md release/CEProbe-instructions.pdf
	cd release && sha256sum GOCE.exe CEProbe-sdcard.zip > SHA256SUMS 2>/dev/null || shasum -a 256 GOCE.exe CEProbe-sdcard.zip > SHA256SUMS

clean:
	rm -rf build dist
