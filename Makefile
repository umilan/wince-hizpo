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
HOME_SRC    := $(wildcard apps/home/*.c) apps/home/icons.gen.h apps/sdk/icons.h apps/ceprobe/base.h apps/ceprobe/imports.h
TEMPLATE_SRC := apps/template/template.c apps/template/icons.gen.h apps/sdk/icons.h apps/sdk/homeapp.h apps/ceprobe/base.h apps/ceprobe/imports.h
NAV_SRC     := apps/nav/nav.c apps/nav/icons.gen.h apps/sdk/icons.h apps/nav/imports.h apps/sdk/homeapp.h apps/ceprobe/base.h
FILES_SRC   := apps/files/files.c apps/files/icons.gen.h apps/sdk/icons.h apps/sdk/homeapp.h apps/ceprobe/base.h apps/ceprobe/imports.h
DRUMS_SRC   := apps/drums/drums.c apps/drums/icons.gen.h apps/sdk/icons.h apps/sdk/carvol.h apps/sdk/homeapp.h apps/ceprobe/base.h apps/ceprobe/imports.h
NAV_MAP     := release/Apps/Navigation/home.map

.PHONY: all test package preview release clean navmap icons extras

all: dist/GOCE.exe dist/CEProbe.exe dist/Hello.exe dist/Template.exe dist/Nav.exe dist/Files.exe dist/Drums.exe

# The head unit's NAVI button starts \SDMMC\GOCE.exe: that is Home (our launcher);
# CE Probe sits next to it as CEProbe.exe and is started from Home's CE Probe tile.
dist/GOCE.exe: $(HOME_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/home/home.c $@

dist/CEProbe.exe: $(CEPROBE_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/ceprobe/ceprobe.c $@

dist/Hello.exe: $(HELLO_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/hello/hello.c $@

# a separate app for \SDMMC\Apps\Template\ (docs/apps.md): the starting point for new apps
dist/Template.exe: $(TEMPLATE_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/template/template.c $@

# Navigation (apps/nav, docs/nav.md): \SDMMC\Apps\Navigation\ with Nav.exe + home.map (built by `make navmap`)
dist/Nav.exe: $(NAV_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/nav/nav.c $@

# Files (apps/files): \SDMMC\Apps\Files\, the touch file browser with picture and text viewers
dist/Files.exe: $(FILES_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/files/files.c $@

# Drums (apps/drums): \SDMMC\Apps\Drums\, a 4-track 16-step drum sequencer
dist/Drums.exe: $(DRUMS_SRC) tools/build.py
	@mkdir -p dist
	$(BUILD) apps/drums/drums.c $@

# third-party apps for \SDMMC\Apps (Total Commander, TCPMP video player, PocketXpdf): downloaded, checked, unpacked
# into build/extras/Apps (not committed: run on the machine that copies to the card)
extras:
	$(PY) tools/extras.py build/extras

# the icons: tools/icons.txt -> apps/*/icons.gen.h + app icon.bmp files (Phosphor regular; needs Node + Playwright)
icons:
	node tools/icons.js

# the map: roads of the Bratislava + Trnava regions from OpenStreetMap, the route to Trnavska 47 precomputed
# (needs: pip3 install osmium; downloads ~80 MB into build/osm)
OSM_URL := https://download.openstreetmap.fr/extracts/europe/slovakia
navmap:
	@mkdir -p build/osm release/Apps/Navigation
	cd build/osm && curl -fLO $(OSM_URL)/bratislavsky-latest.osm.pbf && curl -fLO $(OSM_URL)/trnavsky-latest.osm.pbf
	$(PY) tools/navmap.py $(NAV_MAP) build/osm/bratislavsky-latest.osm.pbf build/osm/trnavsky-latest.osm.pbf --track preview/nav-track.json

test: dist/CEProbe.exe
	@mkdir -p build/host build/fixtures
	$(PY) tests/host/gen_stubs.py apps/ceprobe/imports.h build/host/stubs.inc
	$(PY) tests/host/make_fixtures.py build/fixtures
	cp dist/CEProbe.exe build/fixtures/GOCE.exe
	$(CC_HOST) -O1 -fshort-wchar -w -Iapps/ceprobe -Ibuild/host tests/host/harness.c -o build/host/harness
	CEROOT=$(CURDIR)/build/fixtures build/host/harness
	$(PY) tests/host/test_osdpack.py
	$(PY) tests/host/test_mtkpatch.py
	$(PY) tests/host/test_btmod.py

package: dist/GOCE.exe dist/CEProbe.exe
	@rm -rf build/pkg && mkdir -p build/pkg
	cp dist/GOCE.exe build/pkg/GOCE.exe
	cp dist/CEProbe.exe build/pkg/CEProbe.exe
	cp docs/sd-card-guide.md build/pkg/README.md
	if [ -d sdcard ]; then cp -r sdcard/. build/pkg/; fi
	rm -f dist/CEProbe-sdcard.zip
	cd build/pkg && zip -qr ../../dist/CEProbe-sdcard.zip .
	@echo "dist/CEProbe-sdcard.zip: copy GOCE.exe and CEProbe.exe to the SD card root"

# Browser preview: CE Probe compiled to WebAssembly + simulated head unit, one self-contained HTML file
WASMLD ?= wasm-ld
preview: dist/preview.html dist/home-preview.html dist/nav-preview.html dist/files-preview.html dist/drums-preview.html
dist/preview.html: dist/CEProbe.exe $(CEPROBE_SRC) preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/CEProbe.exe
dist/home-preview.html: dist/GOCE.exe $(HOME_SRC) preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/GOCE.exe home

dist/nav-preview.html: dist/Nav.exe $(NAV_MAP) preview/nav-track.json preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/Nav.exe nav $(NAV_MAP)

dist/files-preview.html: dist/Files.exe $(FILES_SRC) preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/Files.exe files
dist/drums-preview.html: dist/Drums.exe $(DRUMS_SRC) preview/sim.c preview/host.js preview/index.html tools/build_preview.py
	CLANG="$(CLANG)" WASMLD="$(WASMLD)" $(PY) tools/build_preview.py $@ dist/Drums.exe drums

# release/ is committed: the SD-card exe, the zip and the instructions PDF (needs: pip3 install markdown, Chrome)
release: dist/GOCE.exe dist/CEProbe.exe dist/Template.exe dist/Nav.exe dist/Files.exe dist/Drums.exe package dist/preview.html dist/home-preview.html
	@mkdir -p release
	cp dist/preview.html release/preview.html
	cp dist/home-preview.html release/home-preview.html
	cp dist/GOCE.exe release/GOCE.exe
	cp dist/CEProbe.exe release/CEProbe.exe
	mkdir -p release/Apps/Template && cp dist/Template.exe apps/template/app.txt apps/template/icon.bmp release/Apps/Template/
	mkdir -p release/Apps/Navigation && cp dist/Nav.exe apps/nav/app.txt apps/nav/icon.bmp release/Apps/Navigation/
	mkdir -p release/Apps/Files && cp dist/Files.exe apps/files/app.txt apps/files/icon.bmp release/Apps/Files/
	mkdir -p release/Apps/Drums && cp dist/Drums.exe apps/drums/app.txt apps/drums/icon.bmp release/Apps/Drums/
	cp dist/CEProbe-sdcard.zip release/CEProbe-sdcard.zip
	$(PY) tools/make_pdf.py docs/sd-card-guide.md release/CEProbe-instructions.pdf
	cd release && sha256sum GOCE.exe CEProbe.exe CEProbe-sdcard.zip Apps/Template/Template.exe Apps/Navigation/Nav.exe Apps/Navigation/home.map Apps/Files/Files.exe Apps/Drums/Drums.exe > SHA256SUMS 2>/dev/null || shasum -a 256 GOCE.exe CEProbe.exe CEProbe-sdcard.zip Apps/Template/Template.exe Apps/Navigation/Nav.exe Apps/Navigation/home.map Apps/Files/Files.exe Apps/Drums/Drums.exe > SHA256SUMS

clean:
	rm -rf build dist
