# Baby Maker Extreme: native port.
CC ?= cc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -ffp-contract=off
BUILD := build

# Asset layer: pkg.c, lzx.c, xnb.c started as copies of our other XNA port's;
# xnb.c has this game's additions at its end.
ASSET_SRC := src/pkg.c src/lzx.c src/xnb.c

# Sound: XMA2 effects and WMA songs decode through FFmpeg.
FFMPEG_CFLAGS := $(shell pkg-config --cflags libavformat libavcodec libavutil libswresample)
FFMPEG_LIBS := $(shell pkg-config --libs libavformat libavcodec libavutil libswresample)

FARSEER_SRC := $(wildcard src/farseer/*.c)

GAME_SRC := src/save.c src/engine.c src/avatar.c src/props.c src/player.c src/game.c src/music.c src/screens2.c src/assets.c src/proptables.c src/drawlog.c src/character.c

all: $(BUILD)/assetcheck $(BUILD)/physcheck $(BUILD)/babymaker-test $(BUILD)/babymaker

# The game, headless, for lockstep runs against the reference (tests/lockstep.sh).
$(BUILD)/babymaker-test: src/testmain.c src/harness.c $(GAME_SRC) $(ASSET_SRC) $(FARSEER_SRC) src/*.h src/farseer/*.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ src/testmain.c src/harness.c $(GAME_SRC) $(ASSET_SRC) $(FARSEER_SRC) -lm

# The program: SDL3 (built from third_party into third_party/native, shipped beside it in lib/) and
# Vulkan. Shaders compile to SPIR-V headers at build time. (Adapted from our other XNA port.)
NATIVE := third_party/native
SDL_LIB := $(NATIVE)/lib/libSDL3.so.0
# The avatar's figure: AntBox 360's antavatar, copied as it is (CREDITS.md), so built without our warnings.
AVATAR_LIB := $(BUILD)/libantavatar.a
PROG_SRC := src/main.c src/harness.c src/vk.c src/options.c src/settings.c src/padtest.c src/input.c src/sound.c src/out.c $(GAME_SRC) $(ASSET_SRC) $(FARSEER_SRC)
SHADERS := $(BUILD)/shaders/sprite_vert.h $(BUILD)/shaders/sprite_frag.h $(BUILD)/shaders/avatar_vert.h $(BUILD)/shaders/avatar_frag.h

$(SDL_LIB):
	tools/build-sdl3.sh

$(BUILD)/shaders/%_vert.h: src/shaders/%.vert | $(BUILD)
	mkdir -p $(BUILD)/shaders
	glslangValidator -V --vn $*_vert_spv -o $@ $<

$(BUILD)/shaders/%_frag.h: src/shaders/%.frag | $(BUILD)
	mkdir -p $(BUILD)/shaders
	glslangValidator -V --vn $*_frag_spv -o $@ $<

$(AVATAR_LIB): src/antavatar/*.c src/antavatar/*.h | $(BUILD)
	mkdir -p $(BUILD)/antavatar
	for f in avatar glb json skeleton; do $(CC) $(CFLAGS) -w -c -o $(BUILD)/antavatar/$$f.o src/antavatar/$$f.c || exit 1; done
	rm -f $@
	ar rcs $@ $(BUILD)/antavatar/*.o

$(BUILD)/babymaker: $(PROG_SRC) $(AVATAR_LIB) src/*.h src/antavatar/*.h src/farseer/*.h $(SHADERS) $(SDL_LIB) | $(BUILD)
	mkdir -p $(BUILD)/lib
	cp -a $(NATIVE)/lib/libSDL3.so* $(BUILD)/lib/
	$(CC) $(CFLAGS) -I$(NATIVE)/include -I$(BUILD)/shaders $(FFMPEG_CFLAGS) -o $@ $(PROG_SRC) $(AVATAR_LIB) \
		-L$(NATIVE)/lib -lSDL3 -Wl,-rpath,'$$ORIGIN/lib' -lvulkan $(FFMPEG_LIBS) -lm

$(BUILD)/physcheck: tools/physcheck.c $(FARSEER_SRC) src/farseer/*.h src/xmath.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ tools/physcheck.c $(FARSEER_SRC) -lm

$(BUILD)/assetcheck: tools/assetcheck.c $(ASSET_SRC) src/*.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ tools/assetcheck.c $(ASSET_SRC)

$(BUILD)/soundcheck: tools/soundcheck.c src/sound.c src/assets.c $(ASSET_SRC) src/*.h | $(BUILD)
	$(CC) $(CFLAGS) $(FFMPEG_CFLAGS) -o $@ tools/soundcheck.c src/sound.c src/assets.c $(ASSET_SRC) $(FFMPEG_LIBS) -lm

$(BUILD)/padcheck: tools/padcheck.c src/padtest.c src/input.c src/*.h $(SDL_LIB) | $(BUILD)
	mkdir -p $(BUILD)/lib
	cp -a $(NATIVE)/lib/libSDL3.so* $(BUILD)/lib/
	$(CC) $(CFLAGS) -Isrc -I$(NATIVE)/include -o $@ tools/padcheck.c src/padtest.c src/input.c -L$(NATIVE)/lib -lSDL3 -Wl,-rpath,'$$ORIGIN/lib' -lm

$(BUILD)/padlive: tools/padlive.c src/input.c src/*.h $(SDL_LIB) | $(BUILD)
	mkdir -p $(BUILD)/lib
	cp -a $(NATIVE)/lib/libSDL3.so* $(BUILD)/lib/
	$(CC) $(CFLAGS) -Isrc -I$(NATIVE)/include -o $@ tools/padlive.c src/input.c -L$(NATIVE)/lib -lSDL3 -Wl,-rpath,'$$ORIGIN/lib' -lm

$(BUILD)/proptables: tools/proptables.c src/proptables.c src/proptables.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ tools/proptables.c src/proptables.c

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
