/* qvm.c: the DOS game (Q.EXE image, game_Main 0x364d0) running in x86i with high-level stand-ins for DOS:
   files + heap (Watcom rt_* hooks), VGA (planar memory at 0xA0000, sequencer / graphics / CRTC / DAC ports),
   timer (19 Hz timer_Isr 0x3759c), keyboard (int 9 handler from int 21h AH=25h, port 0x60), no sound (0x996ee = 0).
   Virtual clock = instructions run (VM_IPS per second); vsync waits on port 0x3DA skip the clock ahead.
   Test exe: zig cc -O2 -w -DQVM_TEST qvm.c -o qvm_test.exe ; qvm_test.exe <q.bin> <game dir> <seconds> [keys t:scan,...] */
#ifdef QG_NATIVE
static void qg_native_hooks(void); /* qgame.c */
#endif
#ifdef QVM_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "x86i.c"
#else
#include <stdio.h>
#endif
#ifdef _WIN32
#include <direct.h>
#define vm_chdir _chdir
#else
#include <unistd.h>
#define vm_chdir chdir
#endif

#define VM_IPS 30000000LL
#define VM_VSYNC (VM_IPS / 70)
#define VM_TIMER (VM_IPS / 19)
#define VM_HEAP0 0x200000u
#define VM_HEAP1 (XM_SIZE - 0x100000u)
#define VM_FILE0 0x1f0000u
#define VM_ISTACK 0x1ef000u
#define VM_NFILE 32

static uint32_t last_ip; static int polls; /* port 0x3da poll state (file level: hookchk restores it after the native body) */
static X86 vm_cpu; static uint8_t *vm_mem; static long long vm_clk, vm_tnext; static int vm_exit, vm_verbose, vm_timer_on, vm_started;
static uint32_t vm_vec[256]; static uint8_t vm_scan; static char vm_dir[512]; static long long vm_nopen, vm_nflip; static void (*vm_on_flip)(void); /* test hook: called at each page flip (CRTC start low byte), memory = the state that drew the frame */
static FILE *vm_fp[VM_NFILE]; static FILE *vm_fh[VM_NFILE];
static const char *vm_note; static uint32_t vm_notea;

