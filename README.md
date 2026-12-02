# Quarantine (GameTek / Imagexcel, 1994) reverse-engineering names and tools

Function names for four builds of **Quarantine**, plus the tools that produced them. Every function carries a name (0 `FUN_` placeholders left). The DOS and PlayStation builds are named by hand (2026-11-23, see below); the Saturn and 3DO names are provisional: string references and structural rules (size, callees), not verified behaviour. Nothing here has been rebuilt or behaviour-tested.

| Build | Program | Load base | Functions |
|---|---|---|---|
| DOS (DOS4GW LE, Watcom) | `Q.EXE` flattened | 0x10000 | 1447 |
| Sega Saturn JA ("Death Throttle") | `ADT.BIN` + IP.BIN | 0x06004000 / 0x06002000 | 1346 + 7 |
| 3DO | `launchme` (ARM BE) | 0x0 (assumed) | 986 |
| PlayStation JA ("Hard Rock Cab") | `SLPS_002.xx` (MIPS LE) | exe header t_addr | 1277 |

## Hand names (DOS and PlayStation)
`work/hand_q.txt` (DOS, 1447 functions) and `work/hand_SLPS_002.txt` (PlayStation, 1153 lines covering all 1277 functions with the library signature matches). One line per function: `0x<addr> func <name> hand <why>`. `funcinfo_q.tsv` / `funcinfo_SLPS_002.tsv` carry the same names with callees and string references.

- The names are descriptive guesses read from the decompiled code. None was verified by playing or by a rebuild.
- Many PlayStation names are generic (`foeA_Think`, `hud_DrawPartA`, `fx_ThinkE_<addr>`).
- PlayStation labels shared with DOS (`move_Collide`, `mission_Tick`, `task_RunAll`, `rand_Byte` and others) were matched by behaviour, not by code comparison.
- Region names only, not studied: 291 DOS runtime functions (`rt_`/`sos_`/`fp_`/`vga_<addr>`, Watcom runtime, HMI SOS sound driver, x87 emulator) from `tools/rtnames.py`, and 104 PlayStation PsyQ library functions (`etc_`/`gpu_`/`spu_`/`mdec_<addr>`) from `tools/psxlibnames.py`. The runtime and library names those two tools do give come from hints and debug strings, not from signatures.
- `tools/fdigest.py` prints the one-line-per-function digest used for the naming batches.

## Quarantine II: Road Warrior (DOS CD, 1995)
`work/hand_RWCD.txt` names all 2104 functions of `RWCD.bin` (the flattened DOS4GW LE executable, load base 0x10000), `funcinfo_RWCD.tsv` lists them with callees and string references, `src/q2dos/decomp_RWCD.c` is the decompiled output with the names applied (2026-11-25).

