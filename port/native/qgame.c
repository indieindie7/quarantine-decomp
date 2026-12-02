/* qgame.c: Quarantine (Q.EXE) gameplay as DOS C. Included by qdos.c; self-test: zig cc -DQGAME_SELFTEST qgame.c.
   Memory = the DOS image (ghidra/bin/q.bin, base 0x10000) so every global keeps its DOS address and overlaps.
   Translated from ghidra/decomp_q.c, widths checked in asm (tools/qasm.py). Plan + open list: port/GAMEPLAY.md.
   NOT PORTED YET (calls left out, marked TODO): map_ReadTile, player_RamCheck,
   ent_DispatchHits, water_Update, shake_Update, player_EngineState (city exit), game_PauseCheck, player_TileDamage,
   mission_RunEvent / mission_Tick, game_HandleKeys. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define QG_BASE 0x10000
#define QG_SIZE 0xA0000
static uint8_t *qg_mem;
#define B(a) (*(uint8_t *)(qg_mem + (a) - QG_BASE))
#define W(a) (*(int16_t *)(qg_mem + (a) - QG_BASE))
#define D(a) (*(int32_t *)(qg_mem + (a) - QG_BASE))
#define KEY(sc) B(0x81208 + (sc)) /* key table 0x81208, index = scancode (kbd_AnyKey 0x32f.. scans 0x80) */

#include "x86i.c" /* DOS code interpreter (oracle); owns the flat memory xm */
#define QG_NATIVE /* qvm.c: env QVM_NATIVE=1 swaps verified hand functions into the VM run (qg_native_hooks) */
#include "qvm.c" /* the whole DOS game in the interpreter (boot, menus, play): ops 20-22 */
static int qg_load(const uint8_t *img, int n) {
	if (!qg_mem) { xm = (uint8_t *)calloc(1, XM_SIZE); if (xm) qg_mem = xm + QG_BASE; }
	if (!qg_mem || n > QG_SIZE) return 0;
	memset(qg_mem, 0, QG_SIZE); memcpy(qg_mem, img, n);
	return 1;
}

/* math_SinCosHeading 0x36f14: quarter table 0x77964 (sin * 2048, 1/16 deg). *p2 / *p3 as DOS. */
static int qg_sincos(int h, int16_t *p2, int16_t *p3) {
	int a = h % 0x1680, q, r; const int16_t *t = &W(0x77964);
	if (a < 0) a += 0x1680;
	q = a / 0x5a0; r = a % 0x5a0;
	if (a < 0x5a0) { *p2 = t[r]; *p3 = t[0x5a0 - r]; }
	else if (a < 0xb40) { *p2 = t[0x5a0 - r]; *p3 = -t[r]; }
	else if (a < 0x10e0) { *p2 = -t[r]; *p3 = -t[0x5a0 - r]; }
	else { *p2 = -t[0x5a0 - r]; *p3 = t[r]; }
	return q;
}
/* view_TransformPoint 0x37008 */
static void qg_view(int16_t h) { int16_t s, c; qg_sincos(h, &s, &c); D(0x7eabc) = -(int)s; D(0x7eab8) = c; }

/* player_ResetState 0x1a570 */
static void player_ResetState(void) {
	D(0x831c8) = 0; D(0x831bc) = 0; D(0x831d8) = 0; D(0x831dc) = 0;
	W(0x835c4) = (int16_t)0xff9c; W(0x835b8) = 1; W(0x835ae) = 0; W(0x835b0) = 3; W(0x835a8) = (int16_t)0xfc30;
	W(0x835c2) = 0x18b; W(0x835b6) = 1000; W(0x835b4) = 0x600; W(0x835c0) = 0x1e0;
}
/* timer_FrameRate 0x37528 */
static void timer_FrameRate(void) {
	if (0x11 < W(0x8357e)) {
		if (W(0x8357e) < 0x24) {
			W(0x8357c)++; W(0x8357e) -= 0x12;
			if (0x3b < W(0x8357c)) { W(0x83586)++; W(0x8357c) = 0; if (0x3b < W(0x83586)) { W(0x8358e)++; W(0x83586) = 0; if (99 < W(0x8358e)) W(0x8358e) = 0; } }
		} else W(0x8357e) = 0;
	}
}
/* kbd_AnyKey 0x32f.. (decomp 23795) */
static int kbd_AnyKey(void) { int i; for (i = 0; i < 0x80; i++) if (KEY(i)) { KEY(i) = 0; return 1; } return 0; }
/* fare_TimerTick 0x37b44: car drop / sink height list 0x7922e (rows of 0x34, end 99) -> 0x83238 */
static void fare_TimerTick(void) {
	if (W(0x835be) != 0) {
		if (W(0x7922e + (W(0x835be) - 1) * 0x34 + W(0x835a6) * 2) == 99) W(0x835be) = 0;
		else {
			D(0x83238) = W(0x7922e + (W(0x835be) - 1) * 0x34 + W(0x835a6) * 2); /* DOS: *(int *)(0x7922c + a6 * 2 + row) >> 16; index asm-unchecked. dword = camera z (city_Render: 0x8322c = 0x83238) */
			W(0x836ce)--;
			if (W(0x836ce) < 1) { W(0x835a6)++; W(0x836ce) = W(0x7f542); }
		}
	}
}
/* player_SpinUpdate 0x38538 */
static void player_SpinUpdate(void) {
	if (W(0x835ba) != 0) {
		if (W(0x835ac) == 1) { W(0x7eae0) += W(0x835ba) * 0x10; if (0x1670 < W(0x7eae0)) W(0x7eae0) -= 0x1680; }
		else { W(0x7eae0) -= W(0x835ba) * 0x10; if (W(0x7eae0) < 0) W(0x7eae0) += 0x1680; }
		W(0x835ba)--;
	}
}
/* player_SlideDecay 0x2c2fc */
static void player_SlideDecay(void) {
	int16_t v = 0, s, c;
	if (W(0x836a8) != 0) {
		qg_sincos(W(0x836c0) << 4, &s, &c);
		D(0x830a4) += (int16_t)((int)s * (int)W(0x836a8) >> 0xf);
		D(0x830a0) += (int16_t)((int)W(0x836a8) * (int)c >> 0xf);
		v = W(0x836a8) - W(0x7f850); if (v < 0) v = 0;
	}
	W(0x836a8) = v;
}
/* obj_LoadDat 0x32190 (decomp 23048): OBJn.DAT text (n = level word 0x836ca): byte - 0x30 stored from 0x7edb0; LF starts the next row
   (DOS reads one more byte after the LF as the row's first; ptr table 0x7eed0[row], row 0 = 0x7edb0); 'O' ends; more than 0x102 reads = exit. */
static void obj_LoadDat(const uint8_t *t, int n) {
	int p = 0x7edb0, row = 1, i = 0, cnt = 0; uint8_t c;
	D(0x7eed0) = 0x7edb0;
	for (;;) {
		if (i >= n) break;
		c = t[i++];
		if (c == 'O') break;
		if (0x100 < cnt++) break;
		if (c == '\n') { if (i >= n) break; c = t[i++]; D(0x7eed0 + row * 4) = p; row++; }
		B(p) = (uint8_t)(c - 0x30); p++;
	}
}
/* player_ReadGear 0x2c3b0 (decomp 19217, switch asm 0x2c3da + jump table 0x2c398 read 11-27): really the OBJECT HIT effect.
   Record 0 of the list city_DrawList 0x46ec4 fills (0x832d0: screen x, page, frame; count 0x836ae): effect = OBJn.DAT[page][frame].
   4/5/6 slide (speed >> 2, x1, x2), 7 stop, 8 stop + bounce, 9 slow. 1-3 have no reader in Q.EXE. Push maths from the decomp (asm 0x2c4b8 unread). */
static void player_ReadGear(void) {
	int e, v, t, dx, dy;
	W(0x836b6) = 0; W(0x836b4) = 0;
	if (!(0 < W(0x836ae))) return;
	e = B((int)D(0x7eed0 + W(0x832d2) * 4) + W(0x832d4));
	switch (e) {
	case 4: case 5: case 6:
		v = e == 4 ? W(0x835cc) >> 2 : (e == 5 ? W(0x835cc) : (int16_t)(W(0x835cc) * 2));
		t = W(0x83580); if (t == 0) t = 1; /* PORT: DOS divides by the tick word as is */
		if (v < 1) {
			if (W(0x832d0) < 1) { dx = (D(0x7eab8) * v) / t; dy = (D(0x7eabc) * v) / t; }
			else { dx = -((D(0x7eab8) * v) / t); dy = -((D(0x7eabc) * v) / t); }
		} else {
			if (W(0x832d0) < 0) { dx = -((D(0x7eab8) * v) / t); dy = -((D(0x7eabc) * v) / t); }
			else { dx = (D(0x7eab8) * v) / t; dy = (D(0x7eabc) * v) / t; }
		}
		W(0x836b4) = (int16_t)(dx >> 7); W(0x836b6) = (int16_t)(dy >> 7);
		D(0x830a4) += W(0x836b4); D(0x830a0) += W(0x836b6);
		break;
	case 7:
		if (W(0x83676) == 1) W(0x83650) = 5;
		else { W(0x835cc) = 0; D(0x831c8) = 0; }
		break;
	case 8:
		if (W(0x83676) == 1) W(0x83650) = 5;
		else { W(0x835cc) = (int16_t)((W(0x835cc) >> 1) - W(0x835cc)); D(0x831c8) = (int)W(0x835cc) << 8; }
		break;
	case 9:
		if (0xa00 < D(0x831c8)) { D(0x831c8) += W(0x7f8e0) * -0x32; if (D(0x831c8) < 0x3c00) D(0x831c8) = 0x3c00; }
		break;
	}
}
/* math_Atan2Deg 0x36db0 (decomp 26436): degrees of (p1 = "x", p2 = "y"); table words at 0x79024. Returns p2 when no branch sets it (DOS). */
static int qg_atan(int16_t p1, int p2) {
	int16_t s = (int16_t)p2; int a, b;
	if (p1 != 0 || s != 0) {
		a = p1 < 0 ? -(int)p1 : (int)p1; b = s < 0 ? -(int)s : (int)s;
		if (a < b) {
			p2 = W(0x79024 + ((a << 8) / b) * 2);
			if (p1 < 0 && -1 < s) p2 += 0x5a;
			else if (p1 < 0 && s < 0) p2 = 0x10e - p2;
			else if (p1 < 0 || -1 < s) p2 = 0x5a - p2;
			else p2 += 0x10e;
		} else {
			if (b == a) { if (0 < p1 && 0 < s) return 0x2d; if (p1 < 0 && 0 < s) return 0x87; if (p1 < 0 && s < 0) return 0xe1; return 0x13b; }
			p2 = W(0x79024 + ((b << 8) / a) * 2);
			if (p1 < 0 && -1 < s) return 0xb4 - p2;
			if (p1 < 0 && s < 0) return p2 + 0xb4;
			if (0 < p1 && s < 0 && p2 != 0) return 0x168 - p2;
		}
	}
	return p2;
}
/* City walls for move_Collide, sent by the port (op 4) instead of the DOS heap structs (block table 0x7aeb8, wall rec 20 B).
   Wall = QW ints: n, angle, dx, dy, h, px, py, z, ti, then (file, tile) of its FIRST texture entry for each of the 4 sets. */
#define QW 17
static int qc_w, qc_h, qc_nb, *qc_cells, *qc_bw, *qc_bn, *qc_walls;
static int qc_dos; /* 1 = VM run: move_Collide reads the DOS level heap (cells 0x830a8, width 0x8356c, block ptrs 0x7aeb8, wall rec 20 B, tex bytes) */
static int qc_set(const int *d, int nd) { /* [w, h, nb, 180 flags (15 rows x 12), w*h cells, per block: nW, nW * (n, dx, dy, h, px, py, z, ti, 8 tex ints)] */
	int i, j, k, p, tot = 0, w, h, nb;
	if (nd < 3 + 180) return 0;
	w = d[0]; h = d[1]; nb = d[2]; p = 3;
	for (i = 0; i < 15; i++) for (j = 0; j < 12; j++) B(0x7f3a8 + i * 14 + j) = (uint8_t)d[p++]; /* TEXTURE<n>.DAT rows, 14 bytes each in DOS */
	free(qc_cells); free(qc_bw); free(qc_bn); free(qc_walls);
	qc_cells = (int *)malloc(sizeof(int) * w * h); memcpy(qc_cells, d + p, sizeof(int) * w * h); p += w * h;
	qc_bw = (int *)calloc(nb + 1, sizeof(int)); qc_bn = (int *)calloc(nb + 1, sizeof(int));
	for (i = 0, k = p; i < nb; i++) { tot += d[k]; k += 1 + d[k] * 16; }
	qc_walls = (int *)malloc(sizeof(int) * QW * (tot + 1));
	for (i = 0, k = 0; i < nb; i++) {
		qc_bn[i] = d[p++]; qc_bw[i] = k;
		for (j = 0; j < qc_bn[i]; j++, k++, p += 16) {
			int *r = qc_walls + k * QW;
			r[0] = d[p]; r[2] = d[p + 1]; r[3] = d[p + 2]; r[4] = d[p + 3]; r[5] = d[p + 4]; r[6] = d[p + 5]; r[7] = d[p + 6]; r[8] = d[p + 7];
			r[1] = qg_atan((int16_t)r[2], -r[3]); /* DOS loader value: 0 dx+, 270 dy+, 180 dx-, 90 dy- (NOTES 11-22); diagonals by the DOS atan, loader code unread */
			memcpy(r + 9, d + p + 8, sizeof(int) * 8);
		}
	}
	qc_w = w; qc_h = h; qc_nb = nb;
	return tot;
}
/* box_OverlapInt 0x494fc */
static int box_OverlapInt(int p1, int p2, int p3, int p4, int p5, int p6) {
	if (((p1 < p3 || p4 + p3 < p1) && (p3 < p1 || p1 < p3)) || ((p2 < p5 || p6 + p5 < p2) && (p5 < p2 || p2 < p5))) return 0;
	return 1;
}
/* move_Collide 0x48e14 (decomp 41107-41339; result block asm 0x492bc-0x493c2: ecx = param_1 kept over the sincos call). */
static int qg_mcn, qg_mc[24][4]; /* DEBUG */
static int move_Collide(int x, int y, int mx, int my) { if (qg_mcn < 24) { qg_mc[qg_mcn][0] = x; qg_mc[qg_mcn][1] = y; qg_mc[qg_mcn][2] = mx; qg_mc[qg_mcn][3] = my; qg_mcn++; }
	int pass = 2, a, lo, hi, cx, cy, basex, basey, lx, ly, cmx = mx, cmy = my, m88 = mx, i, both;
	if (mx == 0 && my == 0) return 0;
	if (!qc_cells && !qc_dos) return 0;
	a = (int16_t)qg_atan((int16_t)-(int16_t)my, -(int)(int16_t)mx);
	lo = a - 0x5b; hi = a + 0x5b;
	if (lo < 0) lo = a + 0x10d;
	if (0x167 < hi) hi = a - 0x10d;
	cx = x >> 9; cy = y >> 9;
	basex = (int)(((uint32_t)x >> 8 & 0xfffffe) << 8); basey = (int)(((uint32_t)y >> 8 & 0xfffffe) << 8);
	lx = x & 0x1ff; ly = y & 0x1ff;
	while (0 < (int16_t)pass--) {
		int cell, bi, set, nw, rd[QW], dw = 0, dt = 0; const int *r;
		if (qc_dos) { /* decomp 41156-41174, loop step 41295-41299 */
			int bp;
			cell = W(D(0x830a8) + cx * 2 + W(0x8356c) * cy * 2); set = ((int16_t)cell >> 8) & 3;
			bp = D(0x7aeb8 + (int16_t)(cell & 0x7f) * 4); nw = (bp && 0 < W(bp)) ? W(bp) : 0; r = rd;
			if (nw) { dw = D(bp + 4); dt = D(bp + 0x24) + W(bp + 0x20) * set * 2 + W(bp + 0xc) * 2; }
		} else {
			cell = (cx >= 0 && cy >= 0 && cx < qc_w && cy < qc_h) ? qc_cells[cx + cy * qc_w] : 0;
			bi = (int16_t)(cell & 0x7f) - 1; set = ((int16_t)cell >> 8) & 3; nw = (bi >= 0 && bi < qc_nb) ? qc_bn[bi] : 0;
			r = nw ? qc_walls + qc_bw[bi] * QW : 0;
		}
		for (i = 0; i < nw; i++, r += qc_dos ? 0 : QW) {
			if (qc_dos) {
				if (i) { if (W(dw + 0x10) < 0) dt += (int8_t)B(dw) * 2 - 2; dw += 20; dt += 2; }
				rd[0] = (int8_t)B(dw); rd[1] = W(dw + 2); rd[2] = W(dw + 4); rd[3] = W(dw + 6); rd[4] = W(dw + 8); rd[5] = W(dw + 10); rd[6] = W(dw + 12); rd[7] = W(dw + 14);
				rd[9 + set * 2] = B(dt); rd[10 + set * 2] = B(dt + 1);
			}
			int file = r[9 + set * 2], tile = r[10 + set * 2], fl = B(0x7f3a8 + file * 14 + tile);
			if (!(W(0x8369e) < r[7] && r[7] - r[4] < W(0x8369e))) continue;
			both = !((lo < hi && lo < r[1] && r[1] < hi) || (hi < lo && (lo < r[1] || r[1] < hi)));
			if ((fl & 2) != 0 || !both) {
				int wxl = r[2] * (int8_t)r[0], wyl = (int8_t)r[0] * r[3], wx = r[5], wy = r[6];
				int tx = lx, ty = ly, tmx = cmx, tmy = cmy, hx, hy, hit = 0;
				if (wxl < 0) { wx += wxl; wxl = -wxl; }
				if (wyl < 0) { wy += wyl; wyl = -wyl; }
				if (cmx < 0) { tx = cmx + lx; tmx = -cmx; }
				if (cmy < 0) { ty = ly + cmy; tmy = -cmy; }
				if (((wx <= tx && tx <= wxl + wx) || (tx <= wx && wx <= tx + tmx)) && ((wy <= ty && ty <= wyl + wy) || (ty <= wy && wy <= ty + tmy))) {
					int ex = r[2] * (int8_t)r[0], ey = (int8_t)r[0] * r[3];
					hx = r[5]; hy = r[6];
					if (ex == 0) {
						D(0x832c4) = cmx == 0 ? 0 : ((hx - lx) * my) / m88;
						hy = D(0x832c4) + ly; hit = 1;
					} else if (ey == 0) {
						D(0x832c8) = cmy == 0 ? 0 : ((hy - ly) * m88) / my;
						hx = D(0x832c8) + lx; hit = 1;
					} else {
						int sw, sm, c0;
						if (m88 == 0) m88 = 1;
						sw = (ey * 0x400) / ex; sm = (int)((uint32_t)my << 10) / m88;
						c0 = hy - (sw * hx >> 10);
						if (sm == sw) sw++;
						D(0x832c8) = (int)((((y & 0x1ff) - ((int)((x & 0x1ff) * sm) >> 10)) - c0) * 0x400) / (sw - sm);
						D(0x832c4) = c0 + (sw * D(0x832c8) >> 10);
						if (ex < 0) { hx += ex; ex = -ex; }
						if (ey < 0) { hy += ey; ey = -ey; }
						if (box_OverlapInt(D(0x832c8), D(0x832c4), hx, ex, hy, ey) && box_OverlapInt(D(0x832c8), D(0x832c4), tx, tmx, ty, tmy)) { hy = D(0x832c4); hx = D(0x832c8); hit = 1; }
					}
					if (hit) {
						int16_t s, c, wa = (int16_t)r[1];
						D(0x832c8) = hx + basex; D(0x832c4) = hy + basey;
						W(0x836a2) = wa;
						if (both) { wa += 0xb4; W(0x836a2) = wa; if (0x167 < wa) W(0x836a2) = wa - 0x168; } /* asm 0x49302-0x49325 */
						qg_sincos(W(0x836a2) << 4, &s, &c);
						D(0x831f4) = (D(0x832c8) - x) * 8 - (((int)s << 6) >> 0xb);
						D(0x831f0) = (D(0x832c4) - y) * 8 - (((int)c << 6) >> 0xb);
						W(0x836c4) = (int16_t)file; W(0x836b8) = (int16_t)tile;
						if ((fl & 8) == 0) return 1;
					}
					D(0x832c8) = D(0x832c4);
				}
			}
		}
		if (cmx + lx < 0x200 && ly + cmy < 0x200 && -1 < cmx + lx && -1 < ly + cmy) return 0;
		i = cmx + lx;
		if (i < 0x200) { if (i < 0) { cx--; basex -= 0x200; lx = 0x200; cmx = i; } }
		else { lx = 0; cx++; basex += 0x200; cmx = i - 0x200; }
		i = ly + cmy;
		if (i < 0x200) { if (i < 0) { basey -= 0x200; ly = 0x200; cy--; cmy = i; } }
		else { basey += 0x200; cy++; ly = 0; cmy = i - 0x200; }
	}
	return 0;
}
/* trail_Reset 0x2c290: the 5 probe points = player position */
static void trail_Reset(void) { int i; for (i = 0; i < 5; i++) { D(0x82e78 + i * 8) = D(0x83230); D(0x82e7c + i * 8) = D(0x83234); } }
/* player_Damage 0x384b8: shield word 0x8234c first (shift table 0x793f4 by shield type 0x82348). Verified vs DOS by the fn oracle (tile damage path) 11-29. */
static void player_Damage(int16_t n) {
	if (W(0x8234c) != 0) {
		W(0x8234c) -= n;
		n = n >> (W(0x793f4 + W(0x82348) * 2) & 0x1f);
		if (n < 0) n = 0;
		if (W(0x8234c) < 1) { W(0x82348) = 0; W(0x8234c) = 0; }
	}
	W(0x836d0) -= n;
	if (W(0x836d0) < 0) W(0x836d0) = 0;
	{ int16_t f = (int16_t)(W(0x7ea12) + n); W(0x7ea12) = f >= W(0x7f554) ? W(0x7f554) : f; } /* player_AddDamageFlash 0x35454 (asm read 11-29) */
}
/* player_Drive 0x2c648 (decomp 19314-19485): 5 probe points 0x78 ahead (motion heading -400, +400, -0xd0, +0xd0, 0),
   each swept from its last free spot (0x82e78) by move_Collide; hit = push out, then graze turn or bounce + damage.
   TODO shake_Update(0), snd_Play(0x10). */
