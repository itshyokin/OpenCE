"""port/linux/src/mcc_fmod.c: MCC's sound banks, on banks written here (no MCC files): the names, takes and pieces."""

import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = r"""
#include "mcc_fmod.h"
#include "xbox_adpcm.h"
#include "steam_workshop.h"
#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void platform_log(const char *format, ...) { (void)format; }
int steam_workshop_halo1_sound(const char *file, char *path, unsigned long size)
{
	FILE *f;
	snprintf(path, size, "banks/%s", file);
	if (!(f = fopen(path, "rb"))) return 0;
	fclose(f);
	return 1;
}
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void)
{
	struct mcc_fmod_sound sound;
	struct mcc_fmod_piece piece;
	unsigned char out[3600], expected[3600], done;
	FILE *bank = fopen("expected", "rb");
	CHECK(bank && fread(expected, 1, 720, bank) == 720);
	/* the original before the new one, whatever the case; the new one when the original has other takes */
	CHECK(mcc_fmod_find("Sound\\SFX\\bang", 2, 2, &sound) && sound.bank == 0 && sound.first == 1 && sound.count == 2);
	CHECK(mcc_fmod_find("sound\\sfx\\bang", 9, 9, &sound) && sound.bank == 4 && sound.count == 1);
	CHECK(!mcc_fmod_find("sound\\sfx\\none", 1, 1, &sound));
	CHECK(!mcc_fmod_find("sound\\sfx\\beyond", 1, 1, &sound));
	CHECK(mcc_fmod_frames(0, 1, 22050) == 1280 && !mcc_fmod_frames(0, 3, 22050) && !mcc_fmod_frames(9, 0, 22050));
	memset(&piece, 0, sizeof(piece));
	piece.sample = 1; piece.channels = 1; piece.rate = 22050; piece.frames = 1280;
	CHECK(mcc_fmod_size(&piece) == 720);
	/* as they are; from the middle; a piece of it; past its end, silent */
	mcc_fmod_read(&piece, 0, out, 720, &done); mcc_fmod_finish();
	CHECK(done && !memcmp(out, expected, 720));
	mcc_fmod_read(&piece, 100, out, 720, &done); mcc_fmod_finish();
	CHECK(done && !memcmp(out, expected + 100, 620) && !out[620] && !out[719]);
	piece.start = 640; piece.frames = 640;
	mcc_fmod_read(&piece, 0, out, 360, &done); mcc_fmod_finish();
	CHECK(done && !memcmp(out, expected + 360, 360));
	piece.start = 1280;
	mcc_fmod_read(&piece, 0, out, 360, &done); mcc_fmod_finish();
	CHECK(done && !out[0] && !memcmp(out, out + 1, 359));
	/* made stereo at twice the rate */
	piece.start = 0; piece.channels = 2; piece.rate = 44100; piece.frames = 2560;
	mcc_fmod_read(&piece, 0, out, mcc_fmod_size(&piece), &done); mcc_fmod_finish();
	{
		short block[XBOX_ADPCM_BLOCK_SAMPLES * 2];
		CHECK(done && xbox_adpcm_decode_block(out, 2, block, 1) && block[0] == block[1] && block[0] == 11);
	}
	return 0;
}
"""


def bank(samples, codec):
    table, data = b"", b""
    for body, frames in samples:
        table += struct.pack("<2I", 5 << 1 | (len(data) >> 5) << 7, frames << 2)
        data += body + bytes(-len(body) % 32)
    return struct.pack("<7I", 0x35425346, 1, len(samples), len(table), 0, len(data), codec).ljust(60, b"\0") + table + data


def index(entries):
    return struct.pack("<2I", 1, len(entries)) + b"".join(
        struct.pack("<I", len(name) + 1) + name.encode() + b"\0" + struct.pack("<2I", first, count)
        for name, first, count in entries)


def test_mcc_fmod(tmp_path):
    def body(value):
        return b"".join(struct.pack("<hBB", value, i % 40, 0) + bytes((value + i * 7 + j) & 0x77 for j in range(32))
                        for i in range(20))
    lists = tmp_path / "banks/lst"
    lists.mkdir(parents=True)
    (tmp_path / "banks/sounds_adpcm.fsb").write_bytes(bank([(body(3), 1280), (body(11), 1280), (body(5), 1280)], 7))
    (lists / "sounds_adpcm.lst.bin").write_bytes(index([("sound\\old_sfx\\zap", 0, 1), ("sound\\old_sfx\\bang", 1, 2),
                                                        ("sound\\old_sfx\\beyond", 2, 9)]))
    (tmp_path / "banks/sounds_debug.fsb").write_bytes(bank([(body(9), 1280)], 7))
    (lists / "sounds_debug.lst.bin").write_bytes(index([("sound\\sfx\\bang", 0, 1)]))
    # (one cut short is no bank)
    (tmp_path / "banks/sounds_music.fsb").write_bytes(bank([(body(9), 1280)], 7)[:62])
    (lists / "sounds_music.lst.bin").write_bytes(index([("sound\\sfx\\none", 0, 1)]))
    (tmp_path / "expected").write_bytes(body(11))
    (tmp_path / "test.c").write_text(PROGRAM)
    subprocess.run(["clang", "-m32", "-std=gnu11", "-w", f"-I{ROOT}/port/linux/src",
                    str(tmp_path / "test.c"),
                    str(ROOT / "port/linux/src/mcc_fmod.c"), str(ROOT / "port/third_party/celt/celt_0110.c"), "-lSDL3",
                    "-lm", "-o", str(tmp_path / "test")], check=True)
    result = subprocess.run([str(tmp_path / "test")], cwd=tmp_path, capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, result.stdout
