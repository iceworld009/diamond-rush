CC ?= cc
CFLAGS ?= -O2
WARN = -std=c99 -pedantic -Wall -Wextra -Werror
REFERENCE_JAR ?= reference/DiamondRush_s40v3a-N6280.jar

.PHONY: test test-reference viewer play native angkor-atlas menu-atlas test-menu test-angkor
test: build/test-pack build/test-world build/test-checkpoint build/test-demo build/test-sprite build/test-audio build/test-game
	./build/test-pack
	./build/test-world
	./build/test-checkpoint
	./build/test-demo
	./build/test-sprite
	./build/test-audio
	./build/test-game

test-reference: build/test-pack build/test-world build/test-sprite build/test-audio build/test-game
	mkdir -p build/packs
	unzip -oq "$(REFERENCE_JAR)" '*.f' 'w[012].bin' 'map_*.out' 'mc' 'demoSpr.bin' -d build/packs
	./build/test-pack build/packs/*.f
	./build/test-world build/packs/w0.bin build/packs/w1.bin build/packs/w2.bin
	./build/test-sprite build/packs/0.f build/packs/1.f build/packs/2.f \
		build/packs/b0.f build/packs/b1.f build/packs/cm.f build/packs/demoui.f \
		build/packs/gen0.f build/packs/gen1.f build/packs/gen2.f build/packs/gen3.f \
		build/packs/gen4.f build/packs/iga.f build/packs/mm0.f build/packs/mm1.f \
		build/packs/mmv.f build/packs/ms.f build/packs/o.f build/packs/tips.f \
		build/packs/ui.f
	./build/test-audio build/packs/snd.f
	./build/test-game build/packs

build/test-pack: src/pack.c src/pack.h tests/pack.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/pack.c tests/pack.c $(LDFLAGS) -o $@

build/test-world: src/world.c src/world.h src/checkpoint.c src/checkpoint.h src/demo.c src/demo.h tests/world.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/world.c src/checkpoint.c src/demo.c \
		tests/world.c $(LDFLAGS) -o $@

viewer: build/room-viewer

play: build/diamond-rush

native: build/diamond-rush-native

angkor-atlas: test-reference
	python3 tools/angkor_atlas.py build/packs/w0.bin reference/room/10.ppm build/angkor.bmp \
		--hud --jar "$(REFERENCE_JAR)"

menu-atlas:
	mkdir -p build
	python3 -B tools/menu_frames.py build/menu.bmp \
		$(addprefix reference/menu/,$(addsuffix .ppm,05 06 07 08 09 10)) \
		reference/menu-more/07.ppm reference/menu-options/08.ppm \
		reference/menu-help/09.ppm reference/menu-about/11.ppm \
		reference/menu-exit/11.ppm reference/menu-options/09.ppm \
		reference/menu-options/10.ppm reference/menu-exit/12.ppm

test-menu: play angkor-atlas menu-atlas
	SDL_VIDEODRIVER=dummy DR_CAPTURE_NATIVE=1 DR_CAPTURE_BMP=build/menu-native.bmp \
		./build/diamond-rush --angkor build/packs/w0.bin build/angkor.bmp build/menu.bmp --once
	ffmpeg -loglevel error -y -i build/menu-native.bmp -pix_fmt rgb24 build/menu-native.ppm
	cmp build/menu-native.ppm reference/menu/05.ppm
	@echo "Native main-menu opening frame matches the Nokia reference exactly."

test-angkor: play angkor-atlas
	SDL_VIDEODRIVER=dummy DR_CAPTURE_NATIVE=1 DR_CAPTURE_BMP=build/angkor-native.bmp \
		./build/diamond-rush --angkor build/packs/w0.bin build/angkor.bmp --once
	ffmpeg -loglevel error -y -i build/angkor-native.bmp -pix_fmt rgb24 build/angkor-native.ppm
	cmp build/angkor-native.ppm reference/room/13.ppm
	@echo "Native Angkor opening frame matches the Nokia reference exactly."

build/diamond-rush: src/demo.c src/demo.h src/play.c src/world.c src/world.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $$(pkg-config --cflags sdl3) \
		src/demo.c src/play.c src/world.c $(LDFLAGS) $$(pkg-config --libs sdl3) -o $@

build/test-demo: src/demo.c src/demo.h tests/demo.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/demo.c tests/demo.c $(LDFLAGS) -o $@

build/test-checkpoint: src/checkpoint.c src/checkpoint.h tests/checkpoint.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/checkpoint.c tests/checkpoint.c $(LDFLAGS) -o $@

build/test-sprite: src/pack.c src/pack.h src/sprite.c src/sprite.h tests/sprite.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/pack.c src/sprite.c tests/sprite.c $(LDFLAGS) -lz -o $@

build/test-audio: src/pack.c src/pack.h src/audio.c src/audio.h tests/audio.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/pack.c src/audio.c tests/audio.c $(LDFLAGS) -lm -o $@

build/test-game: src/pack.c src/pack.h src/world.c src/world.h src/checkpoint.c src/checkpoint.h src/sprite.c src/sprite.h src/audio.c src/audio.h src/game.c src/game.h tests/game.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Isrc src/pack.c src/world.c src/checkpoint.c src/sprite.c src/audio.c src/game.c tests/game.c $(LDFLAGS) -lm -lz -o $@

build/diamond-rush-native: src/pack.c src/pack.h src/world.c src/world.h src/checkpoint.c src/checkpoint.h src/sprite.c src/sprite.h src/audio.c src/audio.h src/game.c src/game.h src/main.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDR_USE_FLUIDSYNTH -Isrc $$(pkg-config --cflags sdl3 fluidsynth) \
		src/pack.c src/world.c src/checkpoint.c src/sprite.c src/audio.c src/game.c src/main.c \
		$(LDFLAGS) $$(pkg-config --libs sdl3 fluidsynth) -lm -lz -o $@

build/room-viewer: src/world.c src/world.h src/view.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $$(pkg-config --cflags sdl3) \
		src/world.c src/view.c $(LDFLAGS) $$(pkg-config --libs sdl3) -o $@

.PHONY: sound-check
sound-check: build/sound-check

build/sound-check: src/pack.c src/pack.h src/audio.c src/audio.h tools/sound_check.c
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDR_USE_FLUIDSYNTH -Isrc $$(pkg-config --cflags sdl3 fluidsynth) \
		src/pack.c src/audio.c tools/sound_check.c \
		$(LDFLAGS) $$(pkg-config --libs sdl3 fluidsynth) -lm -o $@