static void player_Drive(void) {
	int16_t a24, a20, sVar1, sVar6, h[5], lo, hi, wa; int f8[10], i, r = 0, sx = D(0x831f4), sy = D(0x831f0);
	W(0x836b8) = 99; W(0x836c4) = 99;
	if (W(0x836a8) == 0) {
		if ((int)W(0x836b4) + (int)W(0x835c8) == 0 && (int)W(0x836b6) + (int)W(0x835c6) == 0) return;
		sVar1 = W(0x835c6) + W(0x836b6); sVar6 = W(0x835c8) + W(0x836b4);
	} else {
		qg_sincos(W(0x836c0) << 4, &a24, &a20);
		a24 = (int16_t)((int)a24 * (int)W(0x836a8) >> 0xf) + W(0x835c8) + W(0x836b4);
		a20 = (int16_t)((int)W(0x836a8) * (int)a20 >> 0xf) + W(0x835c6) + W(0x836b6);
		sVar1 = a20; sVar6 = a24;
		if (a24 == 0 && a20 == 0) return;
	}
	sVar1 = (int16_t)(qg_atan(sVar1, sVar6) * 0x10);
	h[0] = sVar1 - 400; h[1] = sVar1 + 400; h[2] = sVar1 - 0xd0; h[3] = sVar1 + 0xd0; h[4] = sVar1;
	for (i = 0; i < 5; i++) { if (h[i] < 0) h[i] += 0x1680; else if (0x167f < h[i]) h[i] -= 0x1680; }
	if (sVar1 < 0) sVar1 += 0x1680; else if (0x1670 < sVar1) sVar1 -= 0x1680;
	for (i = 0; i < 5; i++) {
		qg_sincos(h[i], &a24, &a20);
		f8[i * 2] = (a24 * 0x78 >> 0xb) + (D(0x830a4) >> 3);
		f8[i * 2 + 1] = ((int)a20 * 0x78 >> 0xb) + (D(0x830a0) >> 3);
	}
	W(0x8369e) = (int16_t)D(0x83238);
	for (i = 0; i < 5; i++) {
		int16_t dx = (int16_t)f8[i * 2] - W(0x82e78 + i * 8), dy = (int16_t)f8[i * 2 + 1] - W(0x82e7c + i * 8);
		r = 0;
		if (dx != 0 || dy != 0) r = move_Collide(f8[i * 2], f8[i * 2 + 1], -(int)dx, -(int)dy);
		if ((int16_t)r != 0) { sx = D(0x831f4); sy = D(0x831f0); break; }
	}
	D(0x831f4) = sx; D(0x831f0) = sy; /* DOS: uninitialised stack when nothing was hit; the port keeps the old values */
	W(0x8369e) = 0;
	if ((int16_t)r == 0) { for (i = 0; i < 5; i++) { D(0x82e78 + i * 8) = f8[i * 2]; D(0x82e7c + i * 8) = f8[i * 2 + 1]; } return; }
	D(0x830a0) += sy; D(0x830a4) += sx; W(0x836a8) = 0;
	sVar1 >>= 4; lo = sVar1 - 0x2d; hi = sVar1 + 0x2d;
	if (lo < 0) lo = sVar1 + 0x13b;
	if (0x167 < hi) hi = sVar1 - 0x13b;
	wa = W(0x836a2);
	if ((hi <= lo || wa <= lo || hi <= wa) && (lo <= hi || (wa <= lo && hi <= wa))) { W(0x7eae0) += (i == 0) ? 0x50 : -0x50; return; }
	if (0x30 < W(0x835cc)) player_Damage(W(0x835cc) >> 7);
	W(0x835c6) = 0; W(0x835c8) = 0;
	sVar1 = -(int16_t)(D(0x835ca) >> 0x12); W(0x835cc) = sVar1;
	D(0x831c8) = (int)sVar1 << 8; D(0x831dc) = 0;
}

/* player_Move 0x1a608. Keys: 0x48 up = gas, 0x50 down = brake, 0x4b left, 0x4d right, 0x38 alt. */
static void player_Move(void) {
	int16_t s1c, s20, sVar1, sVar2; int iVar3, iVar4 = W(0x83580), k, bc;
	/* (*0x83078)() input device read: keyboard = key table already set */
	qg_sincos(D(0x831bc) >> 2, &s20, &s1c);
	s1c >>= 3; s20 >>= 3;
	if (s1c < 0) s1c = -s1c;
	if (s20 < 0) s20 = -s20;
	if (KEY(0x48) == 0 || W(0x836de) != 0) {
		if (KEY(0x50) == 0 || W(0x836de) != 0) {
			D(0x831dc) = 0;
			if (D(0x831c8) < 0) { D(0x831c8) += W(0x835b8) * 0x100; if (0 < D(0x831c8)) D(0x831c8) = 0; }
			if (0 < D(0x831c8)) { D(0x831c8) += W(0x835b8) * -0x100; if (D(0x831c8) < 0) D(0x831c8) = 0; }
		} else {
			D(0x831c8) += (W(0x835a8) / iVar4) * 0x40;
			if (D(0x831c8) < W(0x835c4) * 0x100) D(0x831c8) = W(0x835c4) * 0x100;
		}
	} else {
		sVar2 = (int16_t)(D(0x835ca) >> 0x15); if (sVar2 < 0) sVar2 = 0;
		iVar3 = ((int)s1c * (int)W(0x7556c + sVar2 * 2)) / iVar4; /* asm 0x1a6a7: [eax*2 + 0x7556a] >> 16 */
		D(0x831c8) += iVar3;
		if (D(0x831c8) < 0) D(0x831c8) += iVar3;
	}
	if (D(0x831c8) < W(0x835c4) * 0x100) D(0x831c8) = W(0x835c4) * 0x100;
	sVar2 = (int16_t)((uint32_t)D(0x831c8) >> 8);
	W(0x835cc) = sVar2;
	if (W(0x836de) == 0) {
		int done = 0;
		if (KEY(0x38) == 0 && KEY(0x4b) != 0) {
			W(0x835ae) += (int16_t)((int)W(0x835b6) / iVar4);
			if (W(0x835c0) < W(0x835ae)) W(0x835ae) = W(0x835c0);
			k = 1;
		} else if (KEY(0x38) != 0 || KEY(0x4d) == 0) {
			if (0 < W(0x835ae)) { W(0x835ae) -= (int16_t)((int)W(0x835b4) / iVar4); if (W(0x835ae) < 0) W(0x835ae) = 0; }
			k = 1;
		} else {
			W(0x835ae) = (int16_t)((int)W(0x835ae) - (int)W(0x835b6) / iVar4);
			if ((int)W(0x835ae) < -(int)W(0x835c0)) W(0x835ae) = -W(0x835c0);
			k = 0;
			if (W(0x835ae) < 1) done = 1;
			else { W(0x835ae) -= (int16_t)((int)W(0x835b4) / iVar4); if (-1 < W(0x835ae)) done = 1; }
		}
		if (k) { /* LAB_0001a869 */
			if (-1 < W(0x835ae)) done = 1;
			else { W(0x835ae) += (int16_t)((int)W(0x835b4) / iVar4); if (W(0x835ae) < 1) done = 1; }
		}
		if (!done) W(0x835ae) = 0;
	}
	/* LAB_0001a893 */
	if (D(0x831dc) == 0 || W(0x835ae) == 0) {
		if (sVar2 < 0xb) { W(0x7eae0) += (int16_t)(D(0x831bc) >> 2); D(0x831d8) = 0; D(0x831bc) = 0; }
		else {
			if (D(0x831bc) != 0) { if (D(0x831bc) < 1) D(0x831d8) += D(0x7948c) / iVar4; else D(0x831d8) -= D(0x7948c) / iVar4; }
			if ((D(0x831cc) ^ D(0x831bc)) < 0) {
				D(0x831d8) >>= 1;
				if ((0 < D(0x831d8) && D(0x831d8) < (D(0x7948c) / iVar4) * 2) || (D(0x831d8) < 0 && (D(0x7948c) / iVar4) * -2 < D(0x831d8))) { D(0x831d8) = 0; D(0x831bc) = 0; }
			}
		}
	} else D(0x831d8) += ((W(0x835ae) * 3 * (int)s1c) / D(0x79488)) / iVar4 >> 4;
	D(0x831cc) = D(0x831bc);
	iVar3 = D(0x831bc) + (D(0x831d8) << 4) / iVar4;
	sVar1 = (int16_t)D(0x79490) * 0x10;
	bc = D(0x79490) * 0x40;
	if (bc < iVar3) { sVar1 = (int16_t)D(0x79490) * -0x10; W(0x7eae0) += (int16_t)(iVar3 >> 2) + sVar1; iVar3 = bc; }
	else { bc = D(0x79490) * -0x40; if (!(bc <= iVar3)) { W(0x7eae0) += (int16_t)(iVar3 >> 2) + sVar1; iVar3 = bc; } }
	D(0x831bc) = iVar3;
	sVar2 = W(0x7eae0) + (int16_t)(((int)sVar2 * (int)W(0x835ae)) / iVar4 >> 6);
	W(0x7eae0) = sVar2;
	if (0x166f < sVar2) W(0x7eae0) = sVar2 - 0x1680;
	if (W(0x7eae0) < 0) W(0x7eae0) += 0x1680;
	qg_view(W(0x7eae0));
	W(0x835c6) = (int16_t)((D(0x7eab8) * (int)W(0x835cc)) / (int)W(0x83580) >> 7);
	W(0x835c8) = (int16_t)(-((D(0x7eabc) * (int)W(0x835cc)) / (int)W(0x83580)) >> 7);
	if (W(0x836cc) != 0) { player_ReadGear(); player_Drive(); }
	D(0x830a0) += W(0x835c6);
	D(0x83230) = (D(0x830a4) + W(0x835c8)) >> 3;
	D(0x830a4) += W(0x835c8);
	D(0x83234) = D(0x830a0) >> 3;
}
/* player_EngineState 0x2ca94 (decomp 19487-19548, asm read 11-29): really the BAY ENTRY check. Speed word 0x835cc >= 0: position 0x83230 / 0x83234 back by velocity >> 3
   (player_Move rebuilds both next tick), then the city's bay list (ptr 0x76a14[city 0x836ca]: s16 wall bank, wall index, kind; end 99) against the wall hit this tick
   (0x836c4 / 0x836b8 from move_Collide); enter when the wall angle 0x836a2 lies inside player heading +-30 deg. Kind 0x835b2: 1 repair, 3 weapon -> mode 0x835bc = 1
   (shop_EnterBays), 4 -> 3 (exit_Enter), 10..14 -> level_Change (TODO, not ported: mode stays 0, kind left in 0x835b2). */
/* map_ReadTile 0x2ccc4 (asm read 11-29): tile word under (x, y) -> 0x83562 raw, 0x83560 tile & 0x7f, 0x83572 (word >> 8) & 3, 0x8356e = word table 0x82f70[tile] */
static int map_ReadTile(int x, int y) {
	int p = D(0x830a8) + (x >> 9) * 2 + W(0x8356c) * (y >> 9) * 2, v = W(p), t = v & 0x7f, k = (v >> 8) & 3;
	W(0x83562) = (int16_t)v; W(0x83560) = (int16_t)t; W(0x8356e) = W(0x82f70 + t * 2); W(0x83572) = (int16_t)k; return k;
}
/* shake_Update 0x383dc (asm read 11-29): counter 0x8359a walks row 0x8359c * 0x20 of word table 0x79350 (end 99), adds to camera z 0x83238; step timer 0x793f2 reload 0x7f752 */
static void shake_Update(void) {
	int16_t dx = W(0x8359a), cx = W(0x793f2); int a = W(0x8359c) * 0x20;
	if (dx) { D(0x83238) += W(0x79350 + a + dx * 2); cx--; if (cx < 0) { dx++; if (W(0x79350 + a + dx * 2) == 99) dx = 0; else cx = W(0x7f752); } }
	W(0x793f2) = cx; W(0x8359a) = dx;
}
/* Floor height queries over the block quad list: block = D(0x7aeb8 + tile * 4), count W(block + 0xc), records D(block + 0x10) of 0x12 bytes (signed bytes: 3 = height / 4, 6 7 = x0 y0, 12 13 = x1 y1 in 32-unit steps; flipped quads use 15 16 / 9 10).
   math_DistTest3 0x479e4 (asm read 11-29): lowest top (h * 4 + 0x14) at or above z, 0 = none. math_Dist2D 0x47af4: highest top. math_Dist2DB 0x47bec: highest underside (h * 4 - 0x14) at or below the player z, flipped quads, player cell. Dist2D / Dist2DB from the decomp; all three checked by the fn oracle. */
#define SB(a) ((int)(int8_t)B(a))
static int qg_blk(int x, int y) { return D(0x7aeb8 + (W(D(0x830a8) + (x >> 9) * 2 + W(0x8356c) * (y >> 9) * 2) & 0x7f) * 4); }
static int math_DistTest3(int x, int y, int z) {
	int b = qg_blk(x, y), lx = x & 0x1ff, ly = y & 0x1ff, r, i, h; int16_t best = 32000;
	if (!b) return 0;
	for (r = D(b + 0x10), i = 0; i < W(b + 0xc); i++, r += 0x12) {
		if (SB(r + 7) >= SB(r + 0xd) || lx < SB(r + 6) * 32 || SB(r + 7) * 32 > ly || lx > SB(r + 12) * 32 || SB(r + 13) * 32 < ly) continue;
		h = SB(r + 3) * 4 + 0x14; if (h < best && h >= z) best = (int16_t)h;
	}
	return best == 32000 ? 0 : best;
}
static int math_Dist2D(int x, int y) {
	int b = qg_blk(x, y), lx = x & 0x1ff, ly = y & 0x1ff, r, i, h; int16_t best = -32000;
	if (!b) return 0;
	for (r = D(b + 0x10), i = 0; i < W(b + 0xc); i++, r += 0x12) {
		if (SB(r + 7) >= SB(r + 0xd) || lx < SB(r + 6) * 32 || SB(r + 7) * 32 > ly || lx > SB(r + 12) * 32 || SB(r + 13) * 32 < ly) continue;
		h = SB(r + 3) * 4 + 0x14; if (best < h) best = (int16_t)h;
	}
	return best == 32000 ? 0 : best;
}
static int math_Dist2DB(void) {
	int x = D(0x83230), y = D(0x83234), b = qg_blk(x, y), lx = x & 0x1ff, ly = y & 0x1ff, r, i, h; int16_t best = -32000;
	if (!b) return 0;
	for (r = D(b + 0x10), i = 0; i < W(b + 0xc); i++, r += 0x12) {
		if (SB(r + 0xd) >= SB(r + 7) || lx < SB(r + 15) * 32 || SB(r + 16) * 32 > ly || lx > SB(r + 9) * 32 || SB(r + 10) * 32 < ly) continue;
		h = SB(r + 3) * 4 - 0x14; if (best < h && h <= D(0x83238)) best = (int16_t)h;
	}
	return best == 32000 ? 0 : best;
}
/* snd_Play 0x52686 stand-in: ids started this tick, host reads and clears (sound engine not ported) */
static int qg_snd[16], qg_nsnd; static X86 *qg_cpu; /* qg_cpu set = running as a native hook inside the VM: play through the DOS sound code */
/* qg_dos: inside the VM (qg_cpu set) run a DOS function that is not hand-ported yet; alone = no-op (TODO per caller) */
static void qg_dos(uint32_t a) { if (qg_cpu) { X86 sv = *qg_cpu; long long n; const char *e; uint32_t ip; x86_call(qg_cpu, a, 200000000); n = qg_cpu->n; e = qg_cpu->err; ip = qg_cpu->ip0; *qg_cpu = sv; qg_cpu->n = n; if (e) { qg_cpu->err = e; qg_cpu->ip0 = ip; } } }
static void snd_Play(int id) {
	if (qg_cpu) { X86 sv = *qg_cpu; long long n; const char *e; uint32_t ip; qg_cpu->r[XA] = (uint32_t)id; x86_call(qg_cpu, 0x52686, 2000000); n = qg_cpu->n; e = qg_cpu->err; ip = qg_cpu->ip0; *qg_cpu = sv; qg_cpu->n = n; if (e) { qg_cpu->err = e; qg_cpu->ip0 = ip; } return; }
	if (qg_nsnd < 16) qg_snd[qg_nsnd++] = id;
}
/* spr_LoadBank 0x3925c("wave.spr" 0x72c38, 0x7eaf0) stand-in: qg_wave = load wanted (host loads the bank); as a native hook the DOS loader runs */
static int qg_wave;
static void qg_load_wave(void) {
	if (qg_cpu) { X86 sv = *qg_cpu; long long n; const char *e; uint32_t ip; qg_cpu->r[XA] = 0x72c38; qg_cpu->r[XD] = 0x7eaf0; x86_call(qg_cpu, 0x3925c, 50000000); n = qg_cpu->n; e = qg_cpu->err; ip = qg_cpu->ip0; *qg_cpu = sv; qg_cpu->n = n; if (e) { qg_cpu->err = e; qg_cpu->ip0 = ip; } return; }
	qg_wave = 1;
}
/* water_Update 0x37c00 (asm read 11-29): sinking (0x7922c != 0): z += 2 until 0x32 under the highest top, then 0x83706 = 2 (drowned). Water tile (city 3 tile 0x67 / 0x70, city 2 tile 0x29,
   8..0x1f8 inside the tile): 0x7922a = 1, z falls 2 per tick to level -0x5c / -200. Else floor 0x836d8 = lowest of 4 corner probes (heading +-400, +0x9b0, +0xcd0, 100 units) and the centre, then fall / bounce (0x83590, 0x8359e, 0x835a0, 0x835a2). */
