#ifndef X86I_INCLUDED
#define X86I_INCLUDED
/* x86i.c: small 386 flat 32-bit interpreter that runs Q.EXE code straight from the DOS image (PILOT 11-27).
   Use: oracle for the hand port in qgame.c (same memory layout, diff after a call), later: run unported DOS functions as they are.
   Memory = one flat block xm (address 0 .. XM_SIZE), the image sits at its DOS address (0x10000), so qg_mem = xm + QG_BASE.
   Not emulated: segments (overrides ignored, far loads keep the offset), ports (in = 0, 0x3da toggles; out dropped), 16-bit addressing, x87 at 80 bits (double).
   Hooks: x86_hook(addr, fn) replaces a DOS function by a C one (fn must x86_ret). Errors stop the run: c->err, c->ip0 (instruction), c->erra. */
#include <math.h>
/* QREC_SPLIT: generated code lives in separate units (native/rec/*.c, tools/recbuild.py); shared data = one copy picked by the linker */
#ifdef QREC_SPLIT
#define XG __attribute__((selectany))
#else
#define XG static
#endif
#define XM_SIZE 0x1000000
#define X_END 0xfffffff0u
typedef struct X86 { uint32_t r[8], eip, ip0, erra; int cf, zf, sf, of, pf, df; double st[8]; int top; uint16_t fcw, fsw; const char *err; long long n; int vtog; uint32_t calls[8]; int ncall; void (*on_int)(struct X86 *, int); uint32_t (*on_in)(struct X86 *, int, int); void (*on_out)(struct X86 *, int, int, uint32_t); } X86;
enum { XA, XC, XD, XB, XSP, XBP, XSI, XDI };
XG uint8_t *xm;
typedef void (*xhook_fn)(X86 *);
XG struct { uint32_t a; xhook_fn f; } x_hooks[256]; XG int x_nhooks; XG uint8_t x_hmap[0x70000];
#define XERR(s) do { if (!c->err) { c->err = (s); } } while (0)
XG uint32_t (*x_mmr)(uint32_t, int); XG void (*x_mmw)(uint32_t, int, uint32_t); /* VGA window 0xA0000-0xAFFFF */
static int xok(X86 *c, uint32_t a) { if (a > XM_SIZE - 8) { if (!c->err) { c->err = "mem"; c->erra = a; } return 0; } return 1; }
static uint32_t ld(X86 *c, uint32_t a, int s) { if (a - 0xA0000u < 0x10000u && x_mmr) return x_mmr(a - 0xA0000u, s); if (!xok(c, a)) return 0; return s == 1 ? xm[a] : s == 2 ? *(uint16_t *)(xm + a) : *(uint32_t *)(xm + a); }
XG uint32_t x_wa, x_wip[2]; XG uint8_t x_wst[2][0x80];
#define X_UN 0x40000
XG int x_uon, x_un, x_uover; XG struct { uint32_t a; uint8_t o, n; } x_ul[X_UN]; /* undo log: writes outside the game image 0x10000..0xB0000 and below the stack, made while x_uon (hookchk ref run) */
XG uint8_t x_smc[0x70008], x_smcv[0x70008][4]; /* x_smcv: [0] = count (4 = more than 3), [1..3] = values written */ static void smc_note(uint32_t i, uint8_t v) { uint8_t *e = x_smcv[i]; int k; x_smc[i] = 1; for (k = 0; k < e[0] && k < 3; k++) if (e[1 + k] == v) return; if (e[0] < 3) e[1 + e[0]] = v; if (e[0] < 4) e[0]++; } /* bytes of the code range written at run time (self-modifying code): tools/recomp.py keeps such instructions on live bytes */ static void sto(X86 *c, uint32_t a, int s, uint32_t v) { if (a - 0x10000u < 0x70000u) { int k; for (k = 0; k < s; k++) smc_note(a - 0x10000 + k, (uint8_t)(v >> (8 * k))); } if (x_uon && (a < 0x10000 || a >= 0xB0000) && a < 0xF00000) { int k; for (k = 0; k < s; k++) { if (x_un < X_UN) { x_ul[x_un].a = a + k; x_ul[x_un].o = xm[a + k]; x_un++; } else x_uover = 1; } } if (x_wa && a + s > x_wa - 4 && a < x_wa + 4) { x_wip[a >= x_wa] = c->ip0; memcpy(x_wst[a >= x_wa], xm + x_wa - 4, 0x80); } if (a - 0xA0000u < 0x10000u && x_mmw) { x_mmw(a - 0xA0000u, s, v); return; } if (!xok(c, a)) return; if (s == 1) xm[a] = (uint8_t)v; else if (s == 2) *(uint16_t *)(xm + a) = (uint16_t)v; else *(uint32_t *)(xm + a) = v; }
static uint8_t f8(X86 *c) { uint8_t v = (uint8_t)ld(c, c->eip, 1); c->eip++; return v; }
static uint32_t f16(X86 *c) { uint32_t v = ld(c, c->eip, 2); c->eip += 2; return v; }
static uint32_t f32(X86 *c) { uint32_t v = ld(c, c->eip, 4); c->eip += 4; return v; }
static uint32_t fimm(X86 *c, int s) { return s == 1 ? f8(c) : s == 2 ? f16(c) : f32(c); }
static uint32_t gr(X86 *c, int i, int s) { if (s == 4) return c->r[i]; if (s == 2) return c->r[i] & 0xffff; return i < 4 ? c->r[i] & 0xff : (c->r[i - 4] >> 8) & 0xff; }
static void sr(X86 *c, int i, int s, uint32_t v) { if (s == 4) c->r[i] = v; else if (s == 2) c->r[i] = (c->r[i] & ~0xffffu) | (v & 0xffff); else if (i < 4) c->r[i] = (c->r[i] & ~0xffu) | (v & 0xff); else c->r[i - 4] = (c->r[i - 4] & ~0xff00u) | ((v & 0xff) << 8); }
static void push(X86 *c, uint32_t v, int s) { c->r[XSP] -= s; sto(c, c->r[XSP], s, v); }
static uint32_t pop(X86 *c, int s) { uint32_t v = ld(c, c->r[XSP], s); c->r[XSP] += s; return v; }
static void x86_ret(X86 *c) { c->eip = pop(c, 4); }
static void x86_hook(uint32_t a, xhook_fn f) { if (x_nhooks < 256 && a >= 0x10000 && a < 0x80000) { x_hooks[x_nhooks].a = a; x_hooks[x_nhooks].f = f; x_nhooks++; x_hmap[a - 0x10000] = 1; } }
typedef struct { int mod, reg, rm; uint32_t ea; } MR;
static MR mrm(X86 *c) {
	MR m; uint8_t b = f8(c); m.mod = b >> 6; m.reg = (b >> 3) & 7; m.rm = b & 7; m.ea = 0;
	if (m.mod != 3) {
		uint32_t a = 0;
		if (m.rm == 4) { uint8_t sb = f8(c); int sc = sb >> 6, ix = (sb >> 3) & 7, bs = sb & 7; if (ix != 4) a = c->r[ix] << sc; if (bs == 5 && m.mod == 0) a += f32(c); else a += c->r[bs]; }
		else if (m.rm == 5 && m.mod == 0) a = f32(c);
		else a = c->r[m.rm];
		if (m.mod == 1) a += (uint32_t)(int32_t)(int8_t)f8(c); else if (m.mod == 2) a += f32(c);
		m.ea = a;
	}
	return m;
}
static uint32_t rrm(X86 *c, MR *m, int s) { return m->mod == 3 ? gr(c, m->rm, s) : ld(c, m->ea, s); }
static void wrm(X86 *c, MR *m, int s, uint32_t v) { if (m->mod == 3) sr(c, m->rm, s, v); else sto(c, m->ea, s, v); }
static uint32_t msk(int s) { return s == 1 ? 0xffu : s == 2 ? 0xffffu : 0xffffffffu; }
static uint32_t sgb(int s) { return s == 1 ? 0x80u : s == 2 ? 0x8000u : 0x80000000u; }
static int32_t sx(uint32_t v, int s) { return s == 1 ? (int32_t)(int8_t)v : s == 2 ? (int32_t)(int16_t)v : (int32_t)v; }
static void szp(X86 *c, uint32_t r, int s) { uint32_t p = r & 0xff; r &= msk(s); c->zf = r == 0; c->sf = (r & sgb(s)) != 0; p ^= p >> 4; p ^= p >> 2; p ^= p >> 1; c->pf = !(p & 1); }
static uint32_t alu(X86 *c, int op, uint32_t a, uint32_t b, int s) { /* 0 add 1 or 2 adc 3 sbb 4 and 5 sub 6 xor 7 cmp */
	uint32_t m = msk(s), sg = sgb(s), r = 0; uint64_t t; int ci = c->cf; a &= m; b &= m;
	switch (op) {
	case 0: case 2: t = (uint64_t)a + b + (op == 2 ? ci : 0); r = (uint32_t)t & m; c->cf = t > m; c->of = ((~(a ^ b)) & (a ^ r) & sg) != 0; break;
	case 3: case 5: case 7: t = (uint64_t)b + (op == 3 ? ci : 0); r = (uint32_t)(a - t) & m; c->cf = (uint64_t)a < t; c->of = ((a ^ b) & (a ^ r) & sg) != 0; break;
	case 1: r = a | b; c->cf = c->of = 0; break;
	case 4: r = a & b; c->cf = c->of = 0; break;
	case 6: r = a ^ b; c->cf = c->of = 0; break;
	}
	szp(c, r, s); return r;
}
static uint32_t incdec(X86 *c, uint32_t a, int dec, int s) { int cf = c->cf; uint32_t r = alu(c, dec ? 5 : 0, a, 1, s); c->cf = cf; return r; }
static uint32_t shift(X86 *c, int k, uint32_t a, int n, int s) { /* 0 rol 1 ror 2 rcl 3 rcr 4 shl 5 shr 6 sal 7 sar */
	int bits = s * 8, i; uint32_t m = msk(s), sg = sgb(s), r; n &= 31; a &= m; if (!n) return a;
	switch (k) {
	case 0: r = a; for (i = 0; i < n; i++) r = ((r << 1) | ((r & sg) ? 1 : 0)) & m; c->cf = r & 1; c->of = ((r & sg) != 0) ^ c->cf; return r;
	case 1: r = a; for (i = 0; i < n; i++) r = ((r >> 1) | ((r & 1) ? sg : 0)) & m; c->cf = (r & sg) != 0; c->of = ((r & sg) != 0) ^ ((r & (sg >> 1)) != 0); return r;
	case 2: r = a; for (i = 0; i < n; i++) { int nc = (r & sg) != 0; r = ((r << 1) | (uint32_t)c->cf) & m; c->cf = nc; } c->of = ((r & sg) != 0) ^ c->cf; return r;
	case 3: r = a; for (i = 0; i < n; i++) { int nc = r & 1; r = ((r >> 1) | (c->cf ? sg : 0)) & m; c->cf = nc; } c->of = ((r & sg) != 0) ^ ((r & (sg >> 1)) != 0); return r;
	case 4: case 6: { uint64_t t = (uint64_t)a << n; r = (uint32_t)t & m; c->cf = (int)((t >> bits) & 1); c->of = ((r & sg) != 0) ^ c->cf; szp(c, r, s); return r; }
	case 5: r = n > 31 ? 0 : a >> n; c->cf = (a >> (n - 1)) & 1; c->of = (a & sg) != 0; szp(c, r, s); return r;
	default: { int32_t sa = sx(a, s); r = (uint32_t)(sa >> (n > 31 ? 31 : n)) & m; c->cf = (sa >> (n - 1 > 31 ? 31 : n - 1)) & 1; c->of = 0; szp(c, r, s); return r; }
	}
}
static int cc(X86 *c, int n) {
	int r;
	switch ((n >> 1) & 7) { case 0: r = c->of; break; case 1: r = c->cf; break; case 2: r = c->zf; break; case 3: r = c->cf || c->zf; break; case 4: r = c->sf; break; case 5: r = c->pf; break; case 6: r = c->sf != c->of; break; default: r = c->zf || c->sf != c->of; }
	return (n & 1) ? !r : r;
}
static uint32_t getfl(X86 *c) { return (uint32_t)(c->cf | 2 | c->pf << 2 | c->zf << 6 | c->sf << 7 | 0x200 | c->df << 10 | c->of << 11); }
static void setfl(X86 *c, uint32_t f, int low) { c->cf = f & 1; c->pf = (f >> 2) & 1; c->zf = (f >> 6) & 1; c->sf = (f >> 7) & 1; if (!low) { c->df = (f >> 10) & 1; c->of = (f >> 11) & 1; } }
/* ---- x87 (double) ---- */
#define ST(i) c->st[(c->top + (i)) & 7]
static void fpush(X86 *c, double v) { c->top = (c->top - 1) & 7; ST(0) = v; }
static double fpop(X86 *c) { double v = ST(0); c->top = (c->top + 1) & 7; return v; }
static double farith(int op, double a, double b) { switch (op) { case 0: return a + b; case 1: return a * b; case 4: return a - b; case 5: return b - a; case 6: return a / b; default: return b / a; } }
static void fcom(X86 *c, double a, double b) { c->fsw &= ~0x4500; if (a != a || b != b) c->fsw |= 0x4500; else if (a < b) c->fsw |= 0x100; else if (a == b) c->fsw |= 0x4000; }
static double fround(X86 *c, double v) { switch ((c->fcw >> 10) & 3) { case 0: return nearbyint(v); case 1: return floor(v); case 2: return ceil(v); default: return trunc(v); } }
static void x87(X86 *c, int op) {
	MR m = mrm(c); int g = m.reg; double v;
	if (m.mod != 3) {
		uint32_t a = m.ea; if (!xok(c, a)) return;
		switch (op) {
		case 0xd8: case 0xda: case 0xdc: case 0xde:
			v = op == 0xd8 ? (double)*(float *)(xm + a) : op == 0xda ? (double)*(int32_t *)(xm + a) : op == 0xdc ? *(double *)(xm + a) : (double)*(int16_t *)(xm + a);
			if (g == 2) fcom(c, ST(0), v); else if (g == 3) { fcom(c, ST(0), v); fpop(c); } else ST(0) = farith(g, ST(0), v);
			return;
		case 0xd9:
			if (g == 0) fpush(c, (double)*(float *)(xm + a)); else if (g == 2) *(float *)(xm + a) = (float)ST(0); else if (g == 3) *(float *)(xm + a) = (float)fpop(c);
			else if (g == 5) c->fcw = (uint16_t)ld(c, a, 2); else if (g == 7) sto(c, a, 2, c->fcw); else XERR("x87 d9 mem");
			return;
		case 0xdb:
			if (g == 0) fpush(c, (double)*(int32_t *)(xm + a)); else if (g == 2) *(int32_t *)(xm + a) = (int32_t)fround(c, ST(0)); else if (g == 3) *(int32_t *)(xm + a) = (int32_t)fround(c, fpop(c)); else XERR("x87 db mem");
			return;
		case 0xdd:
			if (g == 0) fpush(c, *(double *)(xm + a)); else if (g == 2) *(double *)(xm + a) = ST(0); else if (g == 3) *(double *)(xm + a) = fpop(c);
			else if (g == 7) sto(c, a, 2, (uint32_t)((c->fsw & ~0x3800) | (c->top << 11))); else XERR("x87 dd mem");
			return;
		default: /* df */
			if (g == 0) fpush(c, (double)*(int16_t *)(xm + a)); else if (g == 2) *(int16_t *)(xm + a) = (int16_t)fround(c, ST(0)); else if (g == 3) *(int16_t *)(xm + a) = (int16_t)fround(c, fpop(c));
			else if (g == 5) fpush(c, (double)*(int64_t *)(xm + a)); else if (g == 7) *(int64_t *)(xm + a) = (int64_t)fround(c, fpop(c)); else XERR("x87 df mem");
			return;
		}
	}
	{
		int i = m.rm, b = 0xc0 | (g << 3) | i;
		switch (op) {
		case 0xd8: if (g == 2) fcom(c, ST(0), ST(i)); else if (g == 3) { fcom(c, ST(0), ST(i)); fpop(c); } else ST(0) = farith(g, ST(0), ST(i)); return;
		case 0xd9:
			if (g == 0) { v = ST(i); fpush(c, v); } else if (g == 1) { v = ST(0); ST(0) = ST(i); ST(i) = v; }
			else switch (b) {
				case 0xd0: break; case 0xe0: ST(0) = -ST(0); break; case 0xe1: ST(0) = fabs(ST(0)); break; case 0xe4: fcom(c, ST(0), 0.0); break;
				case 0xe8: fpush(c, 1.0); break; case 0xe9: fpush(c, 3.321928094887362); break; case 0xea: fpush(c, 1.4426950408889634); break; case 0xeb: fpush(c, 3.141592653589793); break;
				case 0xec: fpush(c, 0.3010299956639812); break; case 0xed: fpush(c, 0.6931471805599453); break; case 0xee: fpush(c, 0.0); break;
				case 0xf1: v = fpop(c); ST(0) = ST(0) * (log(v) / 0.6931471805599453); break;
				case 0xfa: ST(0) = sqrt(ST(0)); break; case 0xfc: ST(0) = fround(c, ST(0)); break;
				default: XERR("x87 d9 reg");
			}
			return;
		case 0xda: if (b == 0xe9) { fcom(c, ST(0), ST(1)); fpop(c); fpop(c); } else XERR("x87 da reg"); return;
		case 0xdb: if (b == 0xe3) { c->fcw = 0x37f; c->fsw = 0; c->top = 0; } else if (b != 0xe2 && b != 0xe0 && b != 0xe1) XERR("x87 db reg"); return;
		case 0xdc: case 0xde: /* ST(i) = ST(i) op ST(0); 4 = fsubr (ST0 - STi), 5 = fsub (STi - ST0), 6 = fdivr, 7 = fdiv */
			if (op == 0xde && b == 0xd9) { fcom(c, ST(0), ST(1)); fpop(c); fpop(c); return; }
			if (g == 2 || g == 3) { XERR("x87 dc/de com"); return; }
			ST(i) = g == 0 ? ST(i) + ST(0) : g == 1 ? ST(i) * ST(0) : g == 4 ? ST(0) - ST(i) : g == 5 ? ST(i) - ST(0) : g == 6 ? ST(0) / ST(i) : ST(i) / ST(0);
			if (op == 0xde) fpop(c);
			return;
		case 0xdd: if (g == 0) return; if (g == 2) { ST(i) = ST(0); return; } if (g == 3) { ST(i) = ST(0); fpop(c); return; } if (g == 4) { fcom(c, ST(0), ST(i)); return; } if (g == 5) { fcom(c, ST(0), ST(i)); fpop(c); return; } XERR("x87 dd reg"); return;
		default: if (b == 0xe0) sr(c, XA, 2, (uint32_t)((c->fsw & ~0x3800) | (c->top << 11))); else XERR("x87 df reg"); return;
		}
	}
}
static void strop(X86 *c, int op, int s, int rep) {
	int z = (op & 1) ? s : 1, d = c->df ? -z : z, k = op & 0xfe;
	for (;;) {
		if (rep && c->r[XC] == 0) break;
		if (k == 0xa4) { sto(c, c->r[XDI], z, ld(c, c->r[XSI], z)); c->r[XSI] += d; c->r[XDI] += d; }
		else if (k == 0xaa) { sto(c, c->r[XDI], z, gr(c, XA, z)); c->r[XDI] += d; }
		else if (k == 0xac) { sr(c, XA, z, ld(c, c->r[XSI], z)); c->r[XSI] += d; }
		else if (k == 0xa6) { alu(c, 7, ld(c, c->r[XSI], z), ld(c, c->r[XDI], z), z); c->r[XSI] += d; c->r[XDI] += d; }
		else { alu(c, 7, gr(c, XA, z), ld(c, c->r[XDI], z), z); c->r[XDI] += d; }
		if (!rep || c->err) break;
		c->r[XC]--;
		if ((k == 0xa6 || k == 0xae) && ((rep == 1 && !c->zf) || (rep == 2 && c->zf))) break;
	}
}
#ifndef QREC_UNIT
static void x86_step(X86 *c) {
	int p66 = 0, rep = 0, s, k; uint8_t op; MR m; uint32_t a, b, r;
	c->ip0 = c->eip;
	for (;;) { op = f8(c); if (op == 0x66) p66 = 1; else if (op == 0xf3) rep = 1; else if (op == 0xf2) rep = 2; else if (op == 0x26 || op == 0x2e || op == 0x36 || op == 0x3e || op == 0x64 || op == 0x65 || op == 0xf0) continue; else if (op == 0x67) { XERR("a16"); return; } else break; }
	s = p66 ? 2 : 4;
	if (op < 0x40 && (op & 7) < 6) {
		k = op >> 3;
		switch (op & 7) {
		case 0: m = mrm(c); r = alu(c, k, rrm(c, &m, 1), gr(c, m.reg, 1), 1); if (k != 7) wrm(c, &m, 1, r); break;
		case 1: m = mrm(c); r = alu(c, k, rrm(c, &m, s), gr(c, m.reg, s), s); if (k != 7) wrm(c, &m, s, r); break;
		case 2: m = mrm(c); r = alu(c, k, gr(c, m.reg, 1), rrm(c, &m, 1), 1); if (k != 7) sr(c, m.reg, 1, r); break;
		case 3: m = mrm(c); r = alu(c, k, gr(c, m.reg, s), rrm(c, &m, s), s); if (k != 7) sr(c, m.reg, s, r); break;
		case 4: b = f8(c); r = alu(c, k, gr(c, XA, 1), b, 1); if (k != 7) sr(c, XA, 1, r); break;
		default: b = fimm(c, s); r = alu(c, k, gr(c, XA, s), b, s); if (k != 7) sr(c, XA, s, r); break;
		}
		return;
	}
	if (op >= 0x40 && op < 0x50) { sr(c, op & 7, s, incdec(c, gr(c, op & 7, s), op >= 0x48, s)); return; }
	if (op >= 0x50 && op < 0x58) { push(c, gr(c, op & 7, s), s); return; }
	if (op >= 0x58 && op < 0x60) { r = pop(c, s); sr(c, op & 7, s, r); return; }
	if (op >= 0x70 && op < 0x80) { int32_t d = (int8_t)f8(c); if (cc(c, op & 15)) c->eip += (uint32_t)d; return; }
	if (op >= 0x91 && op < 0x98) { a = gr(c, op & 7, s); sr(c, op & 7, s, gr(c, XA, s)); sr(c, XA, s, a); return; }
	if (op >= 0xb0 && op < 0xb8) { sr(c, op & 7, 1, f8(c)); return; }
	if (op >= 0xb8 && op < 0xc0) { sr(c, op & 7, s, fimm(c, s)); return; }
	if (op >= 0xd8 && op < 0xe0) { x87(c, op); return; }
	switch (op) {
	case 0x06: case 0x0e: case 0x16: case 0x1e: push(c, 0, s); return;
	case 0x07: case 0x17: case 0x1f: pop(c, s); return;
	case 0x0f: {
		uint8_t o2 = f8(c);
		if (o2 >= 0x80 && o2 < 0x90) { uint32_t d = f32(c); if (cc(c, o2 & 15)) c->eip += d; return; }
		if (o2 >= 0x90 && o2 < 0xa0) { m = mrm(c); wrm(c, &m, 1, (uint32_t)cc(c, o2 & 15)); return; }
		switch (o2) {
		case 0xa0: case 0xa8: push(c, 0, s); return;
		case 0xa1: case 0xa9: pop(c, s); return;
		case 0xa4: case 0xa5: case 0xac: case 0xad: {
			int n, bits = s * 8; uint32_t d, g2;
			m = mrm(c); n = ((o2 & 1) ? (int)gr(c, XC, 1) : (int)f8(c)) & 31; d = rrm(c, &m, s); g2 = gr(c, m.reg, s);
			if (!n) return;
			if (n >= bits) { XERR("shld count"); return; }
			if (o2 < 0xa8) { c->cf = (d >> (bits - n)) & 1; r = ((d << n) | (g2 >> (bits - n))) & msk(s); }
			else { c->cf = (d >> (n - 1)) & 1; r = ((d >> n) | (g2 << (bits - n))) & msk(s); }
			c->of = ((r ^ d) & sgb(s)) != 0; szp(c, r, s); wrm(c, &m, s, r); return;
		}
		case 0xaf: { int64_t t; m = mrm(c); t = (int64_t)sx(gr(c, m.reg, s), s) * (int64_t)sx(rrm(c, &m, s), s); sr(c, m.reg, s, (uint32_t)t); c->cf = c->of = t != (int64_t)sx((uint32_t)t, s); return; }
		case 0xb6: m = mrm(c); sr(c, m.reg, s, rrm(c, &m, 1)); return;
		case 0xb7: m = mrm(c); sr(c, m.reg, 4, rrm(c, &m, 2)); return;
		case 0xbe: m = mrm(c); sr(c, m.reg, s, (uint32_t)(int32_t)(int8_t)rrm(c, &m, 1)); return;
		case 0xbf: m = mrm(c); sr(c, m.reg, 4, (uint32_t)(int32_t)(int16_t)rrm(c, &m, 2)); return;
		case 0xbd: { int i; m = mrm(c); a = rrm(c, &m, s); c->zf = a == 0; if (a) { for (i = s * 8 - 1; !(a >> i & 1); i--) ; sr(c, m.reg, s, (uint32_t)i); } return; }
		case 0xb2: case 0xb4: case 0xb5: m = mrm(c); sr(c, m.reg, s, ld(c, m.ea, s)); return; /* lss / lfs / lgs: offset only */
		case 0x02: case 0x03: m = mrm(c); sr(c, m.reg, s, 0xffffffffu); c->zf = 1; return; /* lar / lsl: flat stand-in */
		default: XERR("0f op"); c->erra = o2; return;
		}
	}
	case 0x60: a = c->r[XSP]; for (k = 0; k < 8; k++) push(c, k == XSP ? a : c->r[k], 4); return;
	case 0x61: for (k = 7; k >= 0; k--) { r = pop(c, 4); if (k != XSP) c->r[k] = r; } return;
	case 0x68: push(c, fimm(c, s), s); return;
	case 0x6a: push(c, (uint32_t)(int32_t)(int8_t)f8(c), s); return;
	case 0x69: case 0x6b: { int64_t t; m = mrm(c); a = rrm(c, &m, s); b = op == 0x69 ? fimm(c, s) : (uint32_t)(int32_t)(int8_t)f8(c); t = (int64_t)sx(a, s) * (int64_t)sx(b, s); sr(c, m.reg, s, (uint32_t)t); c->cf = c->of = t != (int64_t)sx((uint32_t)t, s); return; }
	case 0x80: case 0x82: m = mrm(c); b = f8(c); r = alu(c, m.reg, rrm(c, &m, 1), b, 1); if (m.reg != 7) wrm(c, &m, 1, r); return;
	case 0x81: m = mrm(c); b = fimm(c, s); r = alu(c, m.reg, rrm(c, &m, s), b, s); if (m.reg != 7) wrm(c, &m, s, r); return;
	case 0x83: m = mrm(c); b = (uint32_t)(int32_t)(int8_t)f8(c); r = alu(c, m.reg, rrm(c, &m, s), b, s); if (m.reg != 7) wrm(c, &m, s, r); return;
	case 0x84: m = mrm(c); alu(c, 4, rrm(c, &m, 1), gr(c, m.reg, 1), 1); return;
	case 0x85: m = mrm(c); alu(c, 4, rrm(c, &m, s), gr(c, m.reg, s), s); return;
	case 0x86: m = mrm(c); a = rrm(c, &m, 1); wrm(c, &m, 1, gr(c, m.reg, 1)); sr(c, m.reg, 1, a); return;
	case 0x87: m = mrm(c); a = rrm(c, &m, s); wrm(c, &m, s, gr(c, m.reg, s)); sr(c, m.reg, s, a); return;
	case 0x88: m = mrm(c); wrm(c, &m, 1, gr(c, m.reg, 1)); return;
	case 0x89: m = mrm(c); wrm(c, &m, s, gr(c, m.reg, s)); return;
	case 0x8a: m = mrm(c); sr(c, m.reg, 1, rrm(c, &m, 1)); return;
	case 0x8b: m = mrm(c); sr(c, m.reg, s, rrm(c, &m, s)); return;
	case 0x8c: m = mrm(c); wrm(c, &m, m.mod == 3 ? s : 2, 0); return;
	case 0x8e: m = mrm(c); return;
	case 0x8d: m = mrm(c); sr(c, m.reg, s, m.ea); return;
	case 0x8f: m = mrm(c); r = pop(c, s); wrm(c, &m, s, r); return;
	case 0x90: return;
	case 0x98: if (s == 2) sr(c, XA, 2, (uint32_t)(int32_t)(int8_t)c->r[XA]); else c->r[XA] = (uint32_t)(int32_t)(int16_t)c->r[XA]; return;
	case 0x99: if (s == 2) sr(c, XD, 2, (c->r[XA] & 0x8000) ? 0xffff : 0); else c->r[XD] = (c->r[XA] & 0x80000000u) ? 0xffffffffu : 0; return;
	case 0x9b: return;
	case 0x9c: push(c, getfl(c), s); return;
	case 0x9d: setfl(c, pop(c, s), 0); return;
	case 0x9e: setfl(c, gr(c, 4, 1), 1); return;
	case 0x9f: sr(c, 4, 1, getfl(c) & 0xff); return;
	case 0xa0: sr(c, XA, 1, ld(c, f32(c), 1)); return;
	case 0xa1: sr(c, XA, s, ld(c, f32(c), s)); return;
	case 0xa2: sto(c, f32(c), 1, gr(c, XA, 1)); return;
	case 0xa3: sto(c, f32(c), s, gr(c, XA, s)); return;
	case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf: strop(c, op, s, rep); return;
	case 0xa8: alu(c, 4, gr(c, XA, 1), f8(c), 1); return;
	case 0xa9: b = fimm(c, s); alu(c, 4, gr(c, XA, s), b, s); return;
	case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3: {
		int z = (op & 1) ? s : 1, n; m = mrm(c); n = op < 0xd0 ? f8(c) : op < 0xd2 ? 1 : (int)gr(c, XC, 1);
		wrm(c, &m, z, shift(c, m.reg, rrm(c, &m, z), n, z)); return;
	}
	case 0xc2: a = f16(c); c->eip = pop(c, 4); c->r[XSP] += a; return;
	case 0xc3: c->eip = pop(c, 4); return;
	case 0xc4: case 0xc5: m = mrm(c); sr(c, m.reg, s, ld(c, m.ea, s)); return; /* les / lds: offset only */
	case 0xc6: m = mrm(c); wrm(c, &m, 1, f8(c)); return;
	case 0xc7: m = mrm(c); wrm(c, &m, s, fimm(c, s)); return;
	case 0xc8: a = f16(c); if (f8(c)) { XERR("enter level"); return; } push(c, c->r[XBP], 4); c->r[XBP] = c->r[XSP]; c->r[XSP] -= a; return;
	case 0xc9: c->r[XSP] = c->r[XBP]; c->r[XBP] = pop(c, 4); return;
	case 0xca: a = f16(c); c->eip = pop(c, 4); pop(c, 4); c->r[XSP] += a; return;
	case 0xcb: c->eip = pop(c, 4); pop(c, 4); return;
	case 0xcc: XERR("int3"); return;
	case 0xcd: k = f8(c); if (c->on_int) c->on_int(c, k); else { XERR("int"); c->erra = (uint32_t)k; } return;
	case 0xcf: c->eip = pop(c, 4); pop(c, 4); setfl(c, pop(c, 4), 0); return;
	case 0xd4: b = f8(c); if (!b) { XERR("aam 0"); return; } a = gr(c, XA, 1); sr(c, 4, 1, a / b); sr(c, XA, 1, a % b); szp(c, a % b, 1); return;
	case 0xe0: case 0xe1: case 0xe2: { int32_t d = (int8_t)f8(c); c->r[XC]--; if (c->r[XC] != 0 && (op == 0xe2 || (op == 0xe1 ? c->zf : !c->zf))) c->eip += (uint32_t)d; return; }
	case 0xe3: { int32_t d = (int8_t)f8(c); if (c->r[XC] == 0) c->eip += (uint32_t)d; return; }
	case 0xe4: k = f8(c); sr(c, XA, 1, c->on_in ? c->on_in(c, k, 1) : 0); return;
	case 0xe5: k = f8(c); sr(c, XA, s, c->on_in ? c->on_in(c, k, s) : 0); return;
	case 0xe6: case 0xe7: k = f8(c); if (c->on_out) c->on_out(c, k, op == 0xe6 ? 1 : s, gr(c, XA, op == 0xe6 ? 1 : s)); return;
	case 0xec: if (c->on_in) { sr(c, XA, 1, c->on_in(c, c->r[XD] & 0xffff, 1)); return; } c->vtog ^= 9; sr(c, XA, 1, (c->r[XD] & 0xffff) == 0x3da ? (uint32_t)c->vtog : 0); return;
	case 0xed: sr(c, XA, s, c->on_in ? c->on_in(c, c->r[XD] & 0xffff, s) : 0); return;
	case 0xee: case 0xef: if (c->on_out) c->on_out(c, c->r[XD] & 0xffff, op == 0xee ? 1 : s, gr(c, XA, op == 0xee ? 1 : s)); return;
	case 0x6e: case 0x6f: { int z = op == 0x6e ? 1 : s; for (;;) { if (rep && c->r[XC] == 0) break; if (c->on_out) c->on_out(c, c->r[XD] & 0xffff, z, ld(c, c->r[XSI], z)); c->r[XSI] += c->df ? -z : z; if (!rep) break; c->r[XC]--; } return; }
	case 0x6c: case 0x6d: { int z = op == 0x6c ? 1 : s; for (;;) { if (rep && c->r[XC] == 0) break; sto(c, c->r[XDI], z, c->on_in ? c->on_in(c, c->r[XD] & 0xffff, z) : 0); c->r[XDI] += c->df ? -z : z; if (!rep) break; c->r[XC]--; } return; }
	case 0xe8: a = f32(c); push(c, c->eip, 4); c->eip += a; c->calls[c->ncall++ & 7] = c->ip0; return;
	case 0xe9: a = f32(c); c->eip += a; return;
	case 0xeb: { int32_t d = (int8_t)f8(c); c->eip += (uint32_t)d; return; }
	case 0xf5: c->cf = !c->cf; return;
	case 0xf8: c->cf = 0; return;
	case 0xf9: c->cf = 1; return;
	case 0xfa: case 0xfb: return;
	case 0xfc: c->df = 0; return;
	case 0xfd: c->df = 1; return;
	case 0xf6: case 0xf7: {
		int z = (op & 1) ? s : 1; m = mrm(c); a = rrm(c, &m, z);
		switch (m.reg) {
		case 0: case 1: b = fimm(c, z); alu(c, 4, a, b, z); return;
		case 2: wrm(c, &m, z, ~a); return;
		case 3: r = alu(c, 5, 0, a, z); wrm(c, &m, z, r); return;
		case 4: case 5: {
			if (m.reg == 4) { uint64_t t = (uint64_t)gr(c, XA, z) * (uint64_t)(a & msk(z)); if (z == 1) { sr(c, XA, 2, (uint32_t)t); c->cf = c->of = (t >> 8) != 0; } else if (z == 2) { sr(c, XA, 2, (uint32_t)t); sr(c, XD, 2, (uint32_t)(t >> 16)); c->cf = c->of = (t >> 16) != 0; } else { c->r[XA] = (uint32_t)t; c->r[XD] = (uint32_t)(t >> 32); c->cf = c->of = (t >> 32) != 0; } }
			else { int64_t t = (int64_t)sx(gr(c, XA, z), z) * (int64_t)sx(a, z); if (z == 1) { sr(c, XA, 2, (uint32_t)t); c->cf = c->of = t != (int64_t)(int8_t)t; } else if (z == 2) { sr(c, XA, 2, (uint32_t)t); sr(c, XD, 2, (uint32_t)(t >> 16)); c->cf = c->of = t != (int64_t)(int16_t)t; } else { c->r[XA] = (uint32_t)t; c->r[XD] = (uint32_t)((uint64_t)t >> 32); c->cf = c->of = t != (int64_t)(int32_t)t; } }
			return;
		}
		case 6: {
			uint64_t n, q; a &= msk(z); if (!a) { XERR("div 0"); return; }
			n = z == 1 ? gr(c, XA, 2) : z == 2 ? ((uint64_t)gr(c, XD, 2) << 16 | gr(c, XA, 2)) : ((uint64_t)c->r[XD] << 32 | c->r[XA]);
			q = n / a; if (q > msk(z)) { XERR("div ovf"); return; }
			if (z == 1) { sr(c, XA, 1, (uint32_t)q); sr(c, 4, 1, (uint32_t)(n % a)); } else { sr(c, XA, z, (uint32_t)q); sr(c, XD, z, (uint32_t)(n % a)); }
			return;
		}
		default: {
			int64_t n, q, d = sx(a, z); if (!d) { XERR("idiv 0"); return; }
			n = z == 1 ? (int64_t)(int16_t)gr(c, XA, 2) : z == 2 ? (int64_t)(int32_t)(gr(c, XD, 2) << 16 | gr(c, XA, 2)) : (int64_t)((uint64_t)c->r[XD] << 32 | c->r[XA]);
			q = n / d; if (q != (int64_t)sx((uint32_t)q, z)) { XERR("idiv ovf"); return; }
			if (z == 1) { sr(c, XA, 1, (uint32_t)q); sr(c, 4, 1, (uint32_t)(n % d)); } else { sr(c, XA, z, (uint32_t)q); sr(c, XD, z, (uint32_t)(n % d)); }
			return;
		}
		}
	}
	case 0xfe: m = mrm(c); if (m.reg > 1) { XERR("fe op"); return; } wrm(c, &m, 1, incdec(c, rrm(c, &m, 1), m.reg, 1)); return;
	case 0xff:
		m = mrm(c);
		switch (m.reg) {
		case 0: case 1: wrm(c, &m, s, incdec(c, rrm(c, &m, s), m.reg, s)); return;
		case 2: a = rrm(c, &m, 4); push(c, c->eip, 4); c->eip = a; c->calls[c->ncall++ & 7] = c->ip0; return;
		case 4: c->eip = rrm(c, &m, 4); return;
		case 6: push(c, rrm(c, &m, s), s); return;
		default: XERR("ff far"); return;
		}
	default: XERR("op"); c->erra = op; return;
	}
}
#else
void rec_step(X86 *c);
#define x86_step rec_step
#endif
/* call a DOS function: registers as set by the caller (Watcom: eax, edx, ebx, ecx), returns 1 when it came back */
static uint32_t x_tr, x_trv[24][5]; static int x_trn; static uint32_t x_snip; static int x_sndone; static uint8_t x_snb[2][0xA0000];
static long long *x_clkp; /* hookchk ref run: clock that ticks per step, so port 0x3da clock skips land as in the pure VM */
#ifdef QREC
/* static recompile (tools/recomp.py): q.bin translated to C chunks; x_tk = clock ticked per instruction, x_evt = clock value where a chunk must hand back */
XG long long x_tkd, *x_tk = &x_tkd, x_evt = INT64_MAX, rec_nmiss, rec_nlive; /* rec_nlive = steps on a patched instruction whose bytes no translated variant covers */
#ifndef QREC_UNIT
#include <stdio.h>
#include <stdlib.h>
#ifdef QREC_SPLIT
#include "rec/qrec_tab.h"
void rec_step(X86 *c) { x86_step(c); }
#else
#include "x86k.h"
#include "qrec_gen.c"
#endif
static uint8_t rec_seen[0x70000];
static void rec_go(X86 *c) {
	uint32_t i = c->eip - 0x10000;
	if (i < REC_N && rec_tab[i]) { rec_tab[i](c); return; }
	rec_nmiss++;
	if (i < 0x70000 && !rec_seen[i]) { FILE *f = fopen(getenv("QREC_MISS") ? getenv("QREC_MISS") : "rec_miss.txt", "a"); rec_seen[i] = 1; if (f) { fprintf(f, "%x\n", c->eip); fclose(f); } }
	x86_step(c); c->n++; ++*x_tk; /* untranslated address: interpreter step, address logged as a new root */
}
static int x86_call(X86 *c, uint32_t addr, long long budget) {
	int i; uint32_t sp0 = c->r[XSP]; long long tkl = 0, *tk0 = x_tk, ev0 = x_evt;
	push(c, X_END, 4); c->eip = addr; c->err = 0;
	x_tk = x_clkp ? x_clkp : &tkl; x_evt = *x_tk + budget;
	while (c->eip != X_END && !c->err && *x_tk < x_evt) {
		if (c->eip >= 0x10000 && c->eip < 0x80000 && x_hmap[c->eip - 0x10000]) { uint32_t e0 = c->eip; for (i = 0; i < x_nhooks; i++) if (x_hooks[i].a == c->eip) { c->ip0 = c->eip; x_hooks[i].f(c); break; } if (c->eip != e0 || i == x_nhooks) continue; } /* a hook that leaves eip alone is a pass-through: the game code runs next */
		rec_go(c);
	}
	x_tk = tk0; x_evt = ev0;
	if (!c->err && c->eip != X_END) c->err = "budget";
	if (c->err) { c->r[XSP] = sp0; return 0; }
	return 1;
}
#endif
#else
static int x86_call(X86 *c, uint32_t addr, long long budget) {
	int i; uint32_t sp0 = c->r[XSP];
	push(c, X_END, 4); c->eip = addr; c->err = 0;
	while (c->eip != X_END && !c->err && budget-- > 0) {
		if (x_snip && c->eip == x_snip && !x_sndone) { memcpy(x_snb[0], xm + 0x10000, 0xA0000); x_sndone = 1; } /* DEBUG state snapshot */
		if (x_tr && c->eip == x_tr && x_trn < 24) { x_trv[x_trn][0] = *(uint32_t *)(xm + c->r[XSP]); x_trv[x_trn][1] = c->r[XA]; x_trv[x_trn][2] = c->r[XD]; x_trv[x_trn][3] = c->r[XB]; x_trv[x_trn][4] = c->r[XC]; x_trn++; } /* DEBUG call trace */
		if (c->eip >= 0x10000 && c->eip < 0x80000 && x_hmap[c->eip - 0x10000]) { uint32_t e0 = c->eip; for (i = 0; i < x_nhooks; i++) if (x_hooks[i].a == c->eip) { c->ip0 = c->eip; x_hooks[i].f(c); break; } if (c->eip != e0 || i == x_nhooks) continue; } /* a hook that leaves eip alone is a pass-through: the game code runs next */
		x86_step(c); c->n++; if (x_clkp) ++*x_clkp;
	}
	if (!c->err && c->eip != X_END) c->err = "budget";
	if (c->err) { c->r[XSP] = sp0; return 0; }
	return 1;
}
#endif
static void x86_init(X86 *c) { memset(c, 0, sizeof *c); c->fcw = 0x37f; c->r[XSP] = XM_SIZE - 0x1000; }
#endif