/* ---- VGA ---- */
static uint8_t vga_pl[4][0x10000], vga_latch[4], vga_seq[8], vga_gc[16], vga_crtc[32], vga_dac[768], vga_si, vga_gi, vga_ci, vga_misc; static int vga_dw, vga_dr, vga_ff;
static uint32_t vga_rd1(uint32_t a) { int p; if (vga_seq[4] & 8) return vga_pl[a & 3][a >> 2]; for (p = 0; p < 4; p++) vga_latch[p] = vga_pl[p][a]; return vga_latch[vga_gc[4] & 3]; }
static void vga_wr1(uint32_t a, uint8_t v) {
	int p, wm = vga_gc[5] & 3, mask = vga_seq[2], bm = vga_gc[8];
	if (vga_seq[4] & 8) { if (mask >> (a & 3) & 1) vga_pl[a & 3][a >> 2] = v; return; }
	for (p = 0; p < 4; p++) if (mask >> p & 1) vga_pl[p][a] = wm == 1 ? vga_latch[p] : (uint8_t)((v & bm) | (vga_latch[p] & ~bm));
}
static uint32_t vga_mmr(uint32_t a, int s) { uint32_t v = 0; int i; for (i = 0; i < s; i++) v |= vga_rd1((a + i) & 0xffff) << (i * 8); return v; }
static void vga_mmw(uint32_t a, int s, uint32_t v) { int i; for (i = 0; i < s; i++) vga_wr1((a + i) & 0xffff, (uint8_t)(v >> (i * 8))); }
static void vga_mode(int m) { memset(vga_seq, 0, sizeof vga_seq); memset(vga_gc, 0, sizeof vga_gc); memset(vga_crtc, 0, sizeof vga_crtc); vga_seq[2] = 0xf; vga_seq[4] = m == 0x13 ? 0xe : 2; vga_gc[5] = 0x40; vga_gc[8] = 0xff; vga_misc = (uint8_t)m; vga_crtc[7] = 0x1f; vga_crtc[9] = 0x41; vga_crtc[0x18] = 0xff; memset(vga_pl, 0, sizeof vga_pl); }
/* 320x200 RGBA of the displayed page (CRTC start address) */
static void vm_screen(uint8_t *o) {
	int x, y; uint32_t st = (uint32_t)(vga_crtc[0xc] << 8 | vga_crtc[0xd]); int rb = vga_crtc[0x13] ? vga_crtc[0x13] * 2 : 80; /* row bytes per plane: CRTC offset 0x13 (map screen mapscr_Run 0x282a0 sets a 640 wide page = 160) */
	/* split screen: line compare (CRTC 0x18 + bit 4 of 7 + bit 6 of 9), scanlines doubled; below it the display restarts at VGA offset 0 (vga_7530e 0x7530e sets it, dash lives there) */
	int lc = vga_crtc[0x18] | (vga_crtc[7] & 0x10) << 4 | (vga_crtc[9] & 0x40) << 3, sy = (lc + 2) >> 1;
	for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { int i = vga_pl[x & 3][((y >= sy ? (uint32_t)((y - sy) * rb) : st + y * rb) + (x >> 2)) & 0xffff] * 3, k; for (k = 0; k < 3; k++) { int v = vga_dac[i + k] & 63; *o++ = (uint8_t)(v << 2 | v >> 4); } *o++ = 255; }
}
static void vm_out(X86 *c, int port, int s, uint32_t v) {
	if (s > 1 && (port == 0x3c4 || port == 0x3ce || port == 0x3d4)) { vm_out(c, port, 1, v & 0xff); vm_out(c, port + 1, 1, (v >> 8) & 0xff); return; }
	switch (port) {
	case 0x3c4: vga_si = v & 7; break;
	case 0x3c5: vga_seq[vga_si] = (uint8_t)v; break;
	case 0x3ce: vga_gi = v & 15; break;
	case 0x3cf: vga_gc[vga_gi] = (uint8_t)v; break;
	case 0x3d4: vga_ci = v & 31; break;
	case 0x3d5: vga_crtc[vga_ci] = (uint8_t)v; if (vga_ci == 0xd) vm_nflip++; if (vga_ci == 0xc && vm_on_flip) vm_on_flip(); break; /* vga_SetStartAddr 0x7528d writes index 0xd first, then 0xc: the flip is whole at 0xc */
	case 0x3c8: vga_dw = (v & 0xff) * 3; break;
	case 0x3c7: vga_dr = (v & 0xff) * 3; break;
	case 0x3c9: vga_dac[vga_dw % 768] = (uint8_t)(v & 63); vga_dw++; break;
	default: break;
	}
}
static uint32_t vm_in(X86 *c, int port, int s) {
	switch (port) {
	case 0x3da: { /* bit 3 = vertical retrace (last 1/16 of the frame), bit 0 = display off; a polling loop skips the clock to the next edge */
		long long ph = vm_clk % VM_VSYNC, edge = VM_VSYNC * 15 / 16;
		vga_ff = 0;
		if (c->ip0 == last_ip) { if (++polls > 2) { vm_clk += ph < edge ? edge - ph : VM_VSYNC - ph; polls = 0; ph = vm_clk % VM_VSYNC; } } else { last_ip = c->ip0; polls = 0; }
		return ph >= edge ? 9 : 0; }
	case 0x3c5: return vga_seq[vga_si];
	case 0x3cf: return vga_gc[vga_gi];
	case 0x3d5: return vga_crtc[vga_ci];
	case 0x3c9: { uint32_t v = vga_dac[vga_dr % 768]; vga_dr++; return v; }
	case 0x60: return vm_scan;
	case 0x201: return 0xff;
	default: return 0;
	}
}