static void water_Update(void) {
	static const int16_t off[4] = {-400, 400, 0x9b0, 0xcd0};
	int x = D(0x83230), y = D(0x83234), lv, c, i; int16_t a, b, h, cx = 0, ax, city, tile, fl, r;
	D(0x830c0) = D(0x830a8) + (x >> 9) * 2 + W(0x8356c) * (y >> 9) * 2; map_ReadTile(x, y);
	if (W(0x7922c)) {
		ax = (int16_t)(math_Dist2D(x, y) - 0x14);
		if (ax < D(0x83238)) { W(0x7922c) = 2; D(0x831c8) = 0; }
		D(0x83238) += 2;
		if (ax + 0x32 < D(0x83238)) B(0x83706) = 2;
		return;
	}
	W(0x7922a) = 0; city = W(0x836ca); tile = W(0x83560);
	if ((city == 3 && (tile == 0x67 || tile == 0x70)) || (city == 2 && tile == 0x29)) {
		a = (int16_t)(x % 0x200); b = (int16_t)(y % 0x200);
		if (a > 7 && a < 0x1f9 && b > 7 && b < 0x1f9) {
			W(0x7922a) = 1; lv = city == 3 && tile == 0x67 ? -0x5c : -200;
			if (lv >= D(0x83238)) return;
			D(0x83238) -= 2;
			if (lv > D(0x83238)) D(0x83238) = lv + 10;
			return;
		}
	}
	for (i = 0; i < 4; i++) {
		h = (int16_t)(W(0x7eae0) + off[i]);
		if (i == 0) { if (h < 0) h = (int16_t)(h + 0x1680); } else if (h >= 0x1680) h = (int16_t)(h - 0x1680);
		qg_sincos(h, &a, &b);
		ax = (int16_t)(math_DistTest3(x + (a * 100 >> 11), y + (b * 100 >> 11), D(0x83238)) - 0x14);
		if (ax < W(0x836d8) - 0x14) ax = W(0x836d8);
		if (i == 0 || ax < cx) cx = ax;
	}
	ax = (int16_t)(math_DistTest3(x, y, D(0x83238)) - 0x14);
	if (ax < cx) cx = ax;
	W(0x836d8) = cx;
	if (W(0x835a2) < 0) { r = (int16_t)math_Dist2DB(); if (r && D(0x83238) - r < 0x32) { W(0x8359e) = 0; W(0x835a2) = 1; } }
	if (W(0x83590) == 0) {
		fl = W(0x836d8);
		if (fl > D(0x83238) && W(0x7922c) != 2) W(0x8359e) += W(0x7f890);
		else { W(0x8359e) = 0; D(0x83238) = fl; if (W(0x8356e) == 0x10 && W(0x7922c) == 0) { D(0x7eaf0) = D(0x830fc); W(0x7922c) = 1; qg_load_wave(); } }
		c = D(0x83238) + (D(0x8359c) >> 22); D(0x83238) = c; fl = W(0x836d8);
		if (fl < c) { D(0x83238) = fl; W(0x8359e) = 0; if (W(0x8356e) == 0x10 && W(0x7922c) == 0) { W(0x7922c) = 1; D(0x7eaf0) = D(0x830fc); qg_load_wave(); } }
	}
	if (W(0x83590) == 0) return;
	if (W(0x835a2) < 0) {
		D(0x83238) -= D(0x8359c) >> 22;
		if (W(0x836e4) == 0) W(0x8359e) -= 0xc0;
		if (W(0x8359e) < 0) { W(0x8359e) = 0; W(0x835a2) = 1; }
		return;
	}
	D(0x83238) += D(0x8359c) >> 22;
	if (W(0x8359e) < 0x300) W(0x8359e) += 0xc0;
	fl = W(0x836d8);
	if (fl > D(0x83238)) return;
	W(0x835a0)--;
	if (W(0x835a0) <= 0) { D(0x83238) = fl; W(0x83590) = 0; return; }
	if (W(0x8359a) == 0) { W(0x8359c) = 4; W(0x8359a) = 1; }
	D(0x83238) = fl; W(0x8359e) = (int16_t)(W(0x835a0) * 2); W(0x83590) = 0; W(0x835a2) = -1;
}
/* Entities: table 0x7f9d0, 0x7c bytes each: +4 z (s16), +8 x, +0xc y, +0x24 kind, +0x28 sub kind, +0x3e half size (0 = no box), +0x42 half height, +0x44 byte, +0x46 hit points, +0x48 alive.
   Active id list 0x82ea8 (20 words). The player's probe entity id = byte 0x836fe. All asm read 11-29. */
#define ENT(id) (0x7f9d0 + (id) * 0x7c)
static int rand_Byte(void) { int i = (W(0x91414) + 1) & 0xff; W(0x91414) = (int16_t)i; return B(0x7ad8e + i); } /* 0x479c0 */
/* msg_Add 0x33560: first free of 12 slots at 0x7e880 (x, y, picture ptr, timer; x -1 = free); picture = table 0x7775c[kind * 3 + pick], pick -1 = random of 3 */
static void msg_Add(int kind, int pick) {
	int sl, q;
	for (sl = 0; sl < 12 && D(0x7e880 + sl * 16) != -1; sl++) ;
	if (sl == 12) return;
	q = 0x7e880 + sl * 16;
	if ((int16_t)pick == -1) pick = rand_Byte() % 3;
	D(q + 8) = D(0x7775c + (int16_t)kind * 12 + (int16_t)pick * 4); W(q + 0xc) = W(0x7f542);
	if ((int16_t)kind == 2) { snd_Play(0x14); D(q) = rand_Byte() % 200 + 0x3c; D(q + 4) = 0x8a; return; }
	D(q) = rand_Byte() % 100 * 2 + 0x28; D(q + 4) = rand_Byte() % 0x3c + 0x46;
}
static int ent_BoxOverlap(int a, int b) { /* 0x495c0: boxes x / y +- half size (+0x3e), z +- half height (+0x42) */
	int ha = W(a + 0x3e), va = W(a + 0x42), hb = W(b + 0x3e), vb = W(b + 0x42);
	int ax = D(a + 8) - ha, ay = D(a + 0xc) - ha, az = W(a + 4) - va, bx = D(b + 8) - hb, by = D(b + 0xc) - hb, bz = W(b + 4) - vb;
	if (!((bx <= ax && ax <= bx + 2 * hb) || (bx >= ax && bx <= ax + 2 * ha))) return 0;
	if (!((ay >= by && ay <= by + 2 * hb) || (by >= ay && by <= ay + 2 * ha))) return 0;
	if (!((az >= bz && az <= bz + 2 * vb) || (bz >= az && bz <= az + 2 * va))) return 0;
	return 1;
}
static int ent_FindHit(int id) { /* 0x2d05c: first listed live entity with a box that overlaps entity id, else -1 */
	int i, e;
	for (i = 0; i < 0x14; i++) { e = W(0x82ea8 + i * 2); if (W(ENT(e) + 0x48) && e != id && W(ENT(e) + 0x3e) && ent_BoxOverlap(ENT(id), ENT(e))) return e; }
	return -1;
}
static void cur_PlaceAheadOfPlayer(int a, int dist) { /* 0x33da4: probe entity x / y = player + dist along heading + a * 16 */
	int p = ENT((int8_t)B(0x836fe)), h = W(0x7eae0) + (int16_t)a * 16; int16_t sx, sy;
	if (h > 0x1670) h -= 0x1680;
	if (h < 0) h += 0x1680;
	qg_sincos(h, &sx, &sy);
	D(p + 8) = D(0x83230) + (sx * dist >> 11); D(p + 0xc) = D(0x83234) + (sy * dist >> 11);
}
/* cell_NearView 0x496a8: entity box against the player box (x - 0x20 .. + 0x40, y same, z - 10 .. + 0x14) */
static int cell_NearView(int a) {
	int ha = W(a + 0x3e), va = W(a + 0x42), ex = D(a + 8) - ha, ey = D(a + 0xc) - ha, ez = W(a + 4) - va, px = D(0x83230) - 0x20, py = D(0x83234) - 0x20, pz = D(0x83238) - 10;
	if (!((px >= ex && px <= ex + 2 * ha) || (ex >= px && ex <= px + 0x40))) return 0;
	if (!((ey <= py && py <= ey + 2 * ha) || (ey >= py && ey <= py + 0x40))) return 0;
	if (!((pz >= ez && pz <= ez + 2 * va) || (ez >= pz && ez <= pz + 0x14))) return 0;
	return 1;
}
/* shake_Start 0x38450, flash_Start 0x38474 (decomp 27393, 27408) */
static void shake_Start(int16_t n) { if (W(0x8359a) == 0) { W(0x8359a) = 1; W(0x8359c) = n; } }
static void flash_Start(int16_t n) { if (W(0x83590) == 0) { W(0x8359e) = (int16_t)(n << 4); W(0x83590) = 1; W(0x835a2) = -1; W(0x835a0) = (int16_t)((int16_t)(n << 4) >> 3); } }
/* kind 7 handler 0x22d74 (asm read 11-29): live pickup-like entity touched -> dies, timer from speed */
static void ent_Kind7_OnHit(int e) { int p = ENT((int16_t)e);
	if (W(p + 0x46) > 0) { B(p + 0x20) = 0; W(p + 0x4a) = W(0x7eae0); W(p + 0x3e) = 0; W(p + 0x46) = 0; W(p + 0x4c) = (int16_t)((D(0x835ca) >> 0x13) + 4); snd_Play(0x10); } }
/* kind 8 handler 0x22dd8 (asm read 11-29): hazard, 4 damage + shake + flash 0x14, once per 10 tick timer +0x34 */
static void ent_Kind8_OnHit(int e) { int p = ENT((int16_t)e);
	if (W(0x82e70 + W(p + 0x36) * 2) == 4 && W(p + 0x34) == 0) { W(p + 0x34) = 0xa; player_Damage(4); shake_Start(0); flash_Start(0x14); } }
/* cur_SetVelHeading 0x33a7c (asm read 11-29): current entity velocity +0x10 / +0x12 = sin / cos of heading * speed table 0x7f750[idx] >> 11 (negative idx = reverse) */
static void cur_SetVelHeading(int h, int idx) { int q = ENT((int8_t)B(0x836fe)), v; int16_t a, b;
	qg_sincos((int16_t)h, &a, &b);
	v = (int16_t)idx < 0 ? -(int)W(0x7f750 + -(int16_t)idx * 2) : (int)W(0x7f750 + (int16_t)idx * 2);
	W(q + 0x10) = (int16_t)((int)a * v >> 0xb); W(q + 0x12) = (int16_t)(v * (int)b >> 0xb); }
/* kind 5 projA_OnHit 0x20ccc, kind 6 projB_OnHit 0x20e70, kind 10 projD_OnHit 0x21260 (asm read 11-29); 0x4407c = explRemove_Think */
static void projA_OnHit(int e) { int p = ENT((int16_t)e);
	if (W(p + 0x48) != 3) { W(p + 0x48) = 3; W(p + 0x16) = (int16_t)(W(p + 0x16) << 2); D(p) = 0x4407c; player_Damage(W(0x98f16)); shake_Start(0); flash_Start(0x1e); } }
static void projBD_OnHit(int e, int d) { int p = ENT((int16_t)e), c;
	if (W(p + 0x48) == 3) return;
	cur_SetVelHeading(W(0x7eae0), (int16_t)((D(0x835ca) >> 0x13) + 0x18));
	c = ENT((int8_t)B(0x836fe));
	if (!d) W(p + 0x4c) = (int16_t)(D(0x835ca) >> 0x13);
	W(p + 0x4a) = W(0x8363c); W(p + 4) += d ? 4 : 0x1c; W(p + 0x16) = (int16_t)(W(p + 0x16) * 2);
	D(p + 8) += D(c + 0xe) >> 16; W(p + 0x48) = 3; if (d) B(p + 0x20) = 0;
	D(p + 0xc) += D(c + 0x10) >> 16;
	if (d) D(p) = 0x4407c;
	shake_Start(0); player_Damage(W(0x98f16)); }
/* ent_BearingClass 0x145b0 (asm read 11-29): angle entity -> player (plus drift 0x835c6 / c8) minus heading: 1 = front, 2, 0, 3 */
static int ent_BearingClass(int e) { int p = ENT((int16_t)e); int16_t dx = (int16_t)(W(p + 8) - W(0x83230) + W(0x835c8)), dy = (int16_t)(W(p + 0xc) - W(0x83234) + W(0x835c6)), s;
	s = (int16_t)((int16_t)qg_atan(dy, dx) - (D(0x7eade) >> 0x14));
	if (s < 0) s += 0x168;
	if (s > 0x168) s -= 0x168;
	if (s >= 0x13b || s <= 0x2d) return 1;
	if (s < 0x88) return 2;
	if (s < 0xe2) return 0;
	return 3; }
/* kind 0 handler 0x22420 (asm read 11-29): first touch = halve speed, knock timer +0x4c; touched again while timer runs = 12 damage */
static void obj0_OnHit(int e) { int p = ENT((int16_t)e), s;
	if (W(p + 0x4c) != 0) { W(p + 0x46) = 0; player_Damage(0xc); shake_Update(); return; }
	if ((int16_t)ent_BearingClass(e) == 1) snd_Play(0x10);
	W(p + 0x4a) = W(0x7eae0); s = D(0x835ca) >> 16; W(p + 0x4c) = (int16_t)((s >> 2) + 0x10); D(0x831dc) = 0;
	W(0x835cc) = (int16_t)(s - (s >> 1)); W(0x835c6) = 0; W(0x835c8) = 0; D(0x831c8) = (D(0x835ca) >> 16) << 8; }
static int task_Alloc(int h, int cls);
static int qg_wname; /* weapon_ShowName glyph draw request (gfx_GlyphF 0x25f4b not ported): host reads and clears */
/* weapon_ShowName 0x3448c */
static void weapon_ShowName(void) { int n; W(0x8363a) = 0; qg_wname = 1; W(0x8138c)--; n = (int16_t)task_Alloc(0x44a08, 2); if (n) B(ENT(n) + 0x20) = 0; }
/* ent_AimAtPlayer 0x13808 (asm read 11-29; really the collision impulse): entity mass +0x68 vs player mass 10 -> motion heading 0x836c0 + speed 0x836a8 */
static void ent_AimAtPlayer(int e) { int p = ENT((int16_t)e), m = W(p + 0x68), a, b, sx, sy;
	if (W(0x8363a) == 1 && ent_BearingClass(e) == 1) { weapon_ShowName(); shake_Start(0); W(p + 0x46) = 0; }
	a = D(0x835c6) >> 0x13; sx = ((2 * (int)W(p + 0x10) - a) * m + a * 10) / (m + 10);
	b = D(0x835c4) >> 0x13; sy = ((2 * (int)W(p + 0x12) - b) * m + b * 10) / (m + 10);
	W(0x836c0) = (int16_t)qg_atan((int16_t)sy, (int16_t)sx);
	W(0x836a8) = (int16_t)(int)sqrt((double)(sy * sy + sx * sx));
	D(0x831c8) = 0; W(0x83610) = 0; W(0x835cc) = 0; W(p + 0x4e) = 0; }
/* kind 4 handler ent_OnHit 0x1d544 (asm read 11-29, GAMEPLAY "ENT_ONHIT READ"). snd_PlayHitAt 0x52908 = one rand_Byte + snd_PlayVol (stand-in: snd_Play of id 1..3) */
static void ent_OnHit(int e) { int p = ENT((int16_t)e), k = W(p + 0x28), r, v;
	if (k == 0xb) { if (W(p + 0x46) > 0) ent_AimAtPlayer(e); return; }
	if (k == 2 || k == 1) return;
	if (W(p + 0x70) != 0) { if (W(0x836bc) > 0) W(0x836bc)--; else if (W(0x836bc) < 0) W(0x836bc) = 0; W(p + 0x70) = 0; }
	snd_Play(rand_Byte() % 3 + 1);
	shake_Start(0);
	W(p + 0x36) = 0; W(p + 0x52) = (int16_t)(D(0x7eade) >> 0x14); W(p + 0x3e) = 0;
	if (W(p + 0x5c) != 0 || k == 3 || k == 10 || k == 4) { W(p + 0x4c) = (int16_t)(D(0x835ca) >> 0x13); W(p + 0x48) = 2; }
	else if (W(0x835cc) > 0xb4) { W(p + 0x48) = 2; W(p + 0x4c) = (int16_t)(D(0x835ca) >> 0x1f); }
	else {
		r = rand_Byte() & 1;
		if (!r) { W(p + 0x48) = 3; v = (D(0x835ca) >> 0x13) + 0x20; }
		else { int es; W(p + 0x48) = 7; W(p + 0x34) = (int16_t)-W(0x7f546 + (rand_Byte() & 1) * 2); es = D(0x835ca); v = (es >> 0x13) + 0x10 + rand_Byte() % 8; }
		W(p + 0x4c) = (int16_t)v; msg_Add(1, -1); msg_Add(1, -1); msg_Add(1, -1);
	}
	W(0x835cc) = (int16_t)(W(0x835cc) >> 1); W(p + 0x28) = 2; }
