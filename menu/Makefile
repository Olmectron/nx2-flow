# SPDX-License-Identifier: GPL-2.0-or-later
#
# nx2-flow, the menu: a shelf of the games found as NUP files on the card.
#
#   make                 the program for the console (ounce-devkit): out/nx2-flow.nro
#   make CONSOLE=switch1 the program for the Switch 1 (libnx, deko3d): out/switch1/nxflow.nro, for /switch/nxflow/
#   make preview         a PC program that renders the menu's screens from a pretend card, and
#                        the pictures themselves in out/preview/ (needs a PC g++ and Python + Pillow)
#   make nettest         a PC program that runs the file receiver with a folder for a card, to
#                        try it against a sender with no console, or against itself
#   make partstest       a PC program that checks how games kept in parts are listed and read
#                        (tools/test_parts.sh builds both, makes their pretend cards and runs them)
#   make nuptoctest      a PC program that checks the loader's holding of a NUP file's table of contents
#                        to its own size (with the sanitizers; `make nuptoctest SANITIZE=` without them)
#   make font            source/font_baked.h again (tools/bake_font.py)
#   make stylecheck      check that source/styles_builtin.h matches styles/
#   make clean

# The PC programs and their tests build with the PC's compiler; only the console program needs devkitPro.
HOST_GOALS := clean preview nettest partstest splittest nacptest copytest diagtest healthtest lz4btest nuptoctest initest kindtest savetest nspscantest font stylecheck
ifeq ($(strip $(DEVKITPRO)),)
ifneq ($(filter-out $(HOST_GOALS),$(or $(MAKECMDGOALS),all)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif
else ifeq ($(CONSOLE),switch1)
include $(DEVKITPRO)/libnx/switch_rules
else
include $(DEVKITPRO)/libounce/switch2_rules
endif

TARGET   := nx2-flow
TITLE    := nx2-flow
VERSION  := 0.9.3-beta.2
OUT      := out
SOURCES  := app covers diagnostics images library nup transfer nup_health extract compat_extract main_switch gpu style sound parts usb_switch pc_switch media plugins standin banner ctr
# The rules for a NUP file kept in parts are the game loader's own header: one place for both.
PARTS    := ../loader/runtime
HEADERS  := $(wildcard source/*.h) $(PARTS)/nupparts.h $(PARTS)/nup_title.h $(PARTS)/lz4b.h $(PARTS)/nup_toc.h

# (movies, Media: FFmpeg's own decoders on the CPU, from the Switch portlibs: built --enable-gpl, GPL-2.0-or-later as this menu)
FFMPEG   := -lavformat -lavcodec -lswscale -lswresample -lavutil -ldav1d -lbz2 -lz
ifeq ($(CONSOLE),switch1)
# The Switch 1 (CONSOLE=switch1): libnx, the menu drawn with deko3d (gpu_dk.cpp, its shaders compiled here by uam), USB drives
# through libusbhsfs (usb_switch1.cpp); the same menu otherwise, with no Switch 2 games.
OUT      := out/switch1
# (the Switch 1's is nxflow: /switch/nxflow/nxflow.nro, its game loader beside it)
TARGET   := nxflow
TITLE    := nxflow
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
DEFINES  := -D__SWITCH__ -DNX2FLOW_SWITCH1 -DNX2FLOW_VERSION=\"$(VERSION)\"
LIBDIRS  := $(PORTLIBS) $(LIBNX)
GL       := $(PORTLIBS)
LIBS     := $(FFMPEG) -ldeko3d -lnx
SOURCES  := $(subst usb_switch,usb_switch1,$(subst gpu,gpu_dk,$(SOURCES)))
else
ARCH     := $(SWITCH2_CPU) -mtp=soft -fPIE
DEFINES  := -D__SWITCH__ -D__SWITCH2__ -DNX2FLOW_VERSION=\"$(VERSION)\"
LIBDIRS  := $(PORTLIBS) $(LIBNX) $(DEVKITPRO)/portlibs/switch
# (the GPU: OpenGL ES through EGL, linked in from the Switch 2 portlibs: Mesa over OunceVK. gpu.cpp)
GL       := $(DEVKITPRO)/portlibs/switch2
LIBS     := $(FFMPEG) -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx
endif

INCLUDES := -I$(GL)/include $(foreach dir,$(LIBDIRS),-I$(dir)/include) -Isource -I$(PARTS)
# (the Switch 2 portlibs first: the Switch 1 ones have an EGL of their own, switch-mesa, which goes through nvdrv)
LIBPATHS := -L$(GL)/lib $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
CXXFLAGS := -g -O2 -Wall -ffunction-sections $(ARCH) $(DEFINES) $(INCLUDES) -std=gnu++20 -fno-rtti -fno-exceptions
LDFLAGS  := -specs=$(LIBNX)/switch.specs -g $(ARCH) -Wl,-Map,$(OUT)/$(TARGET).map
TOOLS    := $(DEVKITPRO)/tools/bin
# The console's own C: a game started through kaiHEN's LayeredFS (source/lfs/, shared with nx2-layered), and the zstd that
# unpacks a NUP file's game into a folder for it (the game loader's copy).
# (Zstandard 1.5.7, whole: its compressor writes the modules compat_extract.cpp takes out)
ZSTD     := third_party/zstd
ZSTD_C   := common/entropy_common common/error_private common/fse_decompress common/zstd_common common/xxhash \
            decompress/huf_decompress decompress/zstd_ddict decompress/zstd_decompress decompress/zstd_decompress_block \
            common/debug compress/fse_compress compress/hist compress/huf_compress compress/zstd_compress \
            compress/zstd_compress_literals compress/zstd_compress_sequences compress/zstd_compress_superblock \
            compress/zstd_double_fast compress/zstd_fast compress/zstd_lazy compress/zstd_ldm compress/zstd_opt compress/zstd_preSplit
CFLAGS   := -g -O2 -Wall -ffunction-sections $(ARCH) $(DEFINES) $(INCLUDES) -std=gnu11 -DZSTD_DISABLE_ASM -DXXH_NAMESPACE=ZSTD_
# The styles' JavaScript (style/): QuickJS-ng, MIT (third_party/quickjs, its LICENSE).
QJS      := third_party/quickjs
QJS_C    := quickjs libregexp libunicode dtoa
# A USB drive (experimental): usb/, its reader, with FatFs (BSD-style, usb/fatfs/LICENSE.txt), read-only.
USB_C    := usbms usbms_hs fatfs/ff fatfs/ffunicode
USB_O    := $(foreach u,$(USB_C),$(OUT)/usb/$(u).o)
ifeq ($(CONSOLE),switch1)
# (the Switch 1: libusbhsfs's ISC part, third_party/libusbhsfs, in place of usb/; and the deko3d shaders, built in)
UHS      := third_party/libusbhsfs
UHS_C    := $(patsubst $(UHS)/source/%.c,%,$(wildcard $(UHS)/source/*.c $(UHS)/source/fatfs/*.c $(UHS)/source/sxos/*.c))
USB_O    := $(foreach u,$(UHS_C),$(OUT)/uhs/$(u).o)
SHADERS  := vsh color_fsh layer_fsh picture_fsh piece_fsh quad_fsh box_fsh
USB_O    += $(foreach s,$(SHADERS),$(OUT)/shaders/$(s)_dksh.o)
endif
# (both consoles: the 32-bit module, rom32, put in a 32-bit game: its files from its NSP and its saves from the card)
USB_O    += $(OUT)/rom32_nso.o $(OUT)/ovl32_nso.o
OBJECTS  := $(foreach s,$(SOURCES),$(OUT)/$(s).o) $(OUT)/standin_nro.o $(OUT)/lfs_run.o $(OUT)/compat_core.o $(USB_O) $(foreach z,$(ZSTD_C),$(OUT)/zstd/$(z).o) $(foreach q,$(QJS_C),$(OUT)/qjs/$(q).o)
HEADERS  += $(wildcard source/lfs/*.h) $(wildcard source/usb/*.h)
.DEFAULT_GOAL := all

$(OUT)/extract.o: CXXFLAGS += -I$(ZSTD)
$(OUT)/banner.o: CXXFLAGS += -I$(ZSTD)
$(OUT)/style.o: CXXFLAGS += -I$(QJS)
$(OUT)/style.o: source/styles_builtin.h

# The menu's own styles, built in from styles/ (each folder's style.json and layout.js).
source/styles_builtin.h: tools/embed_styles.py $(wildcard styles/*/*)
	$(PYTHON) tools/embed_styles.py

# The stand-in for the homebrew menu (standin/, its own program), built in: Settings > Starting games installs it (standin.h).
STANDIN_NRO := standin/$(OUT)/hbmenu-standin.nro
$(STANDIN_NRO): standin/source/main.c standin/Makefile
	$(MAKE) -C standin CONSOLE=$(CONSOLE)

$(OUT)/standin_nro.o: source/standin_nro.S $(STANDIN_NRO) | $(OUT)
	$(CC) $(ARCH) -DSTANDIN_NRO='"$(STANDIN_NRO)"' -c $< -o $@

# (the 32-bit module that gives a 32-bit game its files from its NSP and its saves from the card, ../loader/rom32, built by its
# build.py with devkitARM and built in: extract.cpp writes it into a prepared game's exefs/ (Switch 1), lfs_run.c into a 32-bit
# game's at its start (Switch 2))
ROM32_NSO := ../loader/rom32/out/rom32.nso
$(ROM32_NSO): $(wildcard ../loader/rom32/*.c ../loader/rom32/*.h ../loader/rom32/*.S ../loader/rom32/*.ld ../loader/rom32/build.py)
	$(PYTHON) ../loader/rom32/build.py

$(OUT)/rom32_nso.o: source/rom32_nso.S $(ROM32_NSO) | $(OUT)
	$(CC) $(ARCH) -DROM32_NSO='"$(ROM32_NSO)"' -c $< -o $@

# (the 32-bit overlay module, ../loader/ovl32, built by its build.py with devkitARM and built in: lfs_run.c writes it into a 32-bit
# game's exefs/ at its start, with the game's overlay options)
OVL32_NSO := ../loader/ovl32/out/ovl32.nso
$(OVL32_NSO): $(wildcard ../loader/ovl32/*.c ../loader/ovl32/*.h ../loader/ovl32/*.S ../loader/ovl32/*.ld ../loader/ovl32/build.py ../loader/runtime/pace.h ../loader/runtime/font.bin)
	$(PYTHON) ../loader/ovl32/build.py

$(OUT)/ovl32_nso.o: source/ovl32_nso.S $(OVL32_NSO) | $(OUT)
	$(CC) $(ARCH) -DOVL32_NSO='"$(OVL32_NSO)"' -c $< -o $@

$(OUT)/lfs_run.o: source/lfs/lfs_run.c $(wildcard source/lfs/*.h) | $(OUT)
	$(CC) $(CFLAGS) -Wno-format-truncation -c $< -o $@

$(OUT)/compat_core.o: source/compat_core.c source/compat_core.h | $(OUT)
	$(CC) $(CFLAGS) -Wno-format-truncation -I$(ZSTD) -c $< -o $@

$(OUT)/usb/fatfs/%.o: source/usb/fatfs/%.c source/usb/ffconf.h
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Isource/usb -w -c $< -o $@

$(OUT)/usb/%.o: source/usb/%.c $(wildcard source/usb/*.h)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Isource/usb -Wextra -c $< -o $@

# The Switch 1's: libusbhsfs as its own Makefile builds it (BUILD_TYPE=ISC), and the shaders of gpu_dk.cpp, compiled by uam.
$(OUT)/uhs/%.o: $(UHS)/source/%.c $(wildcard $(UHS)/source/*.h $(UHS)/source/fatfs/*.h $(UHS)/source/sxos/*.h $(UHS)/include/*.h)
	mkdir -p $(dir $@)
	$(CC) -g -O2 -Wall -Wextra -Wno-implicit-fallthrough -Wno-unused-function -Wno-unused-but-set-variable -ffunction-sections -fdata-sections $(ARCH) \
		-I$(UHS)/include -I$(LIBNX)/include -I$(PORTLIBS)/include -DLIB_TITLE=\"libusbhsfs\" -DBUILD_TIMESTAMP=\"nx2-flow\" -D_GNU_SOURCE \
		-std=c23 -c $< -o $@

$(OUT)/shaders/%.dksh: source/shaders_dk/%.glsl
	mkdir -p $(dir $@)
	$(DEVKITPRO)/tools/bin/uam -s $(if $(filter vsh,$*),vert,frag) -o $@ $<

$(OUT)/shaders/%_dksh.o $(OUT)/shaders/%_dksh.h: $(OUT)/shaders/%.dksh
	cd $(OUT)/shaders && $(DEVKITPRO)/tools/bin/bin2s -a 256 -H $*_dksh.h $*.dksh > $*_dksh.s
	$(CC) $(ARCH) -c $(OUT)/shaders/$*_dksh.s -o $(OUT)/shaders/$*_dksh.o

$(OUT)/gpu_dk.o: CXXFLAGS += -I$(OUT)/shaders
$(OUT)/gpu_dk.o: $(foreach s,$(SHADERS),$(OUT)/shaders/$(s)_dksh.h)
$(OUT)/usb_switch1.o: CXXFLAGS += -I$(UHS)/include

$(OUT)/qjs/%.o: $(QJS)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -c $< -o $@

$(OUT)/zstd/%.o: $(ZSTD)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(ZSTD) -I$(ZSTD)/common -c $< -o $@

# The preview is built by the PC's own compiler, which is not the one the rules above set CXX to.
HOSTCXX  ?= g++
PYTHON   ?= python

.PHONY: all clean preview nettest partstest splittest nacptest copytest diagtest healthtest lz4btest nuptoctest initest font stylecheck kindtest savetest plugintest bannertest nspscantest
all: $(OUT)/$(TARGET).nro

# The test of the table of contents is built with the address and undefined-behaviour sanitizers, as the C side of the loader
# reads what a card gives it: `make nuptoctest SANITIZE=` builds it without them.
SANITIZE ?= -fsanitize=address,undefined

$(OUT):
	mkdir -p $@

$(OUT)/%.o: source/%.cpp $(HEADERS) | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/$(TARGET).elf: $(OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LIBPATHS) $(LIBS) -o $@

# (made again when the version here changes: the homebrew menu shows it)
$(OUT)/$(TARGET).nacp: Makefile | $(OUT)
	$(TOOLS)/nacptool --create "$(TITLE)" "Olmectron" "$(VERSION)" $@

$(OUT)/$(TARGET).nro: $(OUT)/$(TARGET).elf $(OUT)/$(TARGET).nacp icon.jpg
	$(TOOLS)/elf2nro $< $@ --nacp=$(OUT)/$(TARGET).nacp --icon=icon.jpg

PREVIEW_SOURCES := preview/main.cpp source/app.cpp source/covers.cpp source/diagnostics.cpp source/images.cpp source/library.cpp source/nup.cpp source/nup_health.cpp source/style.cpp source/sound.cpp source/parts.cpp source/media.cpp source/plugins.cpp source/standin.cpp source/banner.cpp source/ctr.cpp
HOSTCC   ?= gcc
PREVIEW_QJS := $(foreach q,$(QJS_C),$(OUT)/preview/qjs/$(q).o)
# (the zstd that reads RVZ files, for a disc's banner: its decompression only)
ZSTD_DEC := common/entropy_common common/error_private common/fse_decompress common/zstd_common common/xxhash \
            decompress/huf_decompress decompress/zstd_ddict decompress/zstd_decompress decompress/zstd_decompress_block
PREVIEW_ZSTD := $(foreach z,$(ZSTD_DEC),$(OUT)/preview/zstd/$(z).o)

$(OUT)/preview/zstd/%.o: $(ZSTD)/%.c
	mkdir -p $(dir $@)
	$(HOSTCC) -O2 -w -DZSTD_DISABLE_ASM -c $< -I$(ZSTD) -o $@

$(OUT)/preview/qjs/%.o: $(QJS)/%.c
	mkdir -p $(dir $@)
	$(HOSTCC) -O2 -w -c $< -o $@

$(OUT)/preview/preview$(EXE): $(PREVIEW_SOURCES) $(HEADERS) $(PREVIEW_QJS) $(PREVIEW_ZSTD) source/styles_builtin.h
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Isource -I$(PARTS) -I$(QJS) -I$(ZSTD) $(PREVIEW_SOURCES) $(PREVIEW_QJS) $(PREVIEW_ZSTD) -o $@

preview: $(OUT)/preview/preview$(EXE)
	rm -rf $(OUT)/preview/card $(OUT)/preview/*.ppm $(OUT)/preview/*.png
	$(PYTHON) tools/make_fake_card.py $(OUT)/preview/card
	$(OUT)/preview/preview$(EXE) $(OUT)/preview/card $(OUT)/preview
	$(PYTHON) tools/ppm_to_png.py $(OUT)/preview

# The file receiver itself, as it runs on the console, with a folder for a card.
nettest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Isource -I$(PARTS) preview/transfer_test.cpp source/transfer.cpp source/library.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/transfer_test$(EXE)

# The library's list of a pretend card with games in parts (tools/make_parts_card.py), checked.
partstest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Isource -I$(PARTS) preview/parts_test.cpp source/library.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/parts_test$(EXE)

# Cutting a file in parts and joining them (source/parts.cpp), whole and cut short, with parts of a few bytes.
splittest:
	rm -rf $(OUT)/preview/split
	mkdir -p $(OUT)/preview/split
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -pthread -Isource -I$(PARTS) preview/split_test.cpp source/parts.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/split_test$(EXE)
	$(OUT)/preview/split_test$(EXE) $(OUT)/preview/split

# Host unit tests for NACP parsing (format 0 uncompressed and FW 21.0.0+ format 1 DEFLATE).
nacptest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Isource -I$(PARTS) preview/nacp_test.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/nacp_test$(EXE)

# Host unit tests for atomic CopyFolder staging and write-error rollback.
copytest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Isource -I$(PARTS) preview/copy_test.cpp source/library.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/copy_test$(EXE)

# Host unit tests for the save manager (slot backups: make, list, restore, delete, safe restore).
savetest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource -I$(PARTS) preview/save_manager_test.cpp source/library.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/save_manager_test$(EXE)
	$(OUT)/preview/save_manager_test$(EXE)

# Host diagnostics and log tail viewer tests, on a PC.
ifeq ($(shell uname -s),Linux)
diagtest: DIAGTEST_FLAGS := -DFLOW_TEST_WRAP_STDIO -Wl,--wrap=fgetc,--wrap=fseek
endif
diagtest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource preview/diagnostics_test.cpp source/diagnostics.cpp $(DIAGTEST_FLAGS) -o $(OUT)/preview/diagnostics_test$(EXE)

# Pre-launch NUP health inspection tests, on a PC.
healthtest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource preview/health_test.cpp source/nup_health.cpp -o $(OUT)/preview/health_test$(EXE)

# Streaming LZ4B (NUP codec 2) decoder and LRU cache tests, on a PC.
lz4btest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -pthread -I$(PARTS) preview/lz4b_test.cpp -o $(OUT)/preview/lz4b_test$(EXE)

# The loader's holding of a NUP table of contents to its own size (../loader/runtime/nup_toc.h), on a PC. With the sanitizers
# as they are by default, or without: `make nuptoctest SANITIZE=`.
nuptoctest:
	mkdir -p $(OUT)/preview
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra $(SANITIZE) -I$(PARTS) preview/nup_toc_test.c -o $(OUT)/preview/nup_toc_test$(EXE)

# Host unit tests for kaiHEN's config (kaihen.ini [layeredfs] enabled + the layeredfs/disabled marker fall-back).
initest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource preview/kaihen_ini_test.cpp -o $(OUT)/preview/kaihen_ini_test$(EXE)
	$(OUT)/preview/kaihen_ini_test$(EXE)

# How NSP and XCI files are found, told apart and put together (game, update, DLC), by the menu and then by the game loader, on a
# pretend card of encrypted files made with made-up keys (needs Python's cryptography package).
nspscantest: $(PREVIEW_ZSTD)
	mkdir -p $(OUT)/preview
	rm -rf $(OUT)/preview/nsp_card
	$(PYTHON) tools/make_nsp_card.py $(OUT)/preview/nsp_card
	$(HOSTCC) -O2 -w -I$(PARTS) -c preview/pc_switch/aes_pc.c -o $(OUT)/preview/aes_pc.o
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -pthread -Ipreview/pc_switch -Isource -I$(PARTS) -I$(ZSTD) preview/nsp_scan_test.cpp source/extract.cpp source/library.cpp source/nup.cpp source/images.cpp $(OUT)/preview/aes_pc.o $(PREVIEW_ZSTD) -o $(OUT)/preview/nsp_scan_test$(EXE)
	$(HOSTCC) -O2 -w -I$(PARTS) -I../loader/tests '-DNX2_BESIDE_ROOT="$(OUT)/preview/nsp_card/nx2-flow"' ../loader/tests/nsp_beside_test.c -o $(OUT)/preview/nsp_beside_test$(EXE)
	$(OUT)/preview/nsp_scan_test$(EXE) $(OUT)/preview/nsp_card
	$(OUT)/preview/nsp_beside_test$(EXE) $(OUT)/preview/nsp_card

# Host unit tests for ClassifyKind (a game's kind from its program id, not its first word).
kindtest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource preview/kind_test.cpp -o $(OUT)/preview/kind_test$(EXE)
	$(OUT)/preview/kind_test$(EXE)

# Plugins (source/plugins.cpp) on a pretend card: their files, their games' disc images in each form, their arguments.
# A disc image's banner icon, on the computer: `make bannertest DISC_DIR=<folder> DISC=<file>` writes out/preview/banner.pam
# (eight of its frames side by side); WHAT=banner: its banner, four frames one below another, and how long one takes.
bannertest: $(PREVIEW_ZSTD)
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource -I$(PARTS) -I$(ZSTD) preview/banner_test.cpp source/banner.cpp source/ctr.cpp source/library.cpp source/nup.cpp source/images.cpp $(PREVIEW_ZSTD) -o $(OUT)/preview/banner_test$(EXE)
	$(OUT)/preview/banner_test$(EXE) "$(DISC_DIR)" "$(DISC)" $(OUT)/preview/banner.pam $(WHAT)

plugintest:
	mkdir -p $(OUT)/preview
	$(HOSTCXX) -std=gnu++20 -O2 -Wall -Wextra -Isource -I$(PARTS) preview/plugins_test.cpp source/plugins.cpp source/ctr.cpp source/library.cpp source/nup.cpp source/images.cpp -o $(OUT)/preview/plugins_test$(EXE)
	$(OUT)/preview/plugins_test$(EXE)

font:
	$(PYTHON) tools/bake_font.py

stylecheck:
	$(PYTHON) tools/embed_styles.py --check

clean:
	rm -rf $(OUT) standin/out