/* ---- heap: first fit over [VM_HEAP0, VM_HEAP1) ---- */
static struct { uint32_t a, n; int used; } vm_blk[8192]; static int vm_nblk;
static uint32_t vm_alloc(uint32_t n) {
	int i, j; n = (n + 15) & ~15u; if (!n) n = 16;
	if (!vm_nblk) { vm_blk[0].a = VM_HEAP0; vm_blk[0].n = VM_HEAP1 - VM_HEAP0; vm_blk[0].used = 0; vm_nblk = 1; }
	for (i = 0; i < vm_nblk; i++) if (!vm_blk[i].used && vm_blk[i].n >= n) {
		if (vm_blk[i].n > n && vm_nblk < 8192) { for (j = vm_nblk; j > i + 1; j--) vm_blk[j] = vm_blk[j - 1]; vm_nblk++; vm_blk[i + 1].a = vm_blk[i].a + n; vm_blk[i + 1].n = vm_blk[i].n - n; vm_blk[i + 1].used = 0; vm_blk[i].n = n; }
		vm_blk[i].used = 1; memset(xm + vm_blk[i].a, 0, n); return vm_blk[i].a;
	}
	return 0;
}
static void vm_free(uint32_t a) {
	int i, j;
	for (i = 0; i < vm_nblk; i++) if (vm_blk[i].a == a && vm_blk[i].used) {
		vm_blk[i].used = 0;
		if (i + 1 < vm_nblk && !vm_blk[i + 1].used) { vm_blk[i].n += vm_blk[i + 1].n; for (j = i + 1; j < vm_nblk - 1; j++) vm_blk[j] = vm_blk[j + 1]; vm_nblk--; }
		if (i > 0 && !vm_blk[i - 1].used) { vm_blk[i - 1].n += vm_blk[i].n; for (j = i; j < vm_nblk - 1; j++) vm_blk[j] = vm_blk[j + 1]; vm_nblk--; }
		return;
	}
}

/* ---- Watcom runtime stand-ins (register calls: eax, edx, ebx, ecx; result eax) ---- */
static const char *vm_str(uint32_t a) { return a < XM_SIZE - 256 ? (const char *)(xm + a) : ""; }
/* game files live in vm_dir (never written: 11-27 a killed test run left KCITY.BSP at 0 bytes); what the game writes goes to vm_dir/../vmsave, and reads look there first. wr: 0 read, 1 create, 2 update in place (copied over first) */
static const char *vm_path(const char *nm, int wr) {
	static char b[800], g[800]; FILE *f, *o; int ch; long n = 0;
	if (!vm_dir[0]) { snprintf(g, sizeof g, "%s", nm); return g; }
	snprintf(g, sizeof g, "%s/%s", vm_dir, nm); snprintf(b, sizeof b, "%s/../vmsave", vm_dir);
	if (wr) {
#ifdef _WIN32
		_mkdir(b);
#else
		mkdir(b, 0777);
#endif
	}
	snprintf(b, sizeof b, "%s/../vmsave/%s", vm_dir, nm);
	f = fopen(b, "rb"); if (f) { fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); }
	if (wr == 1) return b;
	if (n > 0) return b;
	if (wr == 2 && (f = fopen(g, "rb")) != 0) { o = fopen(b, "wb"); if (o) { while ((ch = fgetc(f)) != EOF) fputc(ch, o); fclose(o); } fclose(f); return o ? b : g; }
	return g;
}
static int vm_fidx(uint32_t fp) { int i = (int)((fp - VM_FILE0) / 32); return fp >= VM_FILE0 && i < VM_NFILE && vm_fp[i] ? i : -1; }
static void h_fopen(X86 *c) {
	int i; const char *nm = vm_str(c->r[XA]), *md = vm_str(c->r[XD]); char m[8]; FILE *f;
	snprintf(m, sizeof m, "%s%s", md, strchr(md, 'b') ? "" : "b");
	f = fopen(vm_path(nm, strchr(md, 'w') || strchr(md, 'a') ? 1 : strchr(md, '+') ? 2 : 0), m); vm_nopen++;
	if (vm_verbose) fprintf(stderr, "[vm] fopen %s %s %s\n", nm, md, f ? "ok" : "FAIL");
	c->r[XA] = 0;
	if (f) { for (i = 0; i < VM_NFILE && vm_fp[i]; i++) {} if (i < VM_NFILE) { vm_fp[i] = f; c->r[XA] = VM_FILE0 + (uint32_t)i * 32; } else fclose(f); }
	x86_ret(c);
}
static void h_fread(X86 *c) { int i = vm_fidx(c->r[XC]); uint32_t n = c->r[XD] * c->r[XB], got = 0; if (i >= 0 && c->r[XA] < XM_SIZE && n <= XM_SIZE - c->r[XA]) got = (uint32_t)fread(xm + c->r[XA], 1, n, vm_fp[i]); c->r[XA] = c->r[XD] ? got / c->r[XD] : 0; x86_ret(c); }
static void h_fwrite(X86 *c) { int i = vm_fidx(c->r[XC]); uint32_t n = c->r[XD] * c->r[XB], got = 0; if (i >= 0 && c->r[XA] < XM_SIZE && n <= XM_SIZE - c->r[XA]) { got = (uint32_t)fwrite(xm + c->r[XA], 1, n, vm_fp[i]); fflush(vm_fp[i]); } c->r[XA] = c->r[XD] ? got / c->r[XD] : 0; x86_ret(c); }
static void h_fputc(X86 *c) { int i = vm_fidx(c->r[XD]); uint32_t ch = c->r[XA] & 0xff; if (i >= 0) fputc((int)ch, vm_fp[i]); c->r[XA] = i >= 0 ? ch : (uint32_t)-1; x86_ret(c); } /* rt_fputc 0x547db: eax = char, edx = FILE* (bsp_WriteNode 0x45538) */
static void h_fclose(X86 *c) { int i = vm_fidx(c->r[XA]); if (i >= 0) { fclose(vm_fp[i]); vm_fp[i] = 0; } c->r[XA] = 0; x86_ret(c); }
static void h_fseek(X86 *c) { int i = vm_fidx(c->r[XA]); c->r[XA] = i >= 0 ? (uint32_t)fseek(vm_fp[i], (long)(int32_t)c->r[XD], (int)c->r[XB]) : (uint32_t)-1; x86_ret(c); }
static void h_ftell(X86 *c) { int i = vm_fidx(c->r[XA]); c->r[XA] = i >= 0 ? (uint32_t)ftell(vm_fp[i]) : (uint32_t)-1; x86_ret(c); }
static void h_fgetc(X86 *c) { int i = vm_fidx(c->r[XA]); c->r[XA] = i >= 0 ? (uint32_t)fgetc(vm_fp[i]) : (uint32_t)-1; x86_ret(c); }
static void h_malloc(X86 *c) { uint32_t n = c->r[XA]; c->r[XA] = vm_alloc(n); if (!c->r[XA]) { vm_note = "heap full"; vm_notea = n; } x86_ret(c); }
static void h_free(X86 *c) { vm_free(c->r[XA]); x86_ret(c); }
static void h_ret0(X86 *c) { c->r[XA] = 0; x86_ret(c); }
static void h_ret(X86 *c) { x86_ret(c); }
static void h_ret1(X86 *c) { c->r[XA] = 1; x86_ret(c); }
static void h_exit(X86 *c) { vm_exit = 1; x86_ret(c); }
static void h_time(X86 *c) { if (c->r[XA] && c->r[XA] < XM_SIZE - 4) *(uint32_t *)(xm + c->r[XA]) = 0x2f000000u; c->r[XA] = 0x2f000000u; x86_ret(c); } /* fixed clock: runs repeat */
static void h_sndinit(X86 *c) { *(uint16_t *)(xm + 0x996ee) = 0; x86_ret(c); }
static void h_timer_on(X86 *c) { vm_timer_on = 1; x86_ret(c); }
static void h_timer_off(X86 *c) { vm_timer_on = 0; x86_ret(c); }