/* event_ReleaseEnt 0x207b8 */
static void event_ReleaseEnt(int e) { int p = ENT((int16_t)e); if (W(p + 0x70) != 0) { if (W(0x836bc) > 0) W(0x836bc)--; else if (W(0x836bc) < 0) W(0x836bc) = 0; W(p + 0x70) = 0; } }
/* math_HeadingQuadrant 0x2c250 */
static int math_HeadingQuadrant(int16_t a) { if (a >= 0x870 && a <= 0xd70) return 0xb40; if (a >= 0x2d0 && a <= 0x870) return 0x5a0; if (a >= 0xd70 && a <= 0x13b0) return 0x10e0; return 0; }
/* player_SpinStart 0x38598 */
static void player_SpinStart(int16_t n, int16_t dir) { if (n >= W(0x835ba)) W(0x835ac) = dir; W(0x835ba) = (int16_t)(W(0x835ba) + n); }
static int qg_isqrt(uint32_t v) { return (int32_t)v < 0 ? (int)0x80000000 : (int)sqrt((double)(int32_t)v); } /* fild + fsqrt + 0x5330c + fistp */
/* kind 3 handler ent_AiSteer 0x13fac (asm read 11-29): ram between player and entity (mass +0x68 vs 10, positions in 1/256 steps), result by bearing class */
static void ent_AiSteer(int e) { int p = ENT((int16_t)e), m = W(p + 0x68), a, b, q1, q2, r1, r2, bc, h1, h2, s, t, x, y;
	if (W(p + 0x48) == 9) { shake_Start(0); event_ReleaseEnt(e); W(p + 0x48) = 3; B(p + 0x20) = 0; return; }
	if (W(p + 0x48) == 3) return;
	if (W(0x8363a) == 1 && ent_BearingClass(e) == 1) { weapon_ShowName(); shake_Start(0); event_ReleaseEnt(e); W(p + 0x48) = 3; B(p + 0x20) = 0; return; }
	x = W(p + 0x10); a = (int)W(0x835c8) << 5; q1 = (m * ((x << 9) - a) + 10 * a) / (10 + m); r1 = a + q1 - (x << 8);
	y = W(p + 0x12); b = (int)W(0x835c6) << 5; q2 = (((y << 9) - b) * m + 10 * b) / (10 + m); r2 = b + q2 - (y << 8);
	W(p + 0x5a) = (int16_t)qg_atan((int16_t)r2, (int16_t)r1);
	W(p + 0x58) = (int16_t)qg_isqrt((uint32_t)r2 * (uint32_t)r2 + (uint32_t)r1 * (uint32_t)r1);
	W(0x836c0) = (int16_t)qg_atan((int16_t)q2, (int16_t)q1);
	W(0x836a8) = (int16_t)qg_isqrt((uint32_t)q2 * (uint32_t)q2 + (uint32_t)q1 * (uint32_t)q1);
	B(p + 0x59) += 4; W(p + 0x58) = (int16_t)(W(p + 0x58) >> 1);
	B(0x836a9) += 4; W(0x836a8) = (int16_t)(W(0x836a8) >> 1);
	bc = (int16_t)ent_BearingClass(e);
	h1 = (int16_t)math_HeadingQuadrant((int16_t)(W(p + 0x52) << 4)); h2 = (int16_t)math_HeadingQuadrant((int16_t)(D(0x7eade) >> 16));
	if (W(0x835cc) > 0xc0 || W(0x836a8) > 0xc0 || W(p + 0x4c) > 0x10 || W(p + 0x58) > 0x10) snd_Play(0x10);
	s = (int16_t)(D(0x835ca) >> 0x16); if (s > 5) s = 5;
	if (bc == 1) {
		int d = W(p + 0x4c);
		if (d == 0) { W(p + 0x64) = 0; W(p + 0x4e) = 0; W(p + 0x2a) = 0; W(p + 0x46) = (int16_t)(W(p + 0x46) - s); W(p + 0x48) = 8; t = D(0x835ca) >> 0x13; W(0x835cc) = 0; B(p + 0x21) = (uint8_t)t; D(0x831c8) = 0; B(p + 0x44) = 8; return; }
		if (h1 == h2) { t = (int16_t)(D(0x836a6) >> 0x14); W(0x836a8) = 0; W(0x835cc) = (int16_t)t; W(p + 0x4c) = (int16_t)(d + 2); D(0x831c8) = t << 8; return; }
		t = (int16_t)(h1 + 0xb40); if (t > 0x1670) t = (int16_t)(t - 0x1680);
		if (t == h2) {
			if (W(p + 0x68) >= 0xf && W(p + 0x4c) > 4) msg_Add(0, 0);
			W(0x835cc) = 0; W(p + 0x4c) = 0; W(p + 0x4e) = 0; B(p + 0x44) = 8; W(p + 0x46) = (int16_t)(W(p + 0x46) - s); D(0x831c8) = 0; W(p + 0x48) = 0x13;
			player_SpinStart((int16_t)((int16_t)rand_Byte() % 4 + 2), 1); return; }
		B(p + 0x44) = 8; W(p + 0x64) = 0; W(p + 0x2a) = 0; t = D(0x835ca) >> 0x13; W(p + 0x4e) = 0; W(0x835cc) = 0; W(p + 0x46) = (int16_t)(W(p + 0x46) - s); B(p + 0x21) = (uint8_t)t; D(0x831c8) = 0; W(p + 0x48) = 8; return;
	}
	if (bc == 0) {
		if (W(p + 0x4c) > 0x10) player_SpinStart((int16_t)((int16_t)rand_Byte() % 4 + 4), 1);
		W(0x835cc) = (int16_t)(W(0x835cc) + (W(p + 0x4c) << 3)); W(p + 0x4e) = (int16_t)0xfff4; W(p + 0x48) = 0x13; D(0x831c8) = (D(0x835ca) >> 16) << 8; W(p + 0x4c) = 0; return;
	}
	if (W(p + 0x4c) > 8) msg_Add(0, 0);
	if (W(p + 0x4c) > 0xc) player_SpinStart((int16_t)(W(p + 0x4c) >> 2), (int16_t)(bc == 2 ? -1 : 1));
	a = (int)W(p + 0x68) / 10; b = D(p + 0x4a) >> 0x12;
	if ((int16_t)b * (int16_t)a > 0) player_Damage((int16_t)(a * b));
	W(p + 0x4c) = 0; W(0x835cc) = 0; W(p + 0x4e) = (int16_t)0xfff4; W(p + 0x48) = 0x13; D(0x831c8) = 0; }
static int qg_hand = 1;
/* ent_DispatchHits 0x2d1c8: first listed live boxed entity touching the player -> its kind handler (jump table 0x2d19c), one per tick. Handlers NOT ported:
   as a native hook the DOS handler runs; alone, qg_enthit = (kind + 1) << 16 | id is left for the host (TODO). Returns that code, 0 = none. */
static int qg_enthit;
static int ent_DispatchHits(void) {
	static const uint32_t hd[11] = {0x22420, 0, 0, 0x13fac, 0x1d544, 0x20ccc, 0x20e70, 0x22d74, 0x22dd8, 0, 0x21260};
	int i, e, p, k;
	for (i = 0; i < 0x14; i++) {
		e = W(0x82ea8 + i * 2); p = ENT(e);
		if (!W(p + 0x48) || !W(p + 0x3e) || !cell_NearView(p)) continue;
		k = (uint16_t)W(p + 0x24);
		if (k > 10 || !hd[k]) continue;
		if (qg_hand && k == 3) ent_AiSteer(e); else if (qg_hand && k == 4) ent_OnHit(e); else if (qg_hand && k == 0) obj0_OnHit(e); else if (qg_hand && k == 7) ent_Kind7_OnHit(e); else if (qg_hand && k == 8) ent_Kind8_OnHit(e); else if (qg_hand && k == 5) projA_OnHit(e); else if (qg_hand && (k == 6 || k == 10)) projBD_OnHit(e, k == 10); else
		if (qg_cpu) { X86 sv = *qg_cpu; long long n; const char *er; uint32_t ip; qg_cpu->r[XA] = (uint32_t)e; x86_call(qg_cpu, hd[k], 50000000); n = qg_cpu->n; er = qg_cpu->err; ip = qg_cpu->ip0; *qg_cpu = sv; qg_cpu->n = n; if (er) { qg_cpu->err = er; qg_cpu->ip0 = ip; } }
		qg_enthit = (k + 1) << 16 | (e & 0xffff); return qg_enthit;
	}
	return 0;
}
/* player_RamCheck 0x347b0: when 0x83676, a 0x28 box 0x60 ahead; hit kind 4 = killed (0x83650 = -3, 3 messages), kind 3 = hit points -= 0x82402 (0x83650 = 3) */
static void player_RamCheck(void) {
	int id, p, r, q, k;
	if (W(0x83676) == 0) return;
	cur_PlaceAheadOfPlayer(0, 0x60);
	id = (int8_t)B(0x836fe); p = ENT(id);
	W(p + 4) = (int16_t)D(0x83238); W(p + 0x42) = 4; W(p + 0x3e) = 0x28;
	r = (int16_t)ent_FindHit(id);
	if (r == -1) return;
	q = ENT(r); k = W(q + 0x24);
	if (k == 4) {
		W(0x83650) = -3;
		if (W(q + 0x28) == 0xb) W(q + 0x46)--; else W(q + 0x46) = 0;
		W(q + 0x3e) = 0; B(q + 0x44) = 100;
		msg_Add(1, -1); msg_Add(1, -1); msg_Add(1, -1);
	} else if (k == 3) { W(0x83650) = 3; W(q + 0x46) -= W(0x82402); }
}
/* player_TileDamage 0x38644 (asm read 11-29): tile kind 0x8356e 0xe / 0xf wears armour 0x82344 (once per frame count 0x8357c), then hull every 0x7f548 ticks; off those tiles armour regrows to 0x8131c[type 0x82340 * 8], +2 on tile 0x71 */
static void player_TileDamage(void) {
	int16_t k = W(0x8356e), si = W(0x82344), ax;
	if (k == 0xe || k == 0xf) {
		W(0x79228)++;
		if (si == 0) { W(0x793fc)++; if (W(0x793fc) <= W(0x7f548)) return; player_Damage(1); W(0x793fc) = 0; }
		else { if (W(0x793fc) == W(0x8357c)) return; W(0x793fc) = W(0x8357c); si--; W(0x82344) = si; if (!si) W(0x793fc) = 0; }
		snd_Play(0x27); return;
	}
	W(0x79228) = 0;
	if (W(0x82340) == 0) return;
	ax = W(0x8131c + W(0x82340) * 8); if (ax <= si) return;
	if (W(0x793fc) == W(0x8357c)) return;
	W(0x793fc) = W(0x8357c); W(0x82344) = (int16_t)(si + (W(0x83560) == 0x71 ? 2 : 1)); if (ax < W(0x82344)) W(0x82344) = ax;
}
static void player_EngineState(void) {
	int lo, hi, h, p; int16_t wa, k;
	if (W(0x835cc) < 0) { W(0x836b8) = 99; W(0x836c4) = 99; return; }
	h = D(0x7eade) >> 0x14; lo = (int16_t)(h - 0x1e); hi = (int16_t)(h + 0x1e);
	if (lo < 0) lo += 0x168;
	if (hi > 0x167) hi -= 0x168;
	D(0x83230) -= (int)W(0x835c8) >> 3; D(0x83234) -= (int)W(0x835c6) >> 3;
	for (p = D(0x76a14 + (int)W(0x836ca) * 4); W(p) != 99; p += 6) {
		if (W(p) != W(0x836c4) || W(0x836b8) != W(p + 2)) continue;
		wa = W(0x836a2);
		if (!(lo < hi && lo < wa && wa < hi)) { if (lo <= hi) return; if (wa <= lo && hi <= wa) return; }
		W(0x836b8) = 99; W(0x836c4) = 99; W(0x835cc) = 0; D(0x831c8) = 0; k = W(p + 4); W(0x835b2) = k; D(0x831dc) = 0;
		if (9 < k && k < 0xf) { W(0x835bc) = 0; return; }
		W(0x835bc) = k != 4 ? 1 : 3; return;
	}
}
/* player_ViewTransform 0x1abb0 */
static void player_ViewTransform(void) {
	W(0x8362c) = W(0x836e0) * 0x10 + (int16_t)(D(0x831bc) >> 2) + W(0x7eae0);
	if (0x1670 < W(0x8362c)) W(0x8362c) -= 0x1680;
	if (W(0x8362c) < 0) W(0x8362c) += 0x1680;
	qg_view(W(0x8362c));
}
/* player_Think 0x37750 (task 0). 0x836ea: 0 wait key (banner 0x836da), 1 car drop, 2 drive, 3 dead, 4 game over. */
static void player_Think(void) {
	if (W(0x836ba) < 0) qg_dos(0x4c3bc); else if (W(0x836ba) > 0) qg_dos(0x4c83c); /* mission_RunEvent / mission_Tick (asm 0x37758-0x37772): not hand-ported (G8), DOS code inside the VM */
	timer_FrameRate();
	if (W(0x83630) < 1) W(0x83630) = 0; else W(0x83630)--;
	if (W(0x83588) != 0) { if (W(0x83590) == 0 && D(0x83238) < 10) D(0x83238)++; W(0x83588)--; }
	W(0x836dc)--;
	if (W(0x836dc) < 1) { W(0x836e6)++; W(0x836dc) = W(0x7f542); if (5 < W(0x836e6)) W(0x836e6) = 0; W(0x836e2)++; if (5 < W(0x836e2)) W(0x836e2) = 0; }
	if ((B(0x8357c) & 2) == 0) { if (W(0x82e72) < 4) W(0x82e72)++; if (0 < W(0x82e70)) W(0x82e70)--; }
	else { if (W(0x82e70) < 4) W(0x82e70)++; if (0 < W(0x82e72)) W(0x82e72)--; }
	if (0 < W(0x8358a)) { W(0x8358a)--; if (W(0x8358a) < 0) W(0x8358a) = 0; }
	W(0x836e4)--; if (W(0x836e4) < 0) W(0x836e4) = W(0x7f542);
	W(0x7eaf6)++;
	if (W(0x836ea) == 0) {
		if (kbd_AnyKey()) { W(0x836ea) = 1; W(0x835be) = 1; W(0x836ce) = W(0x7f542); W(0x835a6) = 0; W(0x836da) = 0; } /* DOS writes bx = W(0x836ea) = 0 to a6 and da (asm 0x378d2-0x37904) */
	} else if (W(0x836ea) == 1) {
		fare_TimerTick();
		if (W(0x835be) == 0) { W(0x836ea) = 2; return; }
	} else if (W(0x836ea) == 3) {
		W(0x836da) = 2;
		if (0x13 < W(0x7a764)) { W(0x835be) = 2; W(0x836da) = 0; W(0x836ce) = W(0x7f542); W(0x835a6) = 0; W(0x836ea) = 4; }
		W(0x836c6) = 1; W(0x7eaf8) = 0;
	} else if (W(0x836ea) == 4) {
		W(0x7eaf8)++; W(0x836c6) = 1;
		if (2 < W(0x7eaf8)) B(0x83706) = 2;
	} else {
		D(0x830c0) = D(0x830a8) + (D(0x83230) >> 9) * 2 + W(0x8356c) * (D(0x83234) >> 9) * 2; map_ReadTile(D(0x83230), D(0x83234)); player_SpinUpdate(); player_SlideDecay(); memcpy(x_snb[1], qg_mem, 0xA0000); /* DEBUG */ player_Move();
		player_RamCheck(); ent_DispatchHits(); water_Update(); shake_Update(); player_EngineState(); qg_dos(0x38338); /* game_PauseCheck: cheat keys + pause blit, DOS code inside the VM. DOS order: Move, RamCheck, ent_DispatchHits, water_Update, shake_Update, EngineState, game_PauseCheck, ViewTransform, TileDamage */
		player_ViewTransform(); player_TileDamage();
		if (W(0x836d0) < 1) { W(0x836d0) = 0; W(0x836ea) = 3; }
		W(0x8363c) = W(0x7eae0) + W(0x836e0) * 0x10;
		if (W(0x8363c) < 0) W(0x8363c) += 0x1680;
		if (0x1670 < W(0x8363c)) W(0x8363c) -= 0x1680;
		W(0x83632) = W(0x8362c) + W(0x836e0) * -0x10;
		if (W(0x83632) < 0) W(0x83632) += 0x1680;
		if (0x1670 < W(0x83632)) W(0x83632) -= 0x1680;
		qg_dos(0x330d4); /* game_HandleKeys (decomp 27067): map, weapon keys, horn, fire; DOS code inside the VM until hand-ported */
	}
}

static void task_ClearAll(void); static void task_RegisterCore(void);
/* ---- port entry points ---- */
/* start: the part of level_Restart 0x31c64 + game start (decomp 26155-26165, 27744, 27790, 27867) the port has. */
static void qg_start(int x, int y, int h16) {
	player_ResetState(); task_ClearAll(); task_RegisterCore(); /* decomp 22753-22764 */
	W(0x836e8) = 0; W(0x836ec) = 0; W(0x835bc) = 0; W(0x836ea) = 0; W(0x836c6) = 0;
	W(0x836da) = 1; W(0x836cc) = 1; W(0x836d0) = 400; W(0x836de) = 0; W(0x836e0) = 0;
	if (x == -1) { /* player_SetStart 0x3761c (decomp 26882): level y -> table 0x792e0 (cell x, cell y, z words), heading deg words 0x79334 */
		int lv = y; x = W(0x792e0 + lv * 6) * 0x200 + 0x100; y = W(0x792e2 + lv * 6) * 0x200 + 0x100; h16 = W(0x79334 + lv * 2) << 4; W(0x8362c) = (int16_t)h16;
	}
	D(0x83230) = x; D(0x83234) = y; D(0x830a4) = x * 8; D(0x830a0) = y * 8; W(0x7eae0) = (int16_t)h16;
	D(0x83238) = W(0x7922e); /* first drop height, so the car hangs until a key (DOS value at the banner: unverified) */
	B(0x83706) = 1; D(0x83078) = 0x4f990; /* input_LoadDat 0x4f8.. (decomp 45345): keyboard = stub_Ret_4f990 */
	memset(&KEY(0), 0, 0x80);
	trail_Reset(); /* DOS: end of player_SetStart 0x3761c */
	player_ViewTransform();
}
/* city_DrawList 0x46ec4 object records (decomp 39846, 39948-39966): count 0x836ae = 0 at list start; after each kind-0 object sprite
   (spr_DrawObject 0x48c90: 0x831f8 = view X, 0x831fa = view depth): -0x32 < X < 0x32 and (speed 0x835cc > 0 and 0 < depth < 100) or
   (speed < 0 and depth > -100 as u16 > 0xff9c) -> record (X, page, frame) at 0x832d0 + 6 * count. PORT: draw order from qdos_frame with no
   entities (tie order vs DOS UNVERIFIED); X / depth by view_TransformPointTableB (read 11-27).
   qg_city = main.gd qdos_city() blob, qg_objs = [nb, nb offsets, per block: count, count * (x, y, page, frame)] by object id. */
static int *qg_city, *qg_objs;
#if defined(QGAME_SELFTEST) || defined(QVM_TEST)
static int *qdos_frame(const int *city, const int *ents, const int *cam, int *n_out) { (void)city; (void)ents; (void)cam; *n_out = 0; return 0; } /* self-test builds without qdos.c */
#endif
static void city_ObjRecords(void) {
	int cam[7], n = 0, k, *fr, w, h, nb; const int *cells, *bt;
	W(0x836ae) = 0;
	if (!qg_city || !qg_objs) return;
	cam[0] = D(0x83230); cam[1] = D(0x83234); cam[2] = D(0x83238); cam[3] = -2; cam[4] = 0; cam[5] = D(0x7eabc); cam[6] = D(0x7eab8);
	w = qg_city[0]; h = qg_city[1]; nb = qg_city[2]; cells = qg_city + 3 + 98; bt = cells + w * h;
	fr = qdos_frame(qg_city, 0, cam, &n);
	for (k = 0; k < n; k++) {
		int row = fr[k] >> 16, slot = fr[k] & 0xffff, dx = row % 7 - 3, dy = row / 7 - 3, cx = (cam[0] >> 9) + dx, cy = (cam[1] >> 9) + dy, bi, id, X, Dp, rx, ry, c; const int *ob;
		if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
		bi = (cells[cy * w + cx] & 0x7f) - 1; if (bi < 0 || bi >= nb) continue;
		id = slot - bt[bi * 4 + 2] - bt[bi * 4 + 3]; ob = qg_objs + qg_objs[1 + bi];
		if (id < 0 || id >= ob[0]) continue;
		ob += 1 + id * 4;
		{ /* view_TransformPointTableB 0x37368 with tables of view_TransformPointTable 0x372c0 (decomp 26674-26725): table index = coord >> 5, entries (-C * i) >> 6, (-S * i) >> 6, (C * i) >> 6;
		     cell origin (draw record words 0x8e44c / 0x8e44e) as port sprite.gdshader grid branch (0 px gate) */
			int Cc = cam[6], Ss = cam[5], ti = ob[0] >> 5, tj = ob[1] >> 5, gx = ((cam[0] >> 9) << 9) - cam[0], gy = ((cam[1] >> 9) << 9) - cam[1];
			int oxx = -((gx * Cc + gy * Ss) >> 11), oyy = (gy * Cc - gx * Ss) >> 11, a16 = (-Cc * 16) >> 6, b16 = (-Ss * 16) >> 6, c16 = (16 * Cc) >> 6;
			int bcx = -(dy * b16 + dx * a16 + oxx), bcy = -(c16 * dy + b16 * dx + oyy);
			rx = ((-Cc * ti) >> 6) + ((-Ss * tj) >> 6) - bcx; ry = ((-Ss * ti) >> 6) + ((tj * Cc) >> 6) - bcy;
			X = (int16_t)rx; Dp = (int16_t)ry;
		}
		if (!(-0x32 < X && X < 0x32)) continue;
		if (!((0 < W(0x835cc) && Dp < 100 && 0 < Dp) || (W(0x835cc) < 0 && Dp < 0 && -100 < Dp))) continue;
		c = W(0x836ae); if (c >= 32) break; /* PORT cap: DOS has none */
		W(0x832d0 + c * 6) = (int16_t)X; W(0x832d2 + c * 6) = (int16_t)ob[2]; W(0x832d4 + c * 6) = (int16_t)ob[3]; W(0x836ae) = (int16_t)(c + 1);
	}
	free(fr);
}
/* ---- task system (decomp 27874-28030): 0x32 records of 0x7c bytes from 0x7f9d0; +0 handler (DOS code address, dispatched below), +0x1c owner, +0x6c.
   Class ranges 0x79400 (start, end words): 0 = 0..10, 1 = 10..30, 2 = 30..50; -1 = 0..50. Current record = byte 0x836fe. ---- */
