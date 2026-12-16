SDK ?= $(firstword $(wildcard ./PrizmSDK $(HOME)/PrizmSDK $(HOME)/.t3/projects/castrack/.tools/PrizmSDK) $(HOME)/PrizmSDK)
CC := $(SDK)/bin/sh3eb-elf-gcc
MKG3A := $(SDK)/bin/mkg3a
FLAGS := -mb -m4a-nofpu -mhitachi -nostdlib -Os -Wall -I$(SDK)/include -Icompat -Ibuild -ffunction-sections -fdata-sections
SOURCES := src/full_player.c src/frame_pack.c src/asset_pack.c src/miniz/miniz_tinfl.c src/timeline_pack.c
.PHONY: all
all: DistHW/Rencas.g3a

build/art.stamp: tools/player_art.py tools/pixels.py
	python3 -B tools/player_art.py
	touch $@

DistHW/Rencas.g3a: $(SOURCES) $(wildcard src/*.h src/miniz/*.h compat/*.h) build/art.stamp scripts/g3a.py Makefile
	mkdir -p DistHW
	$(CC) $(FLAGS) $(SOURCES) -T$(SDK)/toolchain/prizm.x -Wl,-static -Wl,-gc-sections -L$(SDK)/lib -lc -lfxcg -lgcc -o build/player.bin
	$(MKG3A) -n basic:Rencas -i uns:build/unselected.png -i sel:build/selected.png build/player.bin $@
	python3 scripts/g3a.py --finish $@