/* ---- software interrupts ---- */
static void vm_int(X86 *c, int k) {
	uint32_t ax = c->r[XA] & 0xffff, ah = ax >> 8, al = ax & 0xff; int i;
	c->cf = 0;
	if (k == 0x10) {
		if (ah == 0) vga_mode((int)(al & 0x7f));
		else if (ah == 0x0f) c->r[XA] = (c->r[XA] & ~0xffffu) | 0x5000u | vga_misc;
		else if (ax == 0x1012) { uint32_t p = c->r[XD], n = (c->r[XC] & 0xffff) * 3, b = (c->r[XB] & 0xff) * 3; for (i = 0; i < (int)n && b + i < 768 && p + i < XM_SIZE; i++) vga_dac[b + i] = xm[p + i] & 63; }
		else if (ax == 0x1010) { uint32_t b = (c->r[XB] & 0xff) * 3; vga_dac[b] = (c->r[XD] >> 8) & 63; vga_dac[b + 1] = (c->r[XC] >> 8) & 63; vga_dac[b + 2] = c->r[XC] & 63; }
		return;
	}
	if (k == 0x21) {
		switch (ah) {
		case 0x25: vm_vec[al] = c->r[XD]; return;
		case 0x35: c->r[XB] = vm_vec[al]; return;
		case 0x30: c->r[XA] = 5; return;
		case 0x2c: c->r[XC] = 0; c->r[XD] = 0; return;
		case 0x2a: c->r[XC] = 1994; c->r[XD] = 0x0101; return;
		case 0x4c: vm_exit = 1; return;
		case 0x3d: { FILE *f = fopen(vm_path(vm_str(c->r[XD]), (al & 3) ? 2 : 0), (al & 3) ? "r+b" : "rb"); if (vm_verbose) fprintf(stderr, "[vm] open %s %s\n", vm_str(c->r[XD]), f ? "ok" : "FAIL"); for (i = 0; f && i < VM_NFILE && vm_fh[i]; i++) {} if (!f || i >= VM_NFILE) { if (f) fclose(f); c->cf = 1; c->r[XA] = 2; return; } vm_fh[i] = f; c->r[XA] = (uint32_t)i + 5; return; }
		case 0x3e: i = (int)(c->r[XB] & 0xffff) - 5; if (i >= 0 && i < VM_NFILE && vm_fh[i]) { fclose(vm_fh[i]); vm_fh[i] = 0; } return;
		case 0x3f: i = (int)(c->r[XB] & 0xffff) - 5; if (i >= 0 && i < VM_NFILE && vm_fh[i] && c->r[XD] < XM_SIZE && c->r[XC] <= XM_SIZE - c->r[XD]) c->r[XA] = (uint32_t)fread(xm + c->r[XD], 1, c->r[XC], vm_fh[i]); else c->r[XA] = 0; return;
		case 0x40: i = (int)(c->r[XB] & 0xffff) - 5; if (i >= 0 && i < VM_NFILE && vm_fh[i] && c->r[XD] < XM_SIZE && c->r[XC] <= XM_SIZE - c->r[XD]) c->r[XA] = (uint32_t)fwrite(xm + c->r[XD], 1, c->r[XC], vm_fh[i]); else c->r[XA] = c->r[XC]; return;
		case 0x42: i = (int)(c->r[XB] & 0xffff) - 5; if (i >= 0 && i < VM_NFILE && vm_fh[i]) { long p; fseek(vm_fh[i], (long)(int32_t)((c->r[XC] & 0xffff) << 16 | (c->r[XD] & 0xffff)), (int)al); p = ftell(vm_fh[i]); c->r[XA] = (uint32_t)p & 0xffff; c->r[XD] = ((uint32_t)p >> 16) & 0xffff; } else c->cf = 1; return;
		case 0x44: c->r[XD] = 0x80; return;
		default: break;
		}
	}
	if (k == 0x33) { c->r[XA] = 0; return; }
	if (k == 0x16) { c->zf = 1; c->r[XA] = 0; return; }
	c->err = "int"; c->erra = (uint32_t)(k << 16) | ax;
}