#define TREC(i, off) (0x7f9d0 + (i) * 0x7c + (off))
static void task_ClearAll(void) { int i; for (i = 0; i < 0x32; i++) { D(TREC(i, 0)) = 0; D(TREC(i, 0x1c)) = 0; D(TREC(i, 0x6c)) = 0; } } /* 0x38f50 */
static int task_Alloc(int h, int cls) { /* 0x38ffc: scans up */
	int i = cls == -1 ? 0 : (uint16_t)W(0x79400 + cls * 4), e = cls == -1 ? 0x32 : (uint16_t)W(0x79402 + cls * 4);
	do { if (D(TREC((int16_t)i, 0)) == 0) { D(TREC((int16_t)i, 0)) = h; D(TREC((int16_t)i, 0x1c)) = 0; return i; } i = (i + 1) & 0xffff; } while (i != e);
	return i ^ e;
}
static int task_AllocFixed(int h, int cls) { /* 0x38f90: scans down from end - 1 */
	int e = cls == -1 ? 0x32 : (uint16_t)W(0x79400 + cls * 4), i = cls == -1 ? 0 : (uint16_t)W(0x79402 + cls * 4) - 1;
	if (cls == -1) return 0; /* PORT: DOS class -1 here starts at 0 and walks down out of the table; no caller uses it */
	do { if (D(TREC((int16_t)i, 0)) == 0) { D(TREC((int16_t)i, 0)) = h; D(TREC((int16_t)i, 0x1c)) = 0; return i; } i--; } while ((int16_t)i != (int16_t)e);
	return 0;
}
static void cur_SetHandler(int h) { D(TREC(B(0x836fe), 0)) = h; } /* 0x39068 */
static void ent_SetHandler(int i, int h) { D(TREC(i, 0)) = h; } /* 0x3908c */
static void cur_EndTask(void) { D(TREC(B(0x836fe), 0)) = 0; D(TREC(B(0x836fe), 0x1c)) = 0; } /* 0x390f0 */
static void task_Call(int h, int i) { /* handlers by DOS address; unported ones keep their record and do nothing (PORT) */
	switch (h) {
	case 0x37b34: cur_SetHandler(0x37750); break; /* player_TaskInit */
	case 0x37750: player_Think(); break;
	case 0x20cb0: W(TREC(i, 0x48)) = 0; break; /* ent_ClearState48 */
	case 0x44918: { int k; for (k = 0; k < 8; k++) D(0x8dc20 + k * 0x18) = -1; cur_SetHandler(0x44950 - 1); } break; /* debris_Start; debris_Think address UNREAD: placeholder id, no-op */
	default: break; /* anim_TimerStep 0x3c5cc, spark_DrawAll 0x26a8c, msg_DrawAll, city_Render 0x4736c, debris_Think: not ported */
	}
}
static void task_RunAll(void) { int i; for (i = 0; i < 0x32; i++) if (D(TREC(i, 0)) != 0) { B(0x836fe) = (uint8_t)i; task_Call(D(TREC(i, 0)), i); } } /* 0x390a8 */
static void task_RegisterCore(void) { /* 0x32550 (decomp 23195): spawn slot ids as words from 0x82ea8; msg_DrawAll / city_Render ids are PORT placeholders (addresses unread) */
	int k; task_Alloc(0x37b34, 0); task_Alloc(0x44918, 0); task_Alloc(0x3c5cc, 0); task_Alloc(0x26a8c, 0);
	for (k = 0; k < 0x14; k++) W(0x82ea8 + k * 2) = (int16_t)task_Alloc(0x20cb0, 1);
	task_AllocFixed(0x4736c - 1, 2); task_AllocFixed(0x4736c, 2);
}
/* one frame: task_RunAll 0x390a8. div = word 0x83580 (frame rate / 5). */
/* Native hooks: DOS function address -> verified hand function on the VM memory (function oracles "bay" / "fn", GAMEPLAY 11-29). Registers as the DOS code leaves them where a caller could see. */
/* QVM_HOOKCHK=1 (in-run oracle + exact clock): at each outer native hook run the DOS function first on the live VM memory (native hooks off), keep its result + step count,
   put the memory back, run the hand function, compare the game image, charge the DOS step count to the VM clock. Prints "hookchk" at exit (qg_chk_report). */
#define QN_N 18
static const uint32_t qn_addr[QN_N] = {0x2ccc4, 0x383dc, 0x38644, 0x2ca94, 0x37c00, 0x347b0, 0x2d1c8, 0x479e4, 0x47af4, 0x47bec, 0x2c648, 0x1a608, 0x2c2fc, 0x38538, 0x2c3b0, 0x37b44, 0x37528, 0x37750}; static uint32_t qg_chkax; static long long qg_chkaxbad; static uint8_t qn_on[QN_N];
static int qg_chk, qg_chkd; static long long qg_chkn, qg_chkbad, qg_chksteps, qg_chkregbad, qg_chkheap; static X86 qg_chkcc; static uint8_t *qg_chkS, *qg_chkR;
static long long qg_chkclk; static uint32_t qg_chkpi; static int qg_chkpn;
static long long qn_ref(X86 *c) { X86 cc = *c; uint32_t a = c->eip; long long clk0 = vm_clk, n; int i;
	if (!qg_chkS) { qg_chkS = (uint8_t *)malloc(QG_SIZE); qg_chkR = (uint8_t *)malloc(QG_SIZE); }
	memcpy(qg_chkS, xm + QG_BASE, QG_SIZE);
	for (i = 0; i < QN_N; i++) { qn_on[i] = x_hmap[qn_addr[i] - 0x10000]; x_hmap[qn_addr[i] - 0x10000] = 0; }
	x_tr = 0x48e14; x_trn = 0; qg_mcn = 0;
	x_un = 0; x_uon = 1; x_snip = a == 0x37750 ? 0x1a608 : 0; x_sndone = 0;
	qg_chkd++; x_clkp = &vm_clk; x86_call(&cc, a, 200000000); x_clkp = 0; qg_chkclk = vm_clk; qg_chkpi = last_ip; qg_chkpn = polls; qg_chkd--; x_uon = 0; for (i = x_un - 1; i >= 0; i--) { x_ul[i].n = xm[x_ul[i].a]; } for (i = x_un - 1; i >= 0; i--) xm[x_ul[i].a] = x_ul[i].o; /* heap writes of the DOS run: keep the result for qn_cmp, put the old bytes back */ x_tr = 0;
	for (i = 0; i < QN_N; i++) x_hmap[qn_addr[i] - 0x10000] = qn_on[i];
	if (cc.err) fprintf(stderr, "hookchk ref err %s at %x fn %x\n", cc.err, cc.ip0, a);
	n = cc.n - c->n; vm_clk = clk0; qg_chkax = cc.r[XA]; qg_chkcc = cc;
	memcpy(qg_chkR, xm + QG_BASE, QG_SIZE); memcpy(xm + QG_BASE, qg_chkS, QG_SIZE); return n; }
static void qn_cmp(X86 *c, uint32_t a, long long n) { int i, d = 0, f = -1; uint8_t *m = xm + QG_BASE;
	if (memcmp(m, qg_chkR, QG_SIZE)) for (i = 0; i < QG_SIZE; i++) if (m[i] != qg_chkR[i] && (uint32_t)(i + QG_BASE - 0x831f0) >= 8) { if (f < 0) f = i; d++; } /* 0x831f0..f7 skipped: DOS no-hit Drive leaves stack garbage there, dead until the next move_Collide hit rewrites both (GAMEPLAY 11-29 DRIVE GARBAGE DEAD) */
	{ static int hp; int hb = 0; uint32_t ha = 0; for (i = 0; i < x_un; i++) if (xm[x_ul[i].a] != x_ul[i].n) { if (!hb) ha = x_ul[i].a; hb++; } if (x_uover && hp < 40) { hp++; fprintf(stderr, "hookchk undo log full fn %x\n", a); x_uover = 0; } if (hb) { qg_chkheap++; if (hp < 40) { hp++; fprintf(stderr, "hookchk HEAP fn %x bytes %d first %x native %02x log %d\n", a, hb, ha, xm[ha], x_un); } } }
	qg_chkn++; qg_chksteps += n; vm_clk = qg_chkclk; last_ip = qg_chkpi; polls = qg_chkpn; c->n += n;
	{ static uint32_t rk[64]; static int nr; int r, k; uint32_t key; for (r = XC; r <= XDI; r++) if (r != XSP && c->r[r] != qg_chkcc.r[r]) { key = a << 4 | (uint32_t)r; for (k = 0; k < nr; k++) if (rk[k] == key) break; if (k == nr && nr < 64) { rk[nr++] = key; fprintf(stderr, "hookchk REG fn %x reg %d entry %x dos %x\n", a, r, c->r[r], qg_chkcc.r[r]); } qg_chkregbad++; c->r[r] = qg_chkcc.r[r]; } /* DOS leaves other values in these registers; the run takes the DOS ones so a caller reading them stays on the DOS path */
	  c->cf = qg_chkcc.cf; c->zf = qg_chkcc.zf; c->sf = qg_chkcc.sf; c->of = qg_chkcc.of; c->pf = qg_chkcc.pf; c->df = qg_chkcc.df; }
	if (d) { static uint32_t sk[64][2]; static int sn[64], nk; int k; for (k = 0; k < nk; k++) if (sk[k][0] == a && sk[k][1] == (uint32_t)f) break; if (k == nk && nk < 63) { sk[nk][0] = a; sk[nk][1] = (uint32_t)f; sn[nk] = 0; nk++; } qg_chkbad++; if (sn[k]++ < 3) fprintf(stderr, "hookchk DIFF fn %x bytes %d first %x native %02x dos %02x clk %lld\n", a, d, f + QG_BASE, m[f], qg_chkR[f], vm_clk); if (sn[k] == 1) { int j, q = 0; for (j = f; j < QG_SIZE && q < 24; j++) if (m[j] != qg_chkR[j] && (uint32_t)(j + QG_BASE - 0x831f0) >= 8) { fprintf(stderr, " %x:%02x/%02x", j + QG_BASE, m[j], qg_chkR[j]); q++; } fprintf(stderr, "\n"); if (x_sndone) { int z = 0; for (j = 0; j < 0xA0000 && z < 40; j++) if (x_snb[0][j] != x_snb[1][j]) { fprintf(stderr, " pre %x:%02x/%02x", j + 0x10000, x_snb[1][j], x_snb[0][j]); z++; } fprintf(stderr, "\n"); } for (j = 0; j < x_trn; j++) fprintf(stderr, " dos mc ret %x a %x d %x b %x c %x\n", x_trv[j][0], x_trv[j][1], x_trv[j][2], x_trv[j][3], x_trv[j][4]); for (j = 0; j < qg_mcn; j++) fprintf(stderr, " nat mc %x %x %x %x\n", qg_mc[j][0], qg_mc[j][1], qg_mc[j][2], qg_mc[j][3]); } } }
static void qg_chk_report(void) { if (qg_chk) fprintf(stderr, "hookchk calls %lld bad %lld eax bad %lld reg bad %lld heap bad %lld dos steps %lld\n", qg_chkn, qg_chkbad, qg_chkaxbad, qg_chkregbad, qg_chkheap, qg_chksteps); }
#define QN(name, body) static void name(X86 *c) { uint8_t *m0 = qg_mem; X86 *c0 = qg_cpu; uint32_t a0 = c->eip; long long rn = -1; if (qg_chk && !qg_chkd) rn = qn_ref(c); qg_mem = xm + QG_BASE; qg_cpu = c; qg_chkd++; body qg_chkd--; qg_mem = m0; qg_cpu = c0; if (rn >= 0) { qn_cmp(c, a0, rn); c->r[XA] = qg_chkax; } x86_ret(c); }
#define QNR(name, body) static void name(X86 *c) { uint8_t *m0 = qg_mem; X86 *c0 = qg_cpu; uint32_t a0 = c->eip; long long rn = -1; uint32_t ax = 0; if (qg_chk && !qg_chkd) { rn = qn_ref(c); ax = qg_chkax; } qg_mem = xm + QG_BASE; qg_cpu = c; qg_chkd++; body qg_chkd--; qg_mem = m0; qg_cpu = c0; if (rn >= 0) { qn_cmp(c, a0, rn); if (c->r[XA] != ax && qg_chkaxbad++ < 20) fprintf(stderr, "hookchk EAX fn %x native %x dos %x\n", a0, c->r[XA], ax); } x86_ret(c); }
QNR(hn_h3, { c->r[XA] = (uint32_t)math_DistTest3((int)c->r[XA], (int)c->r[XD], (int)c->r[XB]); })
QNR(hn_h2, { c->r[XA] = (uint32_t)math_Dist2D((int)c->r[XA], (int)c->r[XD]); })
QNR(hn_h2b, { c->r[XA] = (uint32_t)math_Dist2DB(); })
static int qg_stkn; static uint32_t qg_stkl[4];
static void qg_stkw(X86 *c) { uint32_t sp = c->r[XSP], g0 = *(uint32_t *)(xm + sp - 0x2c), g1 = *(uint32_t *)(xm + sp - 0x28); int k, q; static uint32_t seen[64][2]; static int ns; x_wa = sp - 0x28;
	for (k = 0; k < ns; k++) if (seen[k][0] == x_wip[0] && seen[k][1] == x_wip[1]) break;
	if (k == ns && ns < 64) { seen[ns][0] = x_wip[0]; seen[ns][1] = x_wip[1]; ns++; fprintf(stderr, "stkw sp %x mode %d f0slot %x (ip %x) f4slot %x (ip %x)", sp, (int)W(0x836ea), g0, x_wip[0], g1, x_wip[1]);
		for (q = 0; q < 2; q++) { fprintf(stderr, " | chain%d", q); for (k = 0; k < 0x80; k += 4) { uint32_t v = *(uint32_t *)(x_wst[q] + k); if (v >= 0x10000 && v < 0x60000) fprintf(stderr, " +%x:%x", k - 4 + 0x28 - (q ? 0 : 0), v); } } fprintf(stderr, "\n"); } }
QN(hn_drive, { if (getenv("QVM_STKW")) qg_stkw(c); player_Drive(); })
QN(hn_move, { player_Move(); })
QN(hn_slide, { player_SlideDecay(); })
QN(hn_spin, { player_SpinUpdate(); })
QN(hn_gear, { player_ReadGear(); })
QN(hn_fare, { fare_TimerTick(); })
QN(hn_rate, { timer_FrameRate(); })
static void qg_keyw(void) { static uint32_t l; static int n; if (!getenv("QVM_KEYW")) return; x_wa = 0x81224; if (x_wip[1] != l && n++ < 30) fprintf(stderr, "keyw writer ip %x mode %d key %d ba %d c8 %d\n", x_wip[1], (int)W(0x836ea), (int)B(0x81224), (int)W(0x836ba), (int)W(0x836c8)); l = x_wip[1]; }
QN(hn_think, { qg_keyw(); player_Think(); })
QN(hn_readtile, { int k = map_ReadTile((int)c->r[XA], (int)c->r[XD]); c->r[XA] = (uint32_t)k; c->r[XD] = (uint32_t)k; })
QN(hn_shake, { if (W(0x8359a)) c->r[XA] = (uint32_t)((int)W(0x8359c) << 5); shake_Update(); })
QN(hn_tiledmg, { player_TileDamage(); })
QN(hn_engine, { player_EngineState(); })
QN(hn_ram, { player_RamCheck(); })
QN(hn_disp, { ent_DispatchHits(); })
static int qg_nwater;
QN(hn_water, { if (!qg_nwater++ && getenv("QVM_HOOKSTAT")) fprintf(stderr, "water hook hit z %d\n", (int)D(0x83238)); water_Update(); })
static void qg_native_hooks(void) { qg_chk = getenv("QVM_HOOKCHK") != 0; qc_dos = 1; atexit(qg_chk_report); x86_hook(0x2ccc4, hn_readtile); x86_hook(0x383dc, hn_shake); x86_hook(0x38644, hn_tiledmg); x86_hook(0x2ca94, hn_engine); if (!getenv("QVM_NOWATER")) { x86_hook(0x37c00, hn_water); x86_hook(0x347b0, hn_ram); x86_hook(0x2d1c8, hn_disp); } if (!getenv("QVM_NOHEIGHT")) { x86_hook(0x479e4, hn_h3); x86_hook(0x47af4, hn_h2); x86_hook(0x47bec, hn_h2b); } { const char *e = getenv("QVM_PLAYER"); int m = e ? atoi(e) : 0; if (m & 1) x86_hook(0x2c648, hn_drive); if (m & 2) x86_hook(0x1a608, hn_move); if (m & 4) x86_hook(0x2c2fc, hn_slide); if (m & 8) x86_hook(0x38538, hn_spin); if (m & 16) x86_hook(0x2c3b0, hn_gear); if (m & 32) x86_hook(0x37b44, hn_fare); if (m & 64) x86_hook(0x37528, hn_rate); if (m & 128) x86_hook(0x37750, hn_think); } }
static void qg_tick(int div) { W(0x83580) = (int16_t)(div < 1 ? 1 : div); task_RunAll(); city_ObjRecords(); /* DOS draws inside city_Render (record 48), after the player task: same order */ }
/* ops for the Godot glue (qdos.c run, cam[3] == -3): cam[0] = op. 0 load image (data = bytes as int32s, cam[1] = byte count),
   1 start (x, y, h16), 4 city walls (qc_set layout; after 0), 2 tick (div; data = scancodes held), 3 peek list (data = addr, width pairs; width 1, 2, 4, -2 signed). */
/* --vmgpu entities (port of tools/entsync.py on VM memory). Bank name of a live sprite bank pointer: the city's load lists first
   (enemy_LoadSprites 0x32754: 7 vehicle types s16 0x83410 + city * 14 -> list table 0x77000, ped list 0x770dc[city]; (name ptr, gvar ptr) pairs),
   then the fixed gvar table. NOT ported: the .SPR header match fallback (unknown banks are counted, not drawn). */
#define VS_LO 0x77000u
#define VS_HI 0x92000u
static uint8_t vm_snap[VS_HI - VS_LO]; static int vm_snapok;
static int vm_spl[1 + 12 * 3];
/* windshield splats the frame now on screen drew (msg_DrawAll 0x33684: 12 slots of 16 B at 0x7e880 = s32 x (-1 free), s32 y, u32 script ptr, s16 timer; drawn only when s16 0x836d4 == 2).
   Memory at the flip is after the slot update: drawn frame = ptr[-1] when the timer is not the old one - 1 (reloaded = script advanced after the draw), else ptr[0];
   a slot freed this frame was drawn with ptr[-1] at the old x, y. Same rule as tools/tas.py. */