- 302 names carried over from Quarantine (DOS): Ghidra BSim matches (similarity >= 0.90) plus call-graph propagation (`tools/cgprop.py`).
- 542 Watcom runtime, HMI SOS and x87-fragment functions (`rt_`/`sos_`/`fp_`/`frag_`) named by a local LLM (Inkling 2 Mini) from the decompiled code (`tools/inkname.py`, comment `inkling guess`). Repeated names (e.g. `rt_empty_stub`) carry an `_<addr>` suffix. These are the least reliable names here.
- The rest (game code) is named by hand from the digest (`tools/fdigest.py`). Prefixes: `frag_` x87 split fragments, `rend_` asm renderer, `asm_` asm helpers, `vesa_` VESA video.
- All names are guesses from the code; none was verified by playing or by a rebuild. Runtime library signatures (2026-11-25): `omfsig.py` (FLIRT-style, from the Scorcher project) against the Open Watcom 1.9 and v2 DOS libraries matched 55 addresses: 27 agree with the names above, 17 were renamed (comment `omfsig` in `work/hand_RWCD.txt`). The hit rate is low because the game was built with a 1995 Watcom 10.x runtime. A second pass (2026-11-26) used the HMI SOS 3.x and Watcom 10 `CLIB3R` libraries shipped in the public [Actua Soccer source tree](https://github.com/Xrampino/Actua-Soccer/tree/master/LIBRARY): 134 functions renamed (43 `sos*`, 91 Watcom 10 runtime) and 4 from `EMU387.LIB` (`__int7*`, `__GETDS`; 2 new functions), 14 agree, 8 ambiguous skipped (comment `Actua Soccer libs`, with the old name). The other `sos_` names stay guesses.

Data format tools for the Road Warrior disc (2026-11-25; each script's docstring has the layout and the loader address in `RWCD.bin`):
- `tools/q2inst.py`: the installer archive `ROADWAR.1` + `IMAGE.DAT` (PKWARE DCL implode streams, a port of Mark Adler's blast.c). All 1520 files unpack at the listed size; `--check` compares them with the disc.
- `tools/q2misdec.py`: the XOR 0x55 text files (missions, `DATA/LEVEL.*`, `TEXT/*.ENC`, `PATHS/PATH.*`, ...).
- `tools/sprdec.py`: `.SPR` sprite sets to PNG sheets (fits all 602 files).
- `tools/sldec.py`: `CINEMA` slideshows (IMAGEX / GIF87a slides + 8-bit PCM).
- `tools/maskdec.py`: `MASKS` windscreen cut-outs (Mode X plane / 64 KiB bank span lists) to PNG (271 of 271 exact fit).
- `tools/bspdec.py`: `maps/*.BSP` wall/floor BSP trees; a search parser, since the file has no counts. Reads all 16 `.BSP`/`.BSK` files to the last byte.
- `tools/imgdec.py` (above) loads 340 of 345 Road Warrior `.IMG`/`.VGA` (byte 10 is the GIF screen flags byte: `MAINBG`/`SOUNDBG.VGA` use 0xF4, a 32-colour palette); the other 5 are empty 6-byte stubs.

## Contents
- `funcinfo_*.tsv`, `work/`: function lists and names.
- `tools/imgdec.py`: DOS `.IMG` ("IMAGEX" header, 256-colour palette, GIF-style LZW) to PNG. 39 of 44 files decode; `MISSIL0-4.IMG` are another variant.
- `tools/cmpdec.py`: Saturn `.CMP` (8bpp, 16x16 blocks of 8x8 tiles, palette at the end) to PNG. Width is not in the header; 320 is the default, other widths are unverified.
- `tools/operafs.py`: 3DO Opera file system extractor (2352-byte sectors).
- `tools/autodecomp/`: `autodecomp.py <game.zip> [--name N] [--out DIR]` does a whole first pass unattended: unzip, detect and extract disc images (Saturn, 3DO, ISO9660), find executables (DOS LE, PE, Saturn first-read SH-2, 3DO ARM), Ghidra headless import and function finding, provisional names, known asset conversion, `REPORT.md`. Tested on the three Quarantine builds above; the PE path is untested. Needs Ghidra (headless launcher path is set at the top of the script) and the Watcom cspec for DOS builds.

Paths inside the scripts are from the author's machine (`C:/Users/USER/...`); adjust them.

No game data is included. Research and preservation only.

## Decompiled code (`src/`)
Raw Ghidra decompiler output with the names applied, one file per program: `src/dos/decomp_q.c`, `src/psx/decomp_SLPS_002.c` (both with the hand names), `src/saturn/decomp_ADT.c` + `decomp_IP.c`, `src/3do/decomp_launchme.c` (provisional names), `src/q2dos/decomp_RWCD.c` (Quarantine II, all names). It is pseudo-C for reading and study: it does not compile and has not been checked against the running game.

## Godot port, work in progress (`port/`)
A Godot 4.7 project that draws the DOS game's city view from the original data files, compared pixel by pixel with the DOS build running in DOSBox. State on 2026-11-23: 85 stored camera poses in the first city, 84 differing pixels in total (320x200 each), 19 frames fully equal.

- `port/main.gd`, `port/shaders/*.gdshader`: renderer (integer ports of the DOS wall, floor, sprite and entity scalers), dash, radar.
- `port/tests/baseline.json`, `chk.json`: best pixel count and frame checksum per test pose. The DOS screenshots and level data behind them are not included.
- `tools/cityexport.py`, `entexport.py`, `animexport.py`, `areas.py`: build `port/data` and `port/areas` from your own copy of the DOS game. The port does not run without them.
- `tools/parity.py`, `regress.py`, `pp.py`, `chkparity.py`, `sceneparity.py`: the parity tests (DOSBox snapshot at a pose, port render at the same pose, diff, gate).

It is a renderer test bed, not a playable game yet. Script paths are again from the author's machine (`C:\Games\...`).

### Translated-game route (`--vmgpu`), December 2026
- `port/tools/recomp.py`, `recbuild.py`: translate the DOS game image (your own copy) to C; `port/native/` holds the host side (`qvm.c`, `qgame.c`, `qdos.c`, small 386 core `x86i.c`). The translated game code itself is not in this repository. Build: `tools/qdos_build.bat` (zig cc).
- `--vmgpu`: the translated game runs the logic and its own 2D; Godot's GPU renderer draws the 3D world from the game's memory.
- `tools/vsweep.py`: every frame of a key script, GPU frame vs the game's own software frame. `tools/vtriage.py <city> <frame>`: one-command triage of a bad frame. `tools/mkkeys.py`: key scripts.
- State: all 6 cities match pixel for pixel on the tested key scripts (24000 frames each) and the 490-case gate. Not covered yet: pickups, damage, missions, a boot-to-ending run.