/* ---- interrupt handlers of the game, called between two instructions ---- */
static void vm_nested(uint32_t addr, int iret) {
	X86 sv = vm_cpu; X86 *c = &vm_cpu;
	c->r[XSP] = VM_ISTACK;  /* own stack, like the DOS extender: the wall drawer must not see pushes at its ESP */
	if (iret) push(c, getfl(c), 4);
	push(c, 0, 4);
	if (!x86_call(c, addr, 200000)) { const char *e = c->err; uint32_t ip = c->ip0; vm_cpu = sv; vm_cpu.err = e; vm_cpu.ip0 = ip; return; }
	sv.n = c->n; vm_cpu = sv;
}
static void vm_key(int scan, int down) { uint8_t *xm0 = xm; if (!vm_vec[9] || !vm_started) return; xm = vm_mem; x_mmr = vga_mmr; x_mmw = vga_mmw; vm_scan = (uint8_t)((scan & 0x7f) | (down ? 0 : 0x80)); vm_nested(vm_vec[9], 1); xm = xm0; x_mmr = 0; x_mmw = 0; }

/* TEST (QVM_WPN): pass-through hook, no x86_ret: the map bit is cleared so the main loop runs the DOS function next */
static void hp_cityr(X86 *c); static void hp_citye(X86 *c); static void hp_msgd(X86 *c); static void hp_wseg(X86 *c); /* qgame.c */
static void hn_wpntest(X86 *c) { const char *e = getenv("QVM_WPN"); int k; for (k = 0; e && k < 5; k++) { int v = atoi(e); *(int16_t *)(xm + 0x81368 + k * 8) = (int16_t)v; if (v) *(int16_t *)(xm + 0x8136c + k * 8) = 50; e = strchr(e, ','); if (e) e++; } x_hmap[0x329fc - 0x10000] = 0; fprintf(stderr, "wpntest set at ip %x\n", c->eip); }
static int vm_load(const uint8_t *img, int n, const char *dir) {
	if (!vm_mem) vm_mem = (uint8_t *)calloc(1, XM_SIZE);
	if (!vm_mem || n <= 0 || n > 0x100000) return 0;
	memset(vm_mem, 0, XM_SIZE); memcpy(vm_mem + 0x10000, img, (size_t)n);
	snprintf(vm_dir, sizeof vm_dir, "%s", dir);
	vm_nblk = 0; vm_clk = 0; vm_tnext = VM_TIMER; vm_exit = 0; vm_timer_on = 0; vm_started = 0; memset(vm_vec, 0, sizeof vm_vec); vga_mode(3);
	x_nhooks = 0; memset(x_hmap, 0, sizeof x_hmap);
	x86_hook(0x52f4f, h_fopen); x86_hook(0x52fe5, h_fread); x86_hook(0x531af, h_fclose); x86_hook(0x5375e, h_fseek); x86_hook(0x5385a, h_ftell); x86_hook(0x533a3, h_fwrite); x86_hook(0x547db, h_fputc);
	x86_hook(0x535ac, h_malloc); x86_hook(0x536be, h_free); x86_hook(0x5358a, h_ret0); x86_hook(0x53690, h_exit); x86_hook(0x53c64, h_time);
	x86_hook(0x521c0, h_sndinit); x86_hook(0x523c8, h_ret); x86_hook(0x527fe, h_ret); x86_hook(0x375c4, h_timer_on); x86_hook(0x375e4, h_timer_off);
	x86_hook(0x54414, h_fgetc); x86_hook(0x5449d, h_fgetc);
	x86_hook(0x51b80, h_ret1); /* copyprot_Run: protection dropped (user 11-27) */
#ifdef QG_NATIVE
	{ const char *nv = getenv("QVM_NATIVE"); if (nv && atoi(nv)) qg_native_hooks(); } x86_hook(0x4783c, hp_cityr); x86_hook(0x4736c, hp_citye); x86_hook(0x33684, hp_msgd); x86_hook(0x425ec, hp_wseg); x86_hook(0x42a44, hp_wseg); x86_hook(0x42ef8, hp_wseg); if (getenv("QVM_WPN")) x86_hook(0x329fc, hn_wpntest); /* TEST weapon slots, see hn_wpntest */
#endif
	return 1;
}
/* run the game for dclk clock units; 0 = running, 1 = game exited, 2 = interpreter stop (vm_cpu.err) */
#define VM_NL "\n"
static FILE *vm_trf; static long long vm_trn, vm_tr1, vm_trs = 1;
static int vm_run(long long dclk) {
	if (!vm_started && getenv("QVM_TRACE")) { sscanf(getenv("QVM_TRACE"), "%lld:%lld:%lld", &vm_trn, &vm_tr1, &vm_trs); vm_trf = fopen("trace.txt", "w"); }
	X86 *c = &vm_cpu; long long end = vm_clk + dclk; uint8_t *xm0 = xm; int i;
	xm = vm_mem; x_mmr = vga_mmr; x_mmw = vga_mmw;
	if (!vm_started) {
		uint32_t argv = 0x1e0000, s0 = 0x1e0100; vm_started = 1; x86_init(c); c->on_int = vm_int; c->on_in = vm_in; c->on_out = vm_out;
		strcpy((char *)xm + s0, "Q.EXE"); *(uint32_t *)(xm + argv) = s0; *(uint32_t *)(xm + argv + 4) = s0; *(uint32_t *)(xm + argv + 8) = s0; *(uint32_t *)(xm + argv + 12) = 0;
		c->r[XA] = 1; c->r[XD] = argv; c->r[XB] = argv; c->r[XC] = 1; push(c, X_END, 4); c->eip = 0x364d0;
	}
	while (vm_clk < end && !c->err && !vm_exit && c->eip != X_END) {
		if (vm_trf && vm_clk >= vm_trn && vm_clk < vm_tr1) { vm_trn = vm_clk + vm_trs; fprintf(vm_trf, "%lld %lld %x %x %x %x %x %x %x %x %x %d%d%d%d%d%d" VM_NL, vm_clk, c->n, c->eip, c->r[0], c->r[1], c->r[2], c->r[3], c->r[4], c->r[5], c->r[6], c->r[7], c->cf, c->zf, c->sf, c->of, c->pf, c->df); } /* DEBUG lockstep trace: env QVM_TRACE=start:end:every */
		if (c->eip >= 0x10000 && c->eip < 0x80000 && x_hmap[c->eip - 0x10000]) { uint32_t e0 = c->eip; for (i = 0; i < x_nhooks; i++) if (x_hooks[i].a == c->eip) { c->ip0 = c->eip; x_hooks[i].f(c); break; } if (c->eip != e0 || i == x_nhooks) continue; } /* a hook that leaves eip alone is a pass-through: the game code runs next */
#ifdef QREC
		x_tk = &vm_clk; x_evt = end < vm_tnext ? end : vm_tnext; if (vm_trf && vm_clk < vm_tr1) { long long e = vm_trn > vm_clk + 1 ? vm_trn : vm_clk + 1; if (x_evt > e) x_evt = e; } rec_go(c);
#else
		x86_step(c); c->n++; vm_clk++;
#endif
		if (vm_clk >= vm_tnext) { vm_tnext += VM_TIMER; if (vm_timer_on) vm_nested(0x3759c, 0); }
	}
	xm = xm0; x_mmr = 0; x_mmw = 0;
	return c->err ? 2 : (vm_exit || c->eip == X_END) ? 1 : 0;
}