static void vm_splf(void) {
	int k, n = 0, T = *(const int16_t *)(vm_mem + 0x7f542);
	for (k = 0; k < 12; k++) {
		const uint8_t *c = vm_mem + 0x7e880 + 16 * k, *q = vm_snap + (0x7e880 - VS_LO) + 16 * k; int sx = *(const int32_t *)c, t = *(const int16_t *)(c + 12), f0 = 99, f1 = 99, pl = vm_snapok && *(const int32_t *)q != -1; uint32_t sp = *(const uint32_t *)(c + 8);
		if (sp > 0 && sp < 0x1f0000) { f0 = vm_mem[sp]; f1 = vm_mem[sp - 1]; }
		if (sx != -1) { vm_spl[1 + n * 3] = (pl ? t != *(const int16_t *)(q + 12) - 1 : !vm_snapok && t == T) ? f1 : f0; vm_spl[2 + n * 3] = sx; vm_spl[3 + n * 3] = *(const int32_t *)(c + 4); n++; }
		else if (f0 == 99 && pl) { vm_spl[1 + n * 3] = f1; vm_spl[2 + n * 3] = *(const int32_t *)q; vm_spl[3 + n * 3] = *(const int32_t *)(q + 4); n++; }
	}
	vm_spl[0] = *(const int16_t *)(vm_mem + 0x836d4) == 2 ? n : 0;
}
static int vm_splr[1 + 12 * 3], vm_splrok; /* FIX 9: splats as msg_DrawAll 0x33684 is about to draw them (entry hook, live memory: frame = *script ptr), shown copy at the flip */
static void hp_msgd(X86 *c) { int k, n = 0; (void)c; for (k = 0; k < 12; k++) { const uint8_t *s = vm_mem + 0x7e880 + 16 * k; uint32_t sp = *(const uint32_t *)(s + 8); if (*(const int32_t *)s == -1 || !sp || sp >= 0x3f0000) continue; vm_splr[1 + n * 3] = (int8_t)vm_mem[sp]; vm_splr[2 + n * 3] = *(const int32_t *)s; vm_splr[3 + n * 3] = *(const int32_t *)(s + 4); n++; } vm_splr[0] = *(const int16_t *)(vm_mem + 0x836d4) == 2 ? n : 0; vm_splrok = 1; }
static uint8_t vm_dacs[768];
static uint8_t vm_vbuf[64000]; static int vm_vbok; /* view draw buffer of the frame now on screen */
static uint8_t vm_wbuf[64000], vm_w2d[64000]; static int vm_wok, vm_wnew, vm_wany; /* view buffer at the end of city_Render 0x4736c (world only) + mask of what the game drew into it afterwards (muzzle flash msg_DrawAll 0x33684 ...) */
static int16_t vm_wzr[128][128], vm_wzs[128][128]; static uint8_t vm_wzn[128], vm_wzsn[128]; static int vm_wzok; /* wall z + routine word (s16 +14, +16 of the 20 B wall record; +16 < 0 = wall_DrawMultiTex, the door script changes both) the last city_Render used / the shown frame used: WCITY doors move after the render */
static void vm_wzcap(void) { int b, w; for (b = 1; b < 128; b++) { uint32_t p = *(uint32_t *)(vm_mem + 0x7aeb8 + 4 * b), n, pw; vm_wzn[b] = 0; if (!p || p + 8 > XM_SIZE) continue; n = *(uint32_t *)(vm_mem + p); pw = *(uint32_t *)(vm_mem + p + 4); if (n > 64 || pw + 20 * n > XM_SIZE) continue; vm_wzn[b] = (uint8_t)n; for (w = 0; w < (int)n; w++) { vm_wzr[b][w * 2] = *(int16_t *)(vm_mem + pw + 20 * w + 14); vm_wzr[b][w * 2 + 1] = *(int16_t *)(vm_mem + pw + 20 * w + 16); } } }
static uint8_t vm_ftr[49][32], vm_fts[49][32]; /* floor tile + 1 per (view row, quad) of the DOS draw list (ed_ftile.py) */
static int vm_dvr[52], vm_dvs[52], vm_dvk = 600; /* FIX 10c: shade divisor split of the draw list 0x8e440: every wall (type >= 0x32) ends with div = 0x6e (decomp_q.c 39907), so items before the first wall (index vm_dvk) draw with the city_Render ENTRY divisor, items after it with the exit one. [entry, exit, mixed cells, 49 view rows: 1 = objects after the wall]; shown copy, op 37 */
static int vm_dvrow(int e0) { const uint8_t *en = vm_mem + 0x8e440 + 20 * e0; int dx = ((*(const int32_t *)(vm_mem + 0x83224) & 0x1ff) - *(const int16_t *)(en + 0xe)) >> 9, dy = ((*(const int32_t *)(vm_mem + 0x83228) & 0x1ff) - *(const int16_t *)(en + 0x10)) >> 9; return dx < -3 || dx > 3 || dy < -3 || dy > 3 ? -1 : (dy + 3) * 7 + dx + 3; }
static void vm_dvcell(int e0, int e1) { int e, cur = -1, row = -1, mix = 0;
	for (e = e0; e < e1 && row < 0; e++) { uint32_t ty = *(const uint32_t *)(vm_mem + 0x8e440 + 20 * e + 4); if (ty >= 3 && ty <= 17) row = vm_dvrow(e); } /* cell fields +0xe / +0x10: floor entries only (as vm_ftrow) */
	for (e = e0; e < e1; e++) { uint32_t ty = *(const uint32_t *)(vm_mem + 0x8e440 + 20 * e + 4); int af = e > vm_dvk; if (ty != 0 || !*(const uint32_t *)(vm_mem + 0x8e440 + 20 * e)) continue; if (cur >= 0 && cur != af) { vm_dvr[2]++; mix = 1; } cur = af; }
	if (row >= 0 && cur >= 0) vm_dvr[3 + row] = mix ? 2 : cur; } /* 2 = objects on both sides of the first wall: the shader splits by draw order (ordt / fwc) */
static void vm_dvcap(int entry) { int k, e, e0 = 0, nc = *(const uint16_t *)(vm_mem + 0x91418), L; memset(vm_dvr, 0, sizeof vm_dvr); vm_dvr[0] = entry; vm_dvr[1] = *(const int16_t *)(vm_mem + 0x79418); vm_dvk = 600; if (nc > 49) nc = 49;
	L = nc > 0 ? *(const int16_t *)(vm_mem + 0x913ac + 2 * (nc - 1)) : 0; if (L < 0 || L > 600) return;
	for (e = 0; e < L; e++) if (*(const uint32_t *)(vm_mem + 0x8e440 + 20 * e) && *(const uint32_t *)(vm_mem + 0x8e440 + 20 * e + 4) >= 0x32) { vm_dvk = e; break; }
	for (k = 0; k < nc; k++) { int e1 = *(const int16_t *)(vm_mem + 0x913ac + 2 * k); if (e1 < e0 || e1 > 600) return; vm_dvcell(e0, e1); e0 = e1; }
	{ static const char *fv; if (!fv) { fv = getenv("QVM_DVF"); if (!fv) fv = ""; } if (*fv) { const char *q = fv; while (*q) { int r = atoi(q); if (r >= 0 && r < 49) vm_dvr[3 + r] = 1; while (*q && *q != ',') q++; if (*q) q++; } } } /* TEST QVM_DVF=<row>,<row>: force flag 1 */
	if (entry != 110) { static const char *dn; static int ds; FILE *f; if (!dn) { dn = getenv("QVM_DVD"); if (!dn) dn = ""; } if (*dn && (f = fopen(dn, "a"))) { fprintf(f, "D %d entry %d k %d L %d:", ds++, entry, vm_dvk, L); e0 = 0; for (k = 0; k < nc; k++) { int e1 = *(const int16_t *)(vm_mem + 0x913ac + 2 * k); fprintf(f, " |c%d", k); for (e = e0; e < e1; e++) { const uint8_t *en = vm_mem + 0x8e440 + 20 * e; fprintf(f, " %u%s", *(const uint32_t *)(en + 4), *(const uint32_t *)en ? "" : "z"); if (*(const uint32_t *)(en + 4) >= 3 && *(const uint32_t *)(en + 4) < 0x32) fprintf(f, "r%d", vm_dvrow(e)); } e0 = e1; } fprintf(f, " flags"); for (k = 0; k < 49; k++) fprintf(f, "%d", vm_dvr[3 + k]); fprintf(f, "\n"); fclose(f); } } /* TEST QVM_DVD=<file> */ }
static void vm_ftrow(int e0, int e1) { int e, cx = *(int32_t *)(vm_mem + 0x83224) & 0x1ff, cy = *(int32_t *)(vm_mem + 0x83228) & 0x1ff, rot = -1, row = -1, q; uint32_t bp = 0, nq = 0, pq = 0, tt = 0; int st = 0, fl = 0;
	for (e = e0; e < e1; e++) { uint8_t *en = vm_mem + 0x8e440 + 20 * e; uint32_t p = *(uint32_t *)en, ty = *(uint32_t *)(en + 4); int dx, dy;
		if (ty < 3 || ty > 0x31) continue; /* 12-01: block from the first FLOOR entry (a cell can start with entities, type 1) */
		if (!bp) { bp = *(uint32_t *)(vm_mem + 0x7aeb8 + 4 * (en[8] & 0x7f)); if (!bp || bp + 0x28 > XM_SIZE) return; nq = *(uint32_t *)(bp + vm_mem + 0xc); pq = *(uint32_t *)(vm_mem + bp + 0x10); st = *(int16_t *)(vm_mem + bp + 0x20); tt = *(uint32_t *)(vm_mem + bp + 0x24); if (nq > 32 || st < (int)nq || tt + st * 8 > XM_SIZE) return; }
		if (ty < 3 || ty > 0x31 || p < pq || p >= pq + 18 * nq || (p - pq) % 18) continue;
		dx = (cx - *(int16_t *)(en + 0xe)) >> 9; dy = (cy - *(int16_t *)(en + 0x10)) >> 9; if (dx < -3 || dx > 3 || dy < -3 || dy > 3) return;
		row = (dy + 3) * 7 + dx + 3; q = (int)((p - pq) / 18); vm_ftr[row][q] = (uint8_t)((ty <= 17 ? ty - 2 : 0) | (e > vm_dvk ? 0x80 : 0)); if (e > vm_dvk) fl = 0x80; /* types 18..0x31 (flag variants, floor_DrawQuad too): tile from the fill below, flag kept */ /* bit 7 = drawn after the first wall (FIX 10c) */
		if (rot < 0) { int r; for (r = 0; r < 4; r++) if (vm_mem[tt + 1 + 2 * (q + st * r)] + 3u == ty) { rot = r; break; } } }
	if (row >= 0 && rot >= 0) for (q = 0; q < (int)nq; q++) if (!(vm_ftr[row][q] & 0x7f)) vm_ftr[row][q] |= (uint8_t)(((vm_mem[tt + 1 + 2 * (q + st * rot)] + 1) & 0x7f) | fl); /* unlisted quads of the cell draw with the cell's divisor (listed quads keep their own flag: tunnel cells mix floors and walls, city 5) */ 
	{ static const char *fv; if (!fv) { fv = getenv("QVM_FTF"); if (!fv) fv = ""; } if (*fv && row >= 0) { const char *z = fv; while (*z) { if (atoi(z) == row) for (q = 0; q < 32; q++) vm_ftr[row][q] |= 0x80; while (*z && *z != ',') z++; if (*z) z++; } } } } /* TEST QVM_FTF=<row>,..: force floor flag */
static void vm_ftcap(void) { int k, e0 = 0, nc = *(uint16_t *)(vm_mem + 0x91418); memset(vm_ftr, 0, sizeof vm_ftr); if (nc > 49) nc = 49;
	for (k = 0; k < nc; k++) { int e1 = *(int16_t *)(vm_mem + 0x913ac + 2 * k); if (e1 < e0 || e1 > 600) return; vm_ftrow(e0, e1); e0 = e1; } 
	{ static const char *fv; int lo = 0, hi = -1, r, q; if (!fv) { fv = getenv("QVM_FTA"); if (!fv) fv = ""; } if (*fv && sscanf(fv, "%d,%d", &lo, &hi) == 2) for (r = lo; r <= hi && r < 49; r++) for (q = 0; q < 32; q++) vm_ftr[r][q] |= 0x80; } } /* TEST QVM_FTA=<lo>,<hi>: force floor flag on rows */
static uint8_t vm_anr[0x2d0], vm_ans[0x2d0]; /* wall anim table 0x89100 at the end of city_Render (ed_animsnap.py) */
static uint8_t *vm_bigr, *vm_bigs; static int vm_bigf, vm_bigrok, vm_bigsok; /* VM memory of a frame with a wall column >= 1200 px (step table 0x8d2b0 overrun) */
static int *vm_ents(int *n_out); static int *vm_enr, *vm_ens, vm_enrn, vm_ensn, vm_vlive; /* entity list at the end of city_Render (read from LIVE memory: vm_vlive, the flip snapshot vp() reads is one render old there) / shown copy */
static void hp_wseg(X86 *c) { int n = (int)c->r[XB], k; if (vm_bigf || n < 2 || n > 64) return; for (k = 0; k < n; k++) if (*(int16_t *)(vm_mem + 0x984aa + 4 * (n + k)) - *(int16_t *)(vm_mem + 0x984aa + 4 * k) + 1 >= 1200) { vm_bigf = 1; return; } } /* pass-through, entry of wall_DrawSegment 0x425ec / 0x42a44 / 0x42ef8 (point count EBX) */
#define SHN (74 + 9 * 4096 + 64 * 256)
static int vm_shr[SHN], vm_shs[SHN], vm_shrok, vm_shsok, vm_shser; /* FIX 10: shade tables as city_Render used them (9 table ptrs 0x82750 x8 + 0x83890, divisor s16 0x79418, 64 row ptrs 0x82770, table bytes, row bytes); shown copy at the flip, op 36 */
static int vm_shde = 110; static void hp_citye(X86 *c) { static int tn, tp = -1, tv[4]; (void)c; if (tp < 0) { const char *e = getenv("QVM_DIVT"); tp = e ? sscanf(e, "%d,%d,%d,%d,%d", &tn, tv, tv + 1, tv + 2, tv + 3) == 5 ? tn : 0 : 0; tn = 0; } if (tp > 0 && ++tn % tp == 0) *(int16_t *)(vm_mem + 0x79418) = (int16_t)tv[(tn / tp) & 3]; /* TEST QVM_DIVT=<period>,<v0>,<v1>,<v2>,<v3>: every <period>th render starts with that shade divisor (as a task would set it) */ vm_shde = *(const int16_t *)(vm_mem + 0x79418); } /* entry hook 0x4736c */
static void vm_shcap(void) { int i, k, n = 74; vm_shrok = 0;
	for (i = 0; i < 9; i++) { uint32_t p = *(const uint32_t *)(vm_mem + (i < 8 ? 0x82750 + 4 * i : 0x83890)); if (!p || p + 4096 > XM_SIZE) return; vm_shr[i] = (int)p; for (k = 0; k < 4096; k++) vm_shr[n++] = vm_mem[p + k]; }
	vm_shr[9] = vm_shde; /* divisor at city_Render ENTRY: city_DrawList resets it to 0x6e after an angled wall (decomp_q.c 39907), the floor and far items drew with the entry value */
	for (i = 0; i < 64; i++) { uint32_t p = *(const uint32_t *)(vm_mem + 0x82770 + 4 * i); vm_shr[10 + i] = (int)p; for (k = 0; k < 256; k++) vm_shr[n++] = p && p + 256 <= XM_SIZE ? vm_mem[p + k] : 0; }
	vm_shrok = 1; }