#ifdef QVM_TEST
static void vm_ppm(const char *path) { static uint8_t px[320 * 200 * 4]; FILE *f; int i; vm_screen(px); f = fopen(path, "wb"); if (!f) return; fprintf(f, "P6\n320 200\n255\n"); for (i = 0; i < 320 * 200; i++) fwrite(px + i * 4, 1, 3, f); fclose(f); }
/* TAS dumps (argv[6] = "<every>:<max>:<skip>"): at every <every>-th page flip while driving (0x83706 == 1, not paused) write tas_NNNN.ppm + tas_NNNN.mem (whole VM memory, file offset = address) */
static int tas_every, tas_max, tas_skip, tas_n, tas_k; static void vm_ppm(const char *path);
static int tas_force;
static void tas_flip(void) {
	char out[64]; FILE *f;
	if (tas_force) goto dump; /* TAS_DUMPT: dump at a tenth, for screens that never page-flip (static map screen) */
	if (xm[0x83706] != 1 || *(int16_t *)(xm + 0x836e8) || tas_n >= tas_max) return; /* 0x836ea is NOT a driving test: 0 after a clean boot, 2 after an Enter while driving (dash loses wheel + texts) */
	if (tas_k++ < tas_skip || (tas_k - 1 - tas_skip) % tas_every) return;
dump:
	snprintf(out, sizeof out, "tas_%04d.ppm", tas_n); vm_ppm(out);
	snprintf(out, sizeof out, "tas_%04d.mem", tas_n); f = fopen(out, "wb"); if (f) { fwrite(xm, 1, XM_SIZE, f); fclose(f); }
	snprintf(out, sizeof out, "tas_%04d.dac", tas_n); f = fopen(out, "wb"); if (f) { fwrite(vga_dac, 1, 768, f); fclose(f); } /* DAC at the flip (6-bit): palette effects like flash_WhiteStart 0x3b9e4 live only here */
	tas_n++;
}
static int pk_k[16], pk_t[16], pk_a[16], pk_v[16], pk_n;
int main(int argc, char **argv) {
	static uint8_t buf[0x100000]; FILE *f = fopen(argc > 1 ? argv[1] : "q.bin", "rb"); int n, t, secs = argc > 3 ? atoi(argv[3]) : 5, r = 0, z; char out[600], cwd[512];
	int kt[256], ks[256], kd[256], nk = 0; const char *kp = argc > 4 ? argv[4] : "";
	if (!f) { printf("no q.bin\n"); return 1; }
	n = (int)fread(buf, 1, sizeof buf, f); fclose(f);
	if (!_getcwd(cwd, sizeof cwd)) cwd[0] = 0;
	while (*kp && nk < 256) { char *e; kt[nk] = atoi(kp); kp = strchr(kp, ':'); if (!kp) break; ks[nk] = (int)strtol(kp + 1, &e, 16); kd[nk++] = *e == ':' ? atoi(e + 1) : 1; kp = strchr(e, ','); if (!kp) break; kp++; } /* tenth:scanhex[:tenths held] */
	if (argc > 6 && sscanf(argv[6], "%d:%d:%d", &tas_every, &tas_max, &tas_skip) >= 2 && tas_every > 0) vm_on_flip = tas_flip;
	{ char *pp = getenv("TAS_POKE"), *e; while (pp && *pp && pk_n < 16) { pk_t[pk_n] = (int)strtol(pp, &e, 10); if (*e != ':') break; pk_a[pk_n] = (int)strtol(e + 1, &e, 16); if (*e != ':') break; pk_v[pk_n] = (int)strtol(e + 1, &e, 10); if (pk_a[pk_n] > 0 && pk_a[pk_n] < XM_SIZE - 1) pk_n++; if (*e != ',') break; pp = e + 1; } }
	vm_verbose = argc > 5 && argv[5][0] == 'v';
	if (!vm_load(buf, n, argc > 2 ? argv[2] : ".")) return 1;
	for (t = 0; t < secs * 10 && !r; t++) { /* 0.1 s steps; key list = tenth:scancode (press then release next step) */
		for (z = 0; z < nk; z++) { if (kt[z] == t) vm_key(ks[z], 1); if (kt[z] + kd[z] == t) vm_key(ks[z], 0); }
		for (z = 0; z < pk_n; z++) if (pk_t[z] == t) { *(int16_t *)(vm_mem + pk_a[z]) = (int16_t)pk_v[z]; pk_k[z] = tas_k; } /* test only: TAS_POKE="tenth:addrhex:value,..." writes an s16 at that tenth */
		{ const char *dp = getenv("TAS_DUMPT"); while (dp && *dp) { if (atoi(dp) == t) { uint8_t *xm0 = xm; xm = vm_mem; tas_force = 1; tas_flip(); tas_force = 0; xm = xm0; } dp = strchr(dp, ','); if (dp) dp++; } } /* test only: TAS_DUMPT="tenth,tenth" forced dumps */
		r = vm_run(VM_IPS / 10);
		if (t % 10 == 9 || r) { snprintf(out, sizeof out, "%s/vm_%03d.ppm", cwd, t / 10); vm_ppm(out); }
	}
	{ int i, ns = 0, ng = 0; FILE *f = fopen(getenv("QVM_SMC") ? getenv("QVM_SMC") : "rec_smc.txt", "a"); for (i = 0; i < 0x70000; i++) if (x_smc[i]) { ns++; if (f) { int k; fprintf(f, "%x=", 0x10000 + i); if (x_smcv[i][0] > 3) fputc('*', f); else for (k = 0; k < x_smcv[i][0]; k++) fprintf(f, k ? ",%x" : "%x", x_smcv[i][1 + k]); fputc(' ', f); }
#ifdef QREC
		if (i < REC_N) ng += rec_cov[i];
#endif
	} if (f) fclose(f); printf("smc bytes %d unguarded %d ", ns, ng); }
#ifdef QREC
	{ int i, nd = 0; FILE *f = fopen("rec_img.bin", "wb"); if (f) { fwrite(vm_mem + 0x10000, 1, REC_N, f); fclose(f); } for (i = 0; i < REC_N; i++) nd += vm_mem[0x10000 + i] != RK[i]; printf("rec miss %lld live %lld imgdiff %d ", rec_nmiss, rec_nlive, nd); } /* self-modifying code check: tools/recomp.py --smc rec_img.bin */
#endif
	printf("vm r %d t %d steps %lld clk %lld opens %lld flips %lld mode %x start %x state %d/%d", r, t, vm_cpu.n, vm_clk, vm_nopen, vm_nflip, vga_misc, vga_crtc[0xc] << 8 | vga_crtc[0xd], *(int16_t *)(vm_mem + 0x836ea), *(int8_t *)(vm_mem + 0x83706));
	if (vm_note) printf(" note %s %x", vm_note, vm_notea);
	for (z = 0; z < pk_n; z++) printf(" poke@flip %d", pk_k[z]);
	puts("");
	if (r == 2) { printf("STOP %s ip %x a %x eip %x esp %x\n", vm_cpu.err, vm_cpu.ip0, vm_cpu.erra, vm_cpu.eip, vm_cpu.r[XSP]); for (z = 1; z <= 8; z++) printf(" call@%x", vm_cpu.calls[(vm_cpu.ncall - z) & 7]); puts(""); }
	return 0;
}
#endif