static void hp_cityr(X86 *c) { vm_shcap(); vm_bigrok = vm_bigf; if (vm_bigf) { if (!vm_bigr) vm_bigr = (uint8_t *)malloc(XM_SIZE); if (vm_bigr) memcpy(vm_bigr, vm_mem, XM_SIZE); else vm_bigrok = 0; } vm_bigf = 0; free(vm_enr); vm_vlive = 1; vm_enr = vm_ents(&vm_enrn); vm_vlive = 0; vm_wzcap(); vm_dvcap(vm_shde); vm_ftcap(); memcpy(vm_anr, vm_mem + 0x89100, 0x2d0); uint32_t bp = *(uint32_t *)(vm_mem + 0x83120); (void)c; vm_wok = bp && bp + 64000 <= XM_SIZE; if (vm_wok) { memcpy(vm_wbuf, vm_mem + bp, 64000); vm_wany = 1; } vm_wnew = 1; } /* pass-through hook at the ret 0x4783c */
static int *vm_page2d(int *n_out, uint32_t pic) { /* op 30: offsets (y * 320 + x) where the shown page differs from that buffer = 2D drawn after the view blit */
	int x, y, n = 0, *o = (int *)malloc(sizeof(int) * 64000); uint32_t st = (uint32_t)(vga_crtc[0xc] << 8 | vga_crtc[0xd]);
	static uint8_t m[64000]; int ps, k; /* hole fill: a 2D pixel whose colour equals the world pixel under it is not seen by the compare; 4+ of 8 neighbours 2D -> 2D too (page pixel = DOS world there anyway) */
	if (vm_vbok) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) m[y * 320 + x] = (uint8_t)(vga_pl[x & 3][(st + y * 80 + (x >> 2)) & 0xffff] != vm_vbuf[(x & 3) * 16000 + y * 80 + (x >> 2)] || vm_w2d[(x & 3) * 16000 + y * 80 + (x >> 2)]);
	if (vm_vbok && pic > 0x10000u && pic + 64000 <= (uint32_t)XM_SIZE) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { uint8_t pc = vm_mem[pic + y * 320 + x]; if (pc && vga_pl[x & 3][(st + y * 80 + (x >> 2)) & 0xffff] != pc) m[y * 320 + x] = 1; } /* 12-01 FIX 15: side view (pic = door picture): the port draws the picture where it is not the key 0, so a page pixel that differs from it is 2D too (view switch side -> front draws the cab on the page with no flip: long2 c5 f13460) */
	if (vm_vbok) for (ps = 0; ps < 2; ps++) { for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { const uint8_t *q = m + y * 320 + x; if (!*q) { int dx, dy, c = 0; k = 0; for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) if ((dx || dy) && y + dy >= 0 && y + dy < 200 && x + dx >= 0 && x + dx < 320) { c++; k += q[dy * 320 + dx] & 1; } if (k * 2 >= c) m[y * 320 + x] = 2; } } /* 12-01: screen edge pixels too (half of the neighbours that exist; side view bottom row 2 px) */ for (k = 0; k < 64000; k++) if (m[k] == 2) m[k] = 1; }
	if (vm_vbok) for (k = 0; k < 64000; k++) if (m[k]) o[n++] = k;
	{ static int ln = -9999; const char *e = getenv("QVM_P2DN"); if (e && (n - ln > 1000 || ln - n > 1000)) { FILE *f = fopen(e, "a"); if (f) { fprintf(f, "%d %d" "\n", (int)vm_nflip, n); fclose(f); } ln = n; } } /* TEST QVM_P2DN=<file>: 2D pixel count changes */
	if (n > 56000) for (n = 0; n < 64000; n++) o[n] = n; /* 12-01: a full-screen 2D screen (map) over a stale view buffer: equal-by-chance pixels are 2D too */
	*n_out = n; return o;
}
static uint8_t vm_wshow[64000]; static int vm_wshok; /* world-only buffer of the frame now on screen (TEST op 31) */
static void vm_snapf(void) { if (vm_wnew) { memcpy(vm_wzs, vm_wzr, sizeof vm_wzs); memcpy(vm_wzsn, vm_wzn, sizeof vm_wzsn); memcpy(vm_fts, vm_ftr, sizeof vm_fts); memcpy(vm_dvs, vm_dvr, sizeof vm_dvs); memcpy(vm_ans, vm_anr, sizeof vm_ans); if (vm_enr) { free(vm_ens); vm_ens = vm_enr; vm_ensn = vm_enrn; vm_enr = 0; } { uint8_t *bt = vm_bigs; vm_bigs = vm_bigr; vm_bigr = bt; vm_bigsok = vm_bigrok; vm_bigrok = 0; } vm_wzok = 1; } vm_wshok = vm_wok && vm_wnew; vm_wnew = 0; if (vm_wok) memcpy(vm_wshow, vm_wbuf, 64000); { uint32_t bp = *(uint32_t *)(vm_mem + 0x83120); vm_vbok = bp && bp + 64000 <= XM_SIZE; if (vm_vbok) memcpy(vm_vbuf, vm_mem + bp, 64000); { int wi; for (wi = 0; wi < 64000; wi++) vm_w2d[wi] = (uint8_t)(vm_vbok && vm_wany && vm_vbuf[wi] != vm_wbuf[wi]); vm_wok = 0; /* 12-01 FIX 15: a flip with no city_Render since the last one (vm_wok 0) still shows what the game drew into the view buffer: compare with the last world buffer (long2 c5 f13460 black box 48 x 13) */ } } if (vm_shrok) { if (!vm_shsok || memcmp(vm_shs, vm_shr, sizeof vm_shs)) { memcpy(vm_shs, vm_shr, sizeof vm_shs); vm_shser++; } vm_shsok = 1; vm_shrok = 0; } if (vm_splrok) { memcpy(vm_spl, vm_splr, sizeof vm_spl); vm_splrok = 0; } else if (*(const int16_t *)(vm_mem + 0x836d4) != 2) vm_spl[0] = 0; memcpy(vm_dacs, vga_dac, 768); memcpy(vm_snap, vm_mem + VS_LO, sizeof vm_snap); vm_snapok = 1; } /* vm_on_flip: globals of the frame now on screen */
static const uint8_t *vp(uint32_t a) { return vm_snapok && !vm_vlive && a >= VS_LO && a < VS_HI - 8 ? vm_snap + (a - VS_LO) : vm_mem + a; }
#define VD(a_) (*(const uint32_t *)vp(a_))
#define VOK(p_) ((p_) > 0x10000u && (p_) < (uint32_t)XM_SIZE - 64)
static const char *vm_bank(uint32_t ptr) {
	static const struct { uint32_t g; const char *n; } G[] = {{0x83180, "EXPLO"}, {0x83188, "CITYOBJ"}, {0x8318c, "CITYGUN"}, {0x7f38c, "SHAD8DK"}, {0x83100, "FIRE"}, {0x7f744, "EFFECTS"}, {0x8312c, "ETRACERS"}, {0x83130, "EMINES"}, {0x8310c, "BLAMMOG"}, {0x83124, "EPLASMA"}, {0x83128, "EMISSILE"}, {0x83134, "MINEWALK"}, {0x7f390, "MFLASH"}, {0x7f394, "SPIKE"}, {0x7f510, "UZISPR"}, {0x7f740, "DAMAGE"}, {0x7f2d0, "PUMTFR1"}, {0x7f2dc, "CYCTSPR"},
		{0x7f2e4, "CYCTWIN"}, {0x7f2fc, "CAB1SPR"}, {0x7f300, "COMPSPR"}, {0x8315c, "PEDH1"}, {0x83160, "PEDH2"}, {0x83164, "PEDH3"}, {0x83168, "PEDH4"}};
	static char nm[17]; int c = *(const uint16_t *)vp(0x836ca), i, j, k, ty; uint32_t lp, n, g;
	if (c == 5) c = 1;
	for (i = 0; i < 8 && c < 5; i++) {
		if (i < 7) { ty = *(const int16_t *)vp(0x83410 + c * 14 + i * 2); if (ty < 0 || ty >= 21) continue; lp = VD(0x77000 + 4 * ty); } else lp = VD(0x770dc + 4 * c);
		for (j = 0; j < 8 && VOK(lp); j++) {
			n = VD(lp + 8 * j); g = VD(lp + 8 * j + 4); if (!n) break;
			if (!VOK(n) || !VOK(g) || VD(g) != ptr) continue;
			for (k = 0; k < 16 && vm_mem[n + k] && vm_mem[n + k] != '.'; k++) nm[k] = (char)(vm_mem[n + k] >= 'a' && vm_mem[n + k] <= 'z' ? vm_mem[n + k] - 32 : vm_mem[n + k]);
			nm[k] = 0; return nm;
		}
	}
	for (i = 0; i < (int)(sizeof G / sizeof G[0]); i++) if (VD(G[i].g) == ptr) return G[i].n;
	for (lp = 0x76a00; lp < 0x77000; lp += 4) { /* every (name, global) pair of the sprite load lists */
		n = *(const uint32_t *)(vm_mem + lp); g = *(const uint32_t *)(vm_mem + lp + 4);
		if (n < 0x70000 || n >= 0x77000 || g < 0x7f2c0 || g >= 0x7f3a0 || (g & 3) || VD(g) != ptr) continue;
		for (k = 0; k < 16 && vm_mem[n + k] && vm_mem[n + k] != '.'; k++) nm[k] = (char)(vm_mem[n + k] >= 'a' && vm_mem[n + k] <= 'z' ? vm_mem[n + k] - 32 : vm_mem[n + k]);
		nm[k] = 0; return nm;
	}

	for (i = 0; i < 5; i++) { /* owned weapon of slot i first: several files share one bank global (plasma1..4.spr -> 0x7f4ec), table 0x774b8 + slot * 0x14 + type * 4 -> entry */
		ty = *(const int16_t *)vp(0x81368 + 8 * i); if (ty <= 0 || ty >= 5) continue;
		lp = VD(0x774b8 + i * 0x14 + ty * 4); if (!VOK(lp)) continue;
		for (j = 0; j < 3; j++) { n = VD(lp + 16 * j); g = VD(lp + 16 * j + 12); if (n >= 0x70000 && n < 0x77000 && g >= 0x7f000 && g < 0x80000 && VD(g) == ptr) break; } /* entry 0 = cockpit sprite, 1.. = shot banks (16 bytes each) */
		if (j == 3) continue;
		for (k = 0; k < 16 && vm_mem[n + k] && vm_mem[n + k] != '.'; k++) nm[k] = (char)(vm_mem[n + k] >= 'a' && vm_mem[n + k] <= 'z' ? vm_mem[n + k] - 32 : vm_mem[n + k]);
		nm[k] = 0; return nm;
	}
	for (lp = 0x77100; lp < 0x77800; lp += 4) { /* weapon tables (0x774b8 and before): entry = name ptr, x, y, .., bank global at +0xc (gun1.spr -> 0x7f4fc = shots of wpnA) */
		n = *(const uint32_t *)(vm_mem + lp); g = *(const uint32_t *)(vm_mem + lp + 12);
		if (n < 0x70000 || n >= 0x77000 || g < 0x7f000 || g >= 0x80000 || (g & 3) || VD(g) != ptr) continue;
		for (k = 0; k < 16 && vm_mem[n + k] && vm_mem[n + k] != '.'; k++) nm[k] = (char)(vm_mem[n + k] >= 'a' && vm_mem[n + k] <= 'z' ? vm_mem[n + k] - 32 : vm_mem[n + k]);
		nm[k] = 0; return nm;
	}
	return 0;
}
static int vm_part(int *o, uint32_t bank, int idx, int dx, int dy) { /* one part: 8 name chars, frame, dx, dy, byte after the frame; 0 = unknown bank */
	const char *f = VOK(bank) ? vm_bank(bank) : 0; int k, e = 0;
	if (!f) return 0;
	for (k = 0; k < 8; k++) { if (!f[k]) e = 1; o[k] = e ? 0 : f[k]; }
	o[8] = idx; o[9] = dx; o[10] = dy; o[11] = 0;
	if (idx >= 0 && idx < vm_mem[bank]) { const uint8_t *h = vm_mem + bank + 1 + 4 * idx; uint32_t a = bank + (uint32_t)(h[2] | h[3] << 8) + (uint32_t)h[0] * h[1]; if (VOK(a)) o[11] = vm_mem[a]; } /* byte after the frame data (header spr_LoadBank 0x3925c: n, n x (dim, dim, u16 offset from the bank start)): blit 0x41ef0 reads it as row h of the last column */
	return 1;
}
/* out: [entity count, unknown banks], then per entity x, y, z, size, shade, mirror, part count, parts (12 ints each). Entities = slots of the table 0x7ef10 (24 B)
   that are in the sorted draw list 0x8e440 (20 B: ptr, type 1) of the last frame; list length = s16 0x913ac[u16 0x91418 - 1]. */
static int *vm_ents(int *n_out) {
	int *o = (int *)malloc(sizeof(int) * (2 + 40 * (7 + 31 * 12))), n = 2, i, k, nc, L, seen[40] = {0};
	o[0] = o[1] = 0; nc = *(const uint16_t *)vp(0x91418); L = nc > 0 && nc <= 49 ? *(const int16_t *)vp(0x913ac + 2 * (nc - 1)) : 0;
	for (i = 0; i < L && L <= 400; i++) { uint32_t p = VD(0x8e440 + 20 * i) - 0x7ef10; if (VD(0x8e440 + 20 * i + 4) == 1 && p % 24 == 0 && p / 24 < 40) seen[p / 24] = 1; }
	for (i = 0; i < 40; i++) {
		const uint8_t *e = vp(0x7ef10 + i * 24); uint32_t a = *(const uint32_t *)e, sp = *(const uint32_t *)(e + 16); int x = *(const int32_t *)(e + 4), y = *(const int32_t *)(e + 8), fl = e[20], np = 0;
		if (!seen[i] || !VOK(a) || !VOK(sp) || x <= 0 || x >= 1 << 20 || y <= 0 || y >= 1 << 20) continue;
		if (fl & 0x80) { for (k = 0; k < (fl & 0x1f); k++) { const uint8_t *q = vm_mem + sp + k * 8; uint32_t pp = *(const uint32_t *)q; if (VOK(pp) && vm_part(o + n + 7 + np * 12, VD(pp), (int8_t)q[4], (int8_t)q[5], (int8_t)q[6])) np++; else o[1]++; } }
		else if (vm_part(o + n + 7, sp, fl & 0x3f, 0, 0)) np = 1; else o[1]++;
		if (!np) continue;
		o[n] = x; o[n + 1] = y; o[n + 2] = *(const int16_t *)(e + 12); o[n + 3] = *(const int16_t *)(e + 14); o[n + 4] = (int8_t)e[21]; o[n + 5] = fl & 0x40 ? 1 : 0; o[n + 6] = np; n += 7 + np * 12; o[0]++;
	}
	*n_out = n; return o;
}
static int *qg_op(const int *data, int nd, const int *cam, int *n_out) {
	int i, *o = 0; *n_out = 0;
	switch (cam[0]) {
	case 0: o = (int *)malloc(sizeof(int)); o[0] = qg_load((const uint8_t *)data, cam[1]); *n_out = 1; break;
	case 1: if (qg_mem) qg_start(cam[1], cam[2], cam[5]); break;
	case 2:
		if (!qg_mem) break;
		if (W(0x836ea) == 0) { for (i = 0; i < nd; i++) if (data[i] > 0 && data[i] < 0x80) KEY(data[i]) = 1; }
		else { memset(&KEY(0), 0, 0x80); for (i = 0; i < nd; i++) if (data[i] > 0 && data[i] < 0x80) KEY(data[i]) = 1; }
		qg_tick(cam[1]);
		o = (int *)malloc(sizeof(int) * 11); *n_out = 11; o[8] = W(0x836ae); o[9] = W(0x832d2); o[10] = W(0x832d4); /* 8..10: object records (count, page, frame of record 0) */
		o[0] = D(0x83230); o[1] = D(0x83234); o[2] = W(0x8362c); o[3] = D(0x83238); o[4] = W(0x836ea); o[5] = W(0x836da); o[6] = W(0x835cc); o[7] = W(0x836d0);
		break;
	case 5: if (!qg_mem) break; { uint8_t *t = (uint8_t *)malloc(nd + 1); for (i = 0; i < nd; i++) t[i] = (uint8_t)data[i]; obj_LoadDat(t, nd); free(t); } break; /* OBJn.DAT bytes as ints */
	case 6: free(qg_city); qg_city = (int *)malloc(sizeof(int) * (nd + 1)); memcpy(qg_city, data, sizeof(int) * nd); break; /* city blob */
	case 7: free(qg_objs); qg_objs = (int *)malloc(sizeof(int) * (nd + 1)); memcpy(qg_objs, data, sizeof(int) * nd); break; /* object table */
	case 4: if (!qg_mem) break; o = (int *)malloc(sizeof(int)); o[0] = qc_set(data, nd); *n_out = 1; break;
	case 21: for (i = 0; i < nd && i < (int)sizeof vm_dir - 1; i++) vm_dir[i] = (char)data[i]; vm_dir[i] = 0; break; /* game folder, one char per int */
	case 20: { static char d[512]; memcpy(d, vm_dir, sizeof d); o = (int *)malloc(sizeof(int)); o[0] = vm_load((const uint8_t *)data, cam[1], d); *n_out = 1; } break; /* DOS image bytes, cam[1] = byte count */
	case 22: { /* run cam[1] ms; data = (scancode, down) pairs; out = 64000 RGBA pixels as ints + [run result, 0x836ea, 0x83706, stop ip, flips] */
		int r; if (!vm_mem) break;
		vm_on_flip = vm_snapf;
		for (i = 0; i + 1 < nd; i += 2) vm_key(data[i], data[i + 1]);
		r = vm_run(VM_IPS / 1000 * (cam[1] > 0 && cam[1] < 500 ? cam[1] : 16));
		o = (int *)malloc(sizeof(int) * 64005); vm_screen((uint8_t *)o); o[64000] = r; o[64001] = *(int16_t *)(vm_mem + 0x836ea); o[64002] = vm_mem[0x83706]; o[64003] = (int)vm_cpu.ip0; o[64004] = (int)vm_nflip; *n_out = 64005;
	} break;
	case 30: if (vm_mem) o = vm_page2d(n_out, nd >= 1 ? (uint32_t)data[0] : 0); break;
	case 35: if (vm_mem && vm_bigsok && vm_bigs) { o = (int *)malloc(XM_SIZE); memcpy(o, vm_bigs, XM_SIZE); *n_out = XM_SIZE / 4; } else { o = (int *)malloc(sizeof(int)); o[0] = 0; *n_out = 1; } break;
	case 36: if (vm_mem && vm_shsok) { int full = cam[1] != vm_shser; *n_out = full ? 1 + SHN : 1; o = (int *)malloc(sizeof(int) * (size_t)*n_out); o[0] = vm_shser; if (full) memcpy(o + 1, vm_shs, sizeof vm_shs); } break; /* shade tables of the shown frame: [serial] when cam[1] has it, else [serial, blob] */
	case 34: if (vm_mem && vm_wzok) { int k; o = (int *)malloc(sizeof(int) * 0x2d0); for (k = 0; k < 0x2d0; k++) o[k] = vm_ans[k]; *n_out = 0x2d0; } break;
	case 37: if (vm_mem && vm_wzok) { o = (int *)malloc(sizeof vm_dvs); memcpy(o, vm_dvs, sizeof vm_dvs); *n_out = 52; } break; /* shade divisor split of the shown frame (vm_dvcap) */
	case 33: if (vm_mem && vm_wzok) { int k; o = (int *)malloc(sizeof(int) * 49 * 32); for (k = 0; k < 49 * 32; k++) o[k] = vm_fts[k / 32][k % 32]; *n_out = 49 * 32; } break;
	case 32: if (vm_mem && vm_wzok) { int b, w, k = 0; o = (int *)malloc(sizeof(int) * 127 * 129); for (b = 1; b < 128; b++) { o[k++] = vm_wzsn[b]; for (w = 0; w < vm_wzsn[b] * 2; w++) o[k++] = vm_wzs[b][w]; } *n_out = k; } break; /* wall z of the shown frame: per block 1..127 [n, (z, word +16) * n] */
	case 31: if (vm_mem) { int x, y; o = (int *)malloc(sizeof(int) * 64001); for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { const uint8_t *d = vm_dacs + 3 * vm_wshow[(x & 3) * 16000 + y * 80 + (x >> 2)]; int r = d[0] & 63, g = d[1] & 63, b = d[2] & 63; o[y * 320 + x] = (r << 2 | r >> 4) | (g << 2 | g >> 4) << 8 | (b << 2 | b >> 4) << 16; } o[64000] = vm_wshok; *n_out = 64001; } break; /* TEST: DOS world-only frame as RGB ints + valid flag */
	case 25: if (vm_mem) { *n_out = 1 + vm_spl[0] * 3; o = (int *)malloc(sizeof vm_spl); memcpy(o, vm_spl, sizeof vm_spl); } break; /* windshield splats of the shown frame: [n, n * (frame, x, y)] */
	case 26: if (vm_mem && vm_snapok) { o = (int *)malloc(sizeof(int) * 768); for (i = 0; i < 768; i++) { int v = (getenv("QVM_DACS") ? vm_dacs : vga_dac)[i] & 63; o[i] = v << 2 | v >> 4; } *n_out = 768; } break; /* 12-01: LIVE DAC (a VGA shows the current DAC; fades write it with no flip: M key, Esc). TEST QVM_DACS=1 = old flip snapshot */
	case 24: if (vm_mem && vm_ens) { o = (int *)malloc(sizeof(int) * vm_ensn); memcpy(o, vm_ens, sizeof(int) * vm_ensn); *n_out = vm_ensn; } else if (vm_mem) o = vm_ents(n_out); break; /* entities DOS drew last frame, for the GPU renderer */
	case 27: if (vm_mem) for (i = 0; i + 2 < nd; i += 3) { uint8_t *q = vm_mem + (data[i] & 0xffffff); if (data[i + 1] == 1) *q = (uint8_t)data[i + 2]; else if (data[i + 1] == 2) *(uint16_t *)q = (uint16_t)data[i + 2]; else *(int32_t *)q = data[i + 2]; } break; /* TEST poke of live VM memory: data = (address, kind 1 / 2 / 4, value) */
	case 28: if (vm_mem && nd >= 2 && data[1] > 0 && data[1] <= 65536) { const uint8_t *q = vm_mem + (data[0] & 0xffffff); o = (int *)malloc(sizeof(int) * data[1]); for (i = 0; i < data[1]; i++) o[i] = q[i]; *n_out = data[1]; } break; /* bulk byte read: data = (address, count) */
	case 23: /* VM memory read for the GPU renderer: data = (address, kind) pairs; kind 1 = byte, 2 = u16, -2 = s16, else s32 */
		if (!vm_mem) break;
		o = (int *)malloc(sizeof(int) * (nd / 2 + 1)); *n_out = nd / 2;
		for (i = 0; i + 1 < nd; i += 2) { const uint8_t *q = vp(data[i] & 0xffffff); o[i / 2] = data[i + 1] == 1 ? *q : data[i + 1] == 2 ? *(const uint16_t *)q : data[i + 1] == -2 ? *(const int16_t *)q : *(const int32_t *)q; }
		break;
	case 3:
		if (!qg_mem) break;
		o = (int *)malloc(sizeof(int) * (nd / 2 + 1)); *n_out = nd / 2;
		for (i = 0; i + 1 < nd; i += 2) o[i / 2] = data[i + 1] == 1 ? B(data[i]) : data[i + 1] == 2 ? (uint16_t)W(data[i]) : data[i + 1] == -2 ? W(data[i]) : D(data[i]);
		break;
	}
	return o;
}

#ifdef QGAME_SELFTEST
#include <stdio.h>
int main(int argc, char **argv) {
	FILE *f = fopen(argc > 1 ? argv[1] : "../../ghidra/bin/q.bin", "rb"); static uint8_t buf[QG_SIZE]; int n, i, div = argc > 2 ? atoi(argv[2]) : 12;
	if (!f) { printf("no q.bin\n"); return 1; }
	n = (int)fread(buf, 1, QG_SIZE, f); fclose(f);
	if (!qg_load(buf, n)) return 1;
	if (argc > 3 && !strcmp(argv[2], "bay")) { /* function oracle: player_EngineState hand vs DOS 0x2ca94 on a VM memory dump (argv[3] = tas .mem), all bay triples x wall angle x heading x speed */
		uint8_t *A = xm, *M = (uint8_t *)malloc(XM_SIZE), *Bm = (uint8_t *)malloc(XM_SIZE); X86 cpu; FILE *g = fopen(argv[3], "rb"); int bad = 0, runs = 0, ent = 0, bi, wa, hd, sp; uint32_t q;
		if (!g) { printf("no mem\n"); return 1; }
		fread(M, 1, XM_SIZE, g); fclose(g); x86_init(&cpu);
		for (bi = -1; bi < 8; bi++) for (wa = 0; wa < 360; wa += 7) for (hd = 0; hd < 0x1680; hd += 0x1d3) for (sp = -1; sp < 2; sp++) {
			int nd = 0, p, pass;
			for (pass = 0; pass < 2; pass++) {
				uint8_t *T = pass ? Bm : A; memcpy(T + QG_BASE, M + QG_BASE, QG_SIZE); xm = T; qg_mem = T + QG_BASE;
				p = D(0x76a14 + (int)W(0x836ca) * 4);
				if (bi >= 0 && W(p + bi * 6) != 99 && bi < 6) { W(0x836c4) = W(p + bi * 6); W(0x836b8) = W(p + bi * 6 + 2); } else if (bi == 6) { W(0x836c4) = W(p); W(0x836b8) = 77; } else if (bi == 7) { W(0x836c4) = 99; W(0x836b8) = 99; } else { W(0x836c4) = 1; W(0x836b8) = 1; }
				W(0x836a2) = (int16_t)wa; W(0x7eae0) = (int16_t)hd; W(0x835cc) = (int16_t)(sp * 37); W(0x835c6) = (int16_t)(sp * 29 - 5); W(0x835c8) = (int16_t)(11 - sp * 43); W(0x835bc) = 0; W(0x835b2) = 0;
				if (!pass) player_EngineState();
				else { cpu.r[XA] = 0; cpu.r[XD] = 0; cpu.r[XB] = 0; cpu.r[XC] = 0; if (!x86_call(&cpu, 0x2ca94, 200000)) { printf("EMU STOP %s ip %x\n", cpu.err, cpu.ip0); return 1; } }
			}
			xm = A; qg_mem = A + QG_BASE; runs++; if (W(0x835bc)) ent++;
			for (q = QG_BASE; q < QG_BASE + QG_SIZE; q += 2) if (*(uint16_t *)(A + q) != *(uint16_t *)(Bm + q)) { if (bad < 4) printf("bi %d wa %d hd %d sp %d diff %x hand %d dos %d\n", bi, wa, hd, sp, q, *(int16_t *)(A + q), *(int16_t *)(Bm + q)); nd++; }
			if (nd) bad++;
		}
		printf("bay oracle runs %d entered %d bad %d city %d\n", runs, ent, bad, (int)W(0x836ca)); return bad != 0;
	}
	if (argc > 3 && !strcmp(argv[2], "fn")) { /* function oracles on a VM memory dump: map_ReadTile 0x2ccc4, shake_Update 0x383dc */
		uint8_t *A = xm, *M = (uint8_t *)malloc(XM_SIZE), *Bm = (uint8_t *)malloc(XM_SIZE); X86 cpu; uint8_t O7[6], O8[6], O5[6], O6[6], O10[6], O0[6], O4[6], O3[6]; FILE *g = fopen(argv[3], "rb"); int bad = 0, runs = 0, hits = 0, wt = 0, wl = 0, wp = 0, rk = 0, rh = 0, dh = 0, k9 = 0, t, i2, j2, pass; int16_t wold = 0; uint32_t q;
		if (!g) { printf("no mem"); return 1; }
		fread(M, 1, XM_SIZE, g); fclose(g); x86_init(&cpu); memcpy(A, M, XM_SIZE); memcpy(Bm, M, XM_SIZE);
		M[0x52686] = 0xC3; M[0x3925c] = 0xC3; /* snd_Play, spr_LoadBank -> ret on the DOS side */
		memcpy(O7, M + 0x22d74, 6); memcpy(O8, M + 0x22dd8, 6); memcpy(O5, M + 0x20ccc, 6); memcpy(O6, M + 0x20e70, 6); memcpy(O10, M + 0x21260, 6); memcpy(O0, M + 0x22420, 6); memcpy(O4, M + 0x1d544, 6); memcpy(O3, M + 0x13fac, 6); M[0x5272c] = 0xC3; M[0x25f4b] = 0xC3; /* snd_PlayVol, gfx_GlyphF -> ret */
		{ static const uint32_t hd[11] = {0x22420, 0, 0, 0x13fac, 0x1d544, 0x20ccc, 0x20e70, 0x22d74, 0x22dd8, 0, 0x21260}; for (t = 0; t < 11; t++) if (hd[t]) { M[hd[t]] = 0x05; *(uint32_t *)(M + hd[t] + 1) = (uint32_t)(t + 1) << 16; M[hd[t] + 5] = 0xC3; } } /* entity handlers -> add eax, (kind + 1) << 16; ret */
		for (t = 0; t < 13; t++) for (i2 = 0; i2 < (t == 2 ? 16 : t == 1 ? 4 : 64); i2++) for (j2 = 0; j2 < (t == 2 ? 32 : t == 1 ? 40 : t ? 256 : 64); j2++) {
			static const int zs[6] = {-200, -20, 0, 20, 60, 100}; int nd = 0, x = t > 2 ? i2 * 0x200 + (j2 & 15) * 33 + 5 : i2 * 0x200 + 0x123, y = t > 2 ? (i2 * 7 % 64) * 0x200 + (j2 >> 4) * 33 + 9 : j2 * 0x200 + 0x77, z = zs[(i2 + j2) % 6], rv = 0;
			for (pass = 0; pass < 2; pass++) {
				uint8_t *T = pass ? Bm : A; memcpy(T + QG_BASE, M + QG_BASE, QG_SIZE); xm = T; qg_mem = T + QG_BASE; qg_hand = t >= 9;
				if (t >= 9) { memcpy(T + 0x22d74, O7, 6); memcpy(T + 0x22dd8, O8, 6); memcpy(T + 0x20ccc, O5, 6); memcpy(T + 0x20e70, O6, 6); memcpy(T + 0x21260, O10, 6); memcpy(T + 0x22420, O0, 6); memcpy(T + 0x1d544, O4, 6); memcpy(T + 0x13fac, O3, 6); }
				if (t == 5) { D(0x83230) = x; D(0x83234) = y; D(0x83238) = z; }
				if (t >= 7) { uint32_t rs = (uint32_t)(i2 * 256 + j2) * 2654435761u + 77; int n, e, p;
#define RR(m) ((int)((rs = rs * 1664525u + 1013904223u) >> 10) % (m))
					static const int16_t hs[4] = {0, 0x10, 0x28, 0x40}, vs[3] = {4, 0x10, 0x20}, kd[4] = {3, 4, 4, 7}, k10[4] = {5, 6, 10, 0};
					D(0x83230) = x; D(0x83234) = y; D(0x83238) = z; W(0x7eae0) = (int16_t)RR(0x1680); W(0x83676) = RR(8) != 0; W(0x91414) = (int16_t)RR(256); W(0x82402) = 7; B(0x836fe) = (uint8_t)RR(4);
					for (n = 0; n < 12; n++) D(0x7e880 + n * 16) = RR(3) ? -1 : 5;
					for (n = 0; n < 20; n++) { e = n + 1; W(0x82ea8 + n * 2) = (int16_t)e; p = ENT(e); W(p + 0x48) = RR(4) != 0; D(p + 8) = x + RR(400) - 200; D(p + 0xc) = y + RR(400) - 200; W(p + 4) = (int16_t)(z + RR(80) - 40); W(p + 0x3e) = hs[RR(4)]; W(p + 0x42) = vs[RR(3)]; W(p + 0x24) = t == 12 ? 3 : t == 11 ? 4 : t == 10 ? k10[RR(4)] : t == 9 ? 7 + RR(2) : t == 8 ? (int16_t)RR(12) : kd[RR(4)]; if (t >= 9) { W(p + 0x34) = RR(3) ? 0 : 5; W(p + 0x36) = (int16_t)RR(4); } if (t >= 11) { static const int16_t k28[8] = {0xb, 1, 2, 3, 5, 0, 10, 4}; W(p + 0x28) = k28[RR(8)]; W(p + 0x70) = (int16_t)RR(2); W(p + 0x5c) = RR(4) == 0; W(p + 0x68) = (int16_t)(RR(30) + 1); W(p + 0x10) = (int16_t)(RR(600) - 300); W(p + 0x12) = (int16_t)(RR(600) - 300); } if (t == 12) { static const int16_t k48[6] = {1, 1, 2, 9, 3, 1}; W(p + 0x48) = k48[RR(6)]; W(p + 0x4c) = (int16_t)RR(20); W(p + 0x52) = (int16_t)RR(360); W(p + 0x58) = (int16_t)RR(0x7000); }
						if (t == 10) { W(p + 0x48) = (int16_t)RR(4); W(p + 0x16) = (int16_t)(RR(0x9000) - 0x1000); W(p + 0x10) = (int16_t)(RR(600) - 300); W(p + 0x12) = (int16_t)(RR(600) - 300); W(p + 0x4c) = RR(2) ? 0 : 7; } W(p + 0x28) = RR(2) ? 0xb : 2; W(p + 0x46) = (int16_t)RR(50); }
					W(0x83650) = 0;
					if (t == 12) { W(0x7eae0) = (int16_t)RR(0x1680); W(0x835ba) = (int16_t)RR(8); W(0x835ac) = (int16_t)(RR(3) - 1); } if (t >= 11) { W(0x836bc) = (int16_t)(RR(5) - 1); W(0x8363a) = (int16_t)RR(2); W(0x8138c) = (int16_t)RR(4); }
					if (t >= 10) { W(0x8363c) = (int16_t)RR(0x1680); W(0x98f16) = (int16_t)RR(10); W(0x835c6) = (int16_t)(RR(64) - 32); W(0x835c8) = (int16_t)(RR(64) - 32); W(0x793f2) = (int16_t)(RR(3) - 1); }
					if (t >= 9) { for (n = 0; n < 4; n++) W(0x82e70 + n * 2) = RR(2) ? 4 : 1; D(0x835ca) = (int)(RR(0x4000) - 0x1000) << 12; W(0x83590) = (int16_t)RR(2); W(0x8359a) = (int16_t)RR(2); W(0x8234c) = RR(2) ? 0 : (int16_t)RR(9); W(0x82348) = (int16_t)RR(4); W(0x836d0) = (int16_t)RR(8); } }
				if (t == 6) { uint32_t s0 = (uint32_t)(i2 * 256 + j2) * 2654435761u; static const int16_t wm[8] = {0, 0, 0, 0, 0, 0, 1, 2}, ct[4] = {0, 0, 2, 3}; D(0x83230) = x; D(0x83234) = y; D(0x83238) = z + (int)(s0 >> 28) - 8; W(0x7922c) = wm[s0 & 7]; if (ct[(s0 >> 3) & 3]) W(0x836ca) = ct[(s0 >> 3) & 3]; W(0x7eae0) = (int16_t)((s0 >> 5) % 0x1680); W(0x836d8) = (int16_t)(zs[(s0 >> 18) % 6] - 0x14 * ((s0 >> 21) & 1)); W(0x835a2) = (s0 & 0x100) ? -1 : 1; W(0x83590) = (int16_t)((s0 >> 9) & 1); D(0x8359c) = (int32_t)((s0 >> 10 & 0x7ff) - 0x300) << 16 | (s0 >> 22 & 3); W(0x835a0) = (int16_t)((s0 >> 24) & 3); W(0x8359a) = (int16_t)((s0 >> 26) & 1); W(0x836e4) = (int16_t)((s0 >> 27) & 1); { uint32_t s1 = (s0 ^ (s0 >> 7)) * 40503u; static const int16_t wtl[3] = {0x67, 0x70, 0x29}; wp = D(0x830a8) + (x >> 9) * 2 + W(0x8356c) * (y >> 9) * 2; if (!pass) wold = *(int16_t *)(T + wp); if ((s1 >> 8 & 3) == 0) *(int16_t *)(T + wp) = (int16_t)((wold & ~0x7f) | wtl[(s1 >> 10) % 3]); if (s1 >> 13 & 1) W(0x82f70 + (*(int16_t *)(T + wp) & 0x7f) * 2) = 0x10; } }
				if (t == 2) { static const int16_t ka[4] = {0, 0xe, 0xf, 5}, ar[4] = {0, 1, 2, 5}; int16_t fc[4]; fc[0] = 0; fc[1] = W(0x8357c); fc[2] = 3; fc[3] = 100; W(0x8356e) = ka[i2 & 3]; W(0x82344) = ar[i2 >> 2]; W(0x82340) = (int16_t)(j2 & 3); W(0x793fc) = fc[(j2 >> 2) & 3]; W(0x83560) = (j2 & 16) ? 0x71 : 5; }
				else if (t) { W(0x8359c) = (int16_t)i2; W(0x8359a) = (int16_t)(j2 % 14); W(0x793f2) = (int16_t)(j2 % 3 - 1); D(0x83238) = j2 * 3 - 20; }
				if (!pass) { if (t == 3) rv = math_DistTest3(x, y, z); else if (t == 4) rv = math_Dist2D(x, y); else if (t == 5) rv = math_Dist2DB(); else if (t >= 8) { rv = ent_DispatchHits(); dh += rv != 0; if (t >= 9) { k9 += rv != 0; rv = 0; } } else if (t == 7) { player_RamCheck(); rk += W(0x83650) == -3; rh += W(0x83650) == 3; } else if (t == 6) { water_Update(); wt += W(0x7922a) == 1; wl += qg_wave; qg_wave = 0; } else if (t == 2) player_TileDamage(); else if (t) shake_Update(); else map_ReadTile(x, y); }
				else { cpu.r[XA] = t == 0 || (t > 2 && t < 6) ? x : 0; cpu.r[XD] = t == 0 || (t > 2 && t < 6) ? y : 0; cpu.r[XB] = t == 3 ? z : 0; cpu.r[XC] = 0; if (!x86_call(&cpu, t >= 8 ? 0x2d1c8 : t == 7 ? 0x347b0 : t == 6 ? 0x37c00 : t == 5 ? 0x47bec : t == 4 ? 0x47af4 : t == 3 ? 0x479e4 : t == 2 ? 0x38644 : t ? 0x383dc : 0x2ccc4, 200000)) { printf("EMU STOP %s ip %x", cpu.err, cpu.ip0); return 1; } }
			}
			if (t == 6) { *(int16_t *)(A + wp) = wold; *(int16_t *)(Bm + wp) = wold; }
			if (t == 8 && (rv ? rv != (int)cpu.r[XA] : cpu.r[XA] >= 0x10000)) { if (bad < 6) printf("t 8 i %d j %d hand %x dos %x ", i2, j2, rv, (int)cpu.r[XA]); nd++; }
			if (t > 2 && t < 6 && rv != (int)cpu.r[XA]) { if (bad < 6) printf("t %d x %d y %d z %d hand %d dos %d ", t, x, y, z, rv, (int)cpu.r[XA]); nd++; }
			if (t > 2 && rv) hits++; if (t >= 9 && j2 == 255 && i2 == 63) printf("t%d handler hits %d ", t, k9);
			xm = A; qg_mem = A + QG_BASE; runs++;
			for (q = QG_BASE; q < QG_BASE + QG_SIZE; q += 2) if (*(uint16_t *)(A + q) != *(uint16_t *)(Bm + q)) { if (bad < 6) printf("t %d i %d j %d diff %x hand %d dos %d ", t, i2, j2, q, *(int16_t *)(A + q), *(int16_t *)(Bm + q)); nd++; }
			if (nd) bad++;
		}
		printf("height hits %d water tile %d wave load %d ram kill %d ram hit %d dispatch %d ", hits, wt, wl, rk, rh, dh); printf("fn oracle runs %d bad %d mapw %d tile %d shake %d\n", runs, bad, (int)W(0x8356c), (int)W(0x83560), (int)W(0x8359a)); return bad != 0;
	}
	if (argc > 3) { /* oracle: hand port (memory A) against the DOS code in the interpreter (memory B), task 0 only */
		uint8_t *A = xm, *Bm = (uint8_t *)malloc(XM_SIZE); X86 cpu; int t, nt = atoi(argv[3]), bad = 0; uint32_t q;
		qg_start(10000, 10000, 0); memcpy(Bm, A, XM_SIZE); x86_init(&cpu);
		for (t = 0; t < nt && bad < 3; t++) {
			int k = t == 1 ? 0x1c : t > 1 ? 0x48 : 0, nd = 0; uint32_t h;
			if (k) { A[0x81208 + k] = 1; Bm[0x81208 + k] = 1; }
			*(int16_t *)(A + 0x83580) = (int16_t)div; *(int16_t *)(Bm + 0x83580) = (int16_t)div; A[0x836fe] = 0; Bm[0x836fe] = 0;
			xm = A; task_Call(D(TREC(0, 0)), 0);
			xm = Bm; h = *(uint32_t *)(Bm + TREC(0, 0)); cpu.r[XA] = 0; cpu.r[XD] = 0; cpu.r[XB] = 0; cpu.r[XC] = 0;
			if (!x86_call(&cpu, h, 2000000)) { printf("t%d EMU STOP %s ip %x a %x (handler %x, %lld steps)\n", t, cpu.err, cpu.ip0, cpu.erra, h, cpu.n); { int z; for (z = 1; z <= 8; z++) printf(" call@%x", cpu.calls[(cpu.ncall - z) & 7]); puts(""); } bad = 3; }
			xm = A;
			for (q = QG_BASE; q < QG_BASE + QG_SIZE; q += 2) if (*(uint16_t *)(A + q) != *(uint16_t *)(Bm + q)) { if (nd < 16) printf("t%d diff %x hand %d dos %d\n", t, q, *(int16_t *)(A + q), *(int16_t *)(Bm + q)); nd++; }
			if (nd) { printf("t%d: %d words differ\n", t, nd); bad++; }
		}
		printf("oracle ticks %d steps %lld bad %d\n", t, cpu.n, bad);
		return 0;
	}
	qg_start(10000, 10000, 0);
	qg_tick(div); if (W(0x836ea) != 0 || W(0x836da) != 1) { printf("FAIL banner state %d %d\n", W(0x836ea), W(0x836da)); return 1; }
	KEY(0x1c) = 1; qg_tick(div); if (W(0x836ea) != 1) { printf("FAIL key start\n"); return 1; }
	for (i = 0; i < 2000 && W(0x836ea) == 1; i++) qg_tick(div);
	if (W(0x836ea) != 2 || D(0x83238) != 0) { printf("FAIL drop %d h %d after %d\n", W(0x836ea), D(0x83238), i); return 1; }
	printf("drop frames %d\n", i);
	KEY(0x48) = 1;
	for (i = 0; i < 300; i++) { qg_tick(div); if (i % 60 == 59) printf("gas f%d speed %d x %d y %d h %d\n", i + 1, W(0x835cc), D(0x83230), D(0x83234), W(0x7eae0)); }
	if (W(0x835cc) <= 0 || (D(0x83230) == 10000 && D(0x83234) == 10000)) { printf("FAIL no motion\n"); return 1; }
	KEY(0x4b) = 1; for (i = 0; i < 60; i++) qg_tick(div);
	printf("left 60f: h %d steer %d x %d y %d\n", W(0x7eae0), W(0x835ae), D(0x83230), D(0x83234));
	if (W(0x7eae0) == 0) { printf("FAIL no turn\n"); return 1; }
	KEY(0x4b) = 0; KEY(0x48) = 0; KEY(0x50) = 1; for (i = 0; i < 600; i++) qg_tick(div);
	printf("brake 600f: speed %d (floor %d)\n", W(0x835cc), W(0x835c4));
	if (W(0x835cc) != W(0x835c4)) { printf("FAIL reverse cap\n"); return 1; }
	{ /* wall: 40x40 city of block 1 = one wall along y at x 256 (n 8, dy 64), drive +x into it */
		static int cd[3 + 180 + 1600 + 17]; int j; cd[0] = 40; cd[1] = 40; cd[2] = 1;
		for (j = 0; j < 1600; j++) cd[183 + j] = 1;
		cd[1783] = 1; cd[1784] = 8; cd[1785] = 0; cd[1786] = 64; cd[1787] = 64; cd[1788] = 256; cd[1789] = 0; cd[1790] = 20;
		if (qc_set(cd, 1801) != 1) { printf("FAIL qc_set\n"); return 1; }
		for (j = 0; j < 4; j++) {
			qg_start(10240 + 40, 10240 + 200, j * 1440); W(0x836ea) = 2; D(0x83238) = 0; memset(&KEY(0), 0, 0x80); KEY(0x48) = 1;
			for (i = 0; i < 400; i++) qg_tick(div);
			printf("wall h %d: x %d y %d speed %d health %d wallang %d camz %d\n", j * 1440, D(0x83230), D(0x83234), W(0x835cc), W(0x836d0), W(0x836a2), W(0x8369e));
		}
	}
	printf("qgame selftest ok\n");
	return 0;
}
#endif
