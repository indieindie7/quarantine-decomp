/* qdos.c: Q.EXE (Quarantine 1994 DOS) draw-order code as a Godot 4.7 C GDExtension. PILOT 11-26.
 * Source of truth = ghidra/decomp_q.c, kept line-close:
 *   city_ListBlock list build      decomp_q.c 39606-39619 (entity table 0x7ef10 -> copy records 0x8dd00, head insertion)
 *   city_ListBlockWallsObjs 0x45720 decomp_q.c 38475-38526 (push a list down the block BSP, head insertion per node)
 *   bsp_LeafSortObjects 0x464d0     decomp_q.c 39348-39405 (object list, then entity list, qsort far first)
 *   bsp_LeafSortCompare             decomp_q.c 39337-39341 (dist[b] - dist[a])
 *   qsort 0x5490d (Watcom)          decomp_q.c 49916-50170
 *   bsp_Walk 0x4668c                decomp_q.c 39408-39574 (iterative in-order walk, node + state stacks)
 * NOT from the DOS code (marked PORT): a child index < 0 stops the push-down (bsp json) (no json node has one: dead path)
 * (registers hidden in the decomp, only runs for n >= 30), z offsets (caller passes z as the port already has it).
 * Build: tools/qdos_build.bat   Class QDos (RefCounted), method order(nodes, ents, cam) -> PackedInt32Array
 *   nodes: nn * 10 ints [kind, n0c, n10, n14, n18, c1c, c20, obj_start, obj_cnt, item (node + 4 as a port index)] then objects 4 ints [id, x, y, z]
 *   ents : ne * 4 ints [id, x, y, z] in entity SLOT order (table 0x7ef10 order)
 *   cam  : [x, y, z, nn, ne, z for entity distance = cam z 0x8322c (asm 0x475ab-0x47602 -> walk param_7; record z is z - 2, so dz = camz - z + 2)]
 *   cam  : + [6] nq, [7] nw (port slot bases: kind 2 item = slot item, kind 0 item = slot nq + item, objects / entities = slot nq + nw + id)
 *   out  : port slot ids in DOS draw-list order for the block = bsp_Walk 0x4668c (decomp_q.c 39408-39574) */
#include "gdextension_interface.h"
#include <stdlib.h>
#include <string.h>

typedef struct Rec { int id, x, y, z; struct Rec *next; } Rec; /* 0x8dd00 record: +0 ptr, +4 x & 0x1ff, +6 y & 0x1ff, +8 z, +0xc next */

static const int *g_nodes; static int g_nn;
static Rec **g_leaf_ent;   /* DOS node + 8 (param_3 != 0) */

#define ND(n, f) g_nodes[(n) * 10 + (f)]
enum { F_KIND, F_0C, F_10, F_14, F_18, F_1C, F_20, F_OS, F_OC, F_ITEM };
/* Plane side = 32-bit imul with wrap, as DOS 0x46703/0x46711. Live DOS 11-26 (cam 9984,23296 head 2880, blk 99 list order w0 w5 w6 ...) confirms the wrap: node 20 normal (0x80000000, 0x80000000) gives 0, not < 0. */
#define PL(a, b, c, d) ((int)((unsigned)(a) * (unsigned)(b) + (unsigned)(c) * (unsigned)(d)))

/* city_ListBlockWallsObjs 0x45720 */
static void list_push(Rec *list, int node) {
	for (;;) {
		Rec *l14 = 0, *l2 = 0, *r;
		if (ND(node, F_KIND) == 1) break;
		if (ND(node, F_KIND) == 0) {
			while ((r = list) != 0) {
				list = r->next;
				if (PL(r->y - ND(node, F_18), ND(node, F_10), ND(node, F_0C), r->x - ND(node, F_14)) < 1) { r->next = l14; l14 = r; }
				else { r->next = l2; l2 = r; }
			}
		} else {
			while ((r = list) != 0) {
				list = r->next;
				if (r->z < ND(node, F_18)) { r->next = l2; l2 = r; }
				else { r->next = l14; l14 = r; }
			}
		}
		if (ND(node, F_1C) >= 0) list_push(l2, ND(node, F_1C));
		else if (l2) { Rec *t = l2; while (t->next) t = t->next; t->next = g_leaf_ent[node]; g_leaf_ent[node] = l2; } /* PORT: no child */
		if (ND(node, F_20) < 0) { /* PORT: no child */
			if (l14) { Rec *t = l14; while (t->next) t = t->next; t->next = g_leaf_ent[node]; g_leaf_ent[node] = l14; }
			return;
		}
		node = ND(node, F_20);
		list = l14;
	}
	g_leaf_ent[node] = list;
}

/* qsort 0x5490d, element = int index, compare = bsp_LeafSortCompare: dist[b] - dist[a] */
static const int *q_dist;
static int q_cmp(const int *a, const int *b) { return q_dist[*b] - q_dist[*a]; }
static void q_swap(int *a, int *b) { int t = *a; *a = *b; *b = t; }
static int *q_med3(int *a, int *b, int *c) { /* rt_548b5: asm read 11-26 (eax, edx, ebx = a, b, c; 4 call sites 0x54a9f-0x54add), matches */
	if (q_cmp(a, b) < 1) { if (q_cmp(a, c) >= 0) return a; if (q_cmp(b, c) < 1) return b; return c; }
	if (q_cmp(a, c) < 1) return a; if (q_cmp(b, c) > 0) return b; return c;
}
static void q_sort(int *base, int n) {
	int *stk_b[32]; int stk_n[32]; int sp = 0;
	for (;;) {
		if (n > 1) {
			if (n > 0xf) {
				int *pm = base + (n >> 1), pv, *pa, *pb, *pc, *pd, *pn, s, i, left, right;
				if (n > 0x1d) {
					int *pl = base, *pr = base + n - 1;
					if (n > 0x2a) { int d = n >> 3; pl = q_med3(pl, pl + d, pl + 2 * d); pm = q_med3(pm - d, pm, pm + d); pr = q_med3(pr - 2 * d, pr - d, pr); }
					pm = q_med3(pl, pm, pr);
				}
				pv = *pm; /* local_34 == 0: pivot value copied to local_5c */
				pa = pb = base; pc = pd = base + n - 1;
				for (;;) {
					for (; pb <= pc; pb++) { int r = q_cmp(pb, &pv); if (r > 0) break; if (r == 0) { q_swap(pa, pb); pa++; } }
					for (; pb <= pc; pc--) { int r = q_cmp(pc, &pv); if (r < 0) break; if (r == 0) { q_swap(pc, pd); pd--; } }
					if (pb > pc) break;
					q_swap(pb, pc); pb++; pc--;
				}
				pn = base + n;
				s = (int)(pb - pa); if ((int)(pa - base) < s) s = (int)(pa - base);
				for (i = 0; i < s; i++) q_swap(base + i, pb - s + i);
				s = (int)(pd - pc); if ((int)(pn - 1 - pd) <= s) s = (int)(pn - 1 - pd);
				for (i = 0; i < s; i++) q_swap(pb + i, pn - s + i);
				left = (int)(pb - pa); right = (int)(pd - pc);
				if (right < left) {
					if (left <= 1) goto pop;
					stk_b[sp] = base; stk_n[sp] = left; base = pn - right; n = right;
				} else { stk_n[sp] = right; stk_b[sp] = pn - right; n = left; }
				sp++;
				continue;
			} else {
				int gap, *end = base + n, *p, *q;
				for (gap = 3; gap > 0; gap -= 2)
					for (p = base + gap; p < end; p += gap)
						for (q = p; base < q; q -= gap) { if (q_cmp(q - gap, q) < 1) break; q_swap(q, q - gap); }
			}
		}
pop:
		if (sp == 0) return;
		sp--; base = stk_b[sp]; n = stk_n[sp];
	}
}

/* one leaf: bsp_LeafSortObjects 0x464d0; a non-leaf node only holds entities by the PORT no-child rule (never in DOS) */
static int *w_out; static int w_n; static const int *w_objs, *w_cam; static int *w_dist, *w_ids, *w_idx;
static void emit_node_list(int i) {
	Rec *r = g_leaf_ent[i]; int m = 0, j, cx = w_cam[0], cy = w_cam[1], cz = w_cam[2], base = w_cam[6] + w_cam[7];
	if (ND(i, F_KIND) == 1) {
		const int *o = w_objs + ND(i, F_OS) * 4;
		for (j = 0; j < ND(i, F_OC); j++, o += 4) { int a = cx - o[1], b = cy - o[2], c = cz - o[3]; w_dist[m] = b * b + a * a + c * c; w_ids[m] = o[0]; w_idx[m] = m; m++; }
		for (; r; r = r->next) { int a = cx - r->x, b = cy - r->y, c = w_cam[5] - r->z; w_dist[m] = b * b + a * a + c * c; w_ids[m] = r->id; w_idx[m] = m; m++; }
		q_dist = w_dist; q_sort(w_idx, m);
	} else for (; r; r = r->next) { w_ids[m] = r->id; w_idx[m] = m; m++; }
	for (j = 0; j < m; j++) w_out[w_n++] = base + w_ids[w_idx[j]];
}
/* bsp_Walk 0x4668c: local_124 = node stack, local_224 = state stack (0 = went +0x1c first, 1 = went +0x20 first, 2 = both done) */
static void bsp_walk(int root) {
	int nstk[64], sstk[64], np = 0, spn = 0, nd = root;
	if (nd < 0) return;
	for (;;) {
		while (nd >= 0) {
			int k = ND(nd, F_KIND);
			if (k == 0) {
				if (PL(w_cam[1] - ND(nd, F_18), ND(nd, F_10), ND(nd, F_0C), w_cam[0] - ND(nd, F_14)) < 0) { nstk[np++] = nd; sstk[spn++] = 0; nd = ND(nd, F_1C); }
				else { nstk[np++] = nd; sstk[spn++] = 1; nd = ND(nd, F_20); }
			} else if (k < 2) { nstk[np++] = nd; sstk[spn++] = 0; nd = -1; }
			else if (k == 2) {
				if (ND(nd, F_18) < w_cam[2]) { nstk[np++] = nd; sstk[spn++] = 0; nd = ND(nd, F_1C); }
				else { nstk[np++] = nd; sstk[spn++] = 1; nd = ND(nd, F_20); }
			} else nd = -1; /* PORT: unknown kind; DOS would spin */
		}
		if (sstk[spn - 1] != 2) {
			int k;
			nd = nstk[--np]; k = ND(nd, F_KIND);
			if (k == 0) { w_out[w_n++] = w_cam[6] + ND(nd, F_ITEM); emit_node_list(nd); }
			else if (k < 2) emit_node_list(nd);
			else if (k == 2) { w_out[w_n++] = ND(nd, F_ITEM); emit_node_list(nd); }
			if (sstk[spn - 1] == 0) nd = ND(nd, F_20); else nd = ND(nd, F_1C);
			sstk[spn - 1] = 2;
			continue;
		}
		spn--;
		if (spn == 0) return;
		nd = -1;
	}
}
/* returns malloc'd ints, count in *n_out */
static int *qdos_order(const int *nodes, const int *ents, const int *cam, int *n_out) {
	int nn = cam[3], ne = cam[4], i, cap;
	Rec *recs = (Rec *)malloc(sizeof(Rec) * (ne + 1)), *list = 0;
	int no_tot = 0;
	g_nodes = nodes; g_nn = nn; g_leaf_ent = (Rec **)calloc(nn + 1, sizeof(Rec *));
	for (i = 0; i < nn; i++) if (ND(i, F_KIND) == 1) no_tot += ND(i, F_OC);
	cap = nn * 2 + no_tot + ne + 4;
	w_out = (int *)malloc(sizeof(int) * cap); w_n = 0; w_cam = cam; w_objs = nodes + nn * 10;
	w_dist = (int *)malloc(sizeof(int) * 3 * (no_tot + ne + 1)); w_ids = w_dist + (no_tot + ne + 1); w_idx = w_ids + (no_tot + ne + 1);
	/* city_ListBlock 39606: slot order, head insertion */
	for (i = 0; i < ne; i++) { Rec *r = recs + i; r->id = ents[i * 4]; r->x = ents[i * 4 + 1]; r->y = ents[i * 4 + 2]; r->z = ents[i * 4 + 3]; r->next = list; list = r; }
	if (nn > 0 && list) list_push(list, 0);
	if (nn > 0) bsp_walk(0);
	free(recs); free(g_leaf_ent); free(w_dist);
	*n_out = w_n; return w_out;
}

/* city_Render 0x4736c cell loop (decomp 40032-40102): 49 cell offsets (table 0x7acca), cull on the cell centre by view_TransformEntity 0x370f8, then city_ListBlock 0x46a?? (cap DAT_00091410 < 600) per block.
   city = [w, h, nb, 98 cell offsets, w*h cell words, nb * (data offset, nn, nQ, nW), block data (10 ints per node + objects)]; ents = [ncells, then per cell: key, count, count * (id, x, y, z - 2)];
   cam = [camx, camy, camz, -2, 0, S 0x7eabc, C 0x7eab8]. Result: (row << 16) | slot in draw-list order. PORT: map bounds check (DOS reads past the map). */
static int *qdos_frame(const int *city, const int *ents, const int *cam, int *n_out) {
	int w = city[0], h = city[1], nb = city[2]; const int *tab = city + 3, *cells = tab + 98, *bt = cells + w * h;
	int camx = cam[0], camy = cam[1], S = cam[5], C = cam[6], e, n = 0, cap = 1024, *out = (int *)malloc(sizeof(int) * cap);
	int bx = (camx >> 9) << 9, by = (camy >> 9) << 9;
	for (e = 0; e < 49; e++) {
		int dx = tab[e * 2], dy = tab[e * 2 + 1], cx = (camx >> 9) + dx, cy = (camy >> 9) + dy, word, bi, px, py, sx, depth, ax, k, m = 0, *o, key; short vx, vy;
		const int *ep = 0; int ec = 0, c8[8];
		if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
		word = cells[cy * w + cx]; bi = (word & 0x7f) - 1;
		if (bi < 0 || bi >= nb) continue; /* DOS: block pointer table 0x7aeb8[word & 0x7f] != 0 */
		px = bx + dx * 0x200 + 0x100; py = by + dy * 0x200 + 0x100;
		vx = (short)((short)camx - (short)(((px - camx) * C + (py - camy) * S) >> 0xb) - (short)camx);
		vy = (short)((short)(((py - camy) * C - (px - camx) * S) >> 0xb) + (short)camy - (short)camy);
		sx = vx; depth = vy + 0x101;
		if (!(0 < depth)) continue;
		ax = sx < 0 ? -sx : sx; ax -= 0x100; if (ax < 0) ax = 0;
		if (!((ax << 8) / depth < 0xa0)) continue;
		if (!(n < 600)) continue; /* city_ListBlock: DAT_00091410 < 600 */
		if (bt[bi * 4 + 1] <= 0) continue;
		key = cy * w + cx;
		if (ents) { const int *q = ents + 1; for (k = 0; k < ents[0]; k++) { if (q[0] == key) { ep = q + 2; ec = q[1]; break; } q += 2 + q[1] * 4; } }
		c8[0] = (camx & 0x1ff) + dx * -0x200; c8[1] = (camy & 0x1ff) + dy * -0x200; c8[2] = cam[2]; c8[3] = bt[bi * 4 + 1]; c8[4] = ec; c8[5] = cam[2]; c8[6] = bt[bi * 4 + 2]; c8[7] = bt[bi * 4 + 3];
		o = qdos_order(city + bt[bi * 4], ep, c8, &m);
		if (n + m > cap) { cap = (n + m) * 2; out = (int *)realloc(out, sizeof(int) * cap); }
		for (k = 0; k < m; k++) out[n++] = (((dy + 3) * 7 + dx + 3) << 16) | (o[k] & 0xffff);
		free(o);
	}
	*n_out = n; return out;
}

#include "qgame.c" /* gameplay (player task, driving); ops through run() with cam[3] == -3 */

/* ---- Godot glue ---- */
typedef struct { uint8_t b[16]; } PIA;
typedef struct { uint8_t b[8]; } SN;
static GDExtensionClassLibraryPtr lib;
static GDExtensionInterfaceStringNameNewWithLatin1Chars sn_new;
static GDExtensionInterfaceClassdbConstructObject3 construct_object;
static GDExtensionInterfaceObjectSetInstance object_set_instance;
static GDExtensionInterfacePackedInt32ArrayOperatorIndex pia_index;
static GDExtensionInterfacePackedInt32ArrayOperatorIndexConst pia_index_c;
static GDExtensionPtrConstructor pia_ctor0, pia_ctor_copy;
static GDExtensionPtrDestructor pia_dtor;
static GDExtensionPtrBuiltInMethod pia_resize;
static GDExtensionTypeFromVariantConstructorFunc pia_from_var;
static GDExtensionVariantFromTypeConstructorFunc var_from_pia;
static GDExtensionInterfaceGetProcAddress gpa;
static SN sn_qdos, sn_ref;

static void run(const void *a_nodes, const void *a_ents, const void *a_cam, PIA *ret /* uninitialised */) {
	const int *cam = pia_index_c(a_cam, 0); int n = 0, *out; int64_t sz, rr = 0; GDExtensionConstTypePtr args[1];
	const int *nodes = (cam[3] > 0 || cam[3] == -2) ? pia_index_c(a_nodes, 0) : 0; const int *ents = (cam[4] > 0 || cam[3] == -2) ? pia_index_c(a_ents, 0) : 0;
	pia_ctor0(ret, 0);
	if (cam[3] == -3) out = qg_op(ents, cam[4], cam, &n); /* game op: data in the 2nd array, cam[4] = its count */
	else if (cam[3] == -2) out = qdos_frame(nodes, ents, cam, &n);
	else { if (cam[3] <= 0) return; out = qdos_order(nodes, ents, cam, &n); }
	sz = n; args[0] = &sz; pia_resize(ret, args, &rr, 1);
	if (n > 0) memcpy(pia_index(ret, 0), out, sizeof(int) * n);
	free(out);
}
static void m_call(void *ud, GDExtensionClassInstancePtr inst, const GDExtensionConstVariantPtr *args, GDExtensionInt argc, GDExtensionVariantPtr r_ret, GDExtensionCallError *err) {
	PIA a, b, c, r; (void)ud; (void)inst;
	if (argc != 3) { err->error = argc < 3 ? GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS : GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS; err->expected = 3; return; }
	pia_from_var(&a, (GDExtensionVariantPtr)args[0]); pia_from_var(&b, (GDExtensionVariantPtr)args[1]); pia_from_var(&c, (GDExtensionVariantPtr)args[2]);
	run(&a, &b, &c, &r);
	var_from_pia(r_ret, &r);
	pia_dtor(&a); pia_dtor(&b); pia_dtor(&c); pia_dtor(&r);
	err->error = GDEXTENSION_CALL_OK;
}
static void m_ptrcall(void *ud, GDExtensionClassInstancePtr inst, const GDExtensionConstTypePtr *args, GDExtensionTypePtr r_ret) {
	PIA r; GDExtensionConstTypePtr ca[1]; (void)ud; (void)inst;
	run(args[0], args[1], args[2], &r);
	pia_dtor(r_ret); ca[0] = &r; pia_ctor_copy(r_ret, ca); pia_dtor(&r);
}
static GDExtensionObjectPtr c_create(void *ud, GDExtensionBool notify) {
	GDExtensionObjectPtr o = construct_object(&sn_ref); (void)ud; (void)notify;
	object_set_instance(o, &sn_qdos, (GDExtensionClassInstancePtr)&lib);
	return o;
}
static void c_free(void *ud, GDExtensionClassInstancePtr inst) { (void)ud; (void)inst; }

static void lvl_init(void *ud, GDExtensionInitializationLevel lvl) {
	GDExtensionClassCreationInfo6 ci; GDExtensionClassMethodInfo mi; GDExtensionPropertyInfo ai[3], ri; GDExtensionClassMethodArgumentMetadata am[3];
	SN sn_order, sn_resize, sn_a[3], sn_none; uint8_t empty_str[8]; int i; const char *an[3] = { "nodes", "ents", "cam" };
	(void)ud;
	if (lvl != GDEXTENSION_INITIALIZATION_SCENE) return;
	sn_new = (GDExtensionInterfaceStringNameNewWithLatin1Chars)gpa("string_name_new_with_latin1_chars");
	construct_object = (GDExtensionInterfaceClassdbConstructObject3)gpa("classdb_construct_object3");
	object_set_instance = (GDExtensionInterfaceObjectSetInstance)gpa("object_set_instance");
	pia_index = (GDExtensionInterfacePackedInt32ArrayOperatorIndex)gpa("packed_int32_array_operator_index");
	pia_index_c = (GDExtensionInterfacePackedInt32ArrayOperatorIndexConst)gpa("packed_int32_array_operator_index_const");
	pia_ctor0 = ((GDExtensionInterfaceVariantGetPtrConstructor)gpa("variant_get_ptr_constructor"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY, 0);
	pia_ctor_copy = ((GDExtensionInterfaceVariantGetPtrConstructor)gpa("variant_get_ptr_constructor"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY, 1);
	pia_dtor = ((GDExtensionInterfaceVariantGetPtrDestructor)gpa("variant_get_ptr_destructor"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY);
	pia_from_var = ((GDExtensionInterfaceGetVariantToTypeConstructor)gpa("get_variant_to_type_constructor"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY);
	var_from_pia = ((GDExtensionInterfaceGetVariantFromTypeConstructor)gpa("get_variant_from_type_constructor"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY);
	sn_new(&sn_qdos, "QDos", 1); sn_new(&sn_ref, "RefCounted", 1); sn_new(&sn_order, "order", 1); sn_new(&sn_resize, "resize", 1); sn_new(&sn_none, "", 1);
	pia_resize = ((GDExtensionInterfaceVariantGetPtrBuiltinMethod)gpa("variant_get_ptr_builtin_method"))(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY, &sn_resize, 848867239);
	((GDExtensionInterfaceStringNewWithLatin1Chars)gpa("string_new_with_latin1_chars"))(empty_str, "");
	memset(&ci, 0, sizeof ci); ci.is_exposed = 1; ci.create_instance_func = c_create; ci.free_instance_func = c_free;
	((GDExtensionInterfaceClassdbRegisterExtensionClass6)gpa("classdb_register_extension_class6"))(lib, &sn_qdos, &sn_ref, &ci);
	for (i = 0; i < 3; i++) {
		sn_new(&sn_a[i], an[i], 1);
		ai[i].type = GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY; ai[i].name = &sn_a[i]; ai[i].class_name = &sn_none; ai[i].hint = 0; ai[i].hint_string = empty_str; ai[i].usage = 6;
		am[i] = GDEXTENSION_METHOD_ARGUMENT_METADATA_NONE;
	}
	ri = ai[0]; ri.name = &sn_none;
	memset(&mi, 0, sizeof mi); mi.name = &sn_order; mi.call_func = m_call; mi.ptrcall_func = m_ptrcall; mi.method_flags = GDEXTENSION_METHOD_FLAGS_DEFAULT;
	mi.has_return_value = 1; mi.return_value_info = &ri; mi.return_value_metadata = GDEXTENSION_METHOD_ARGUMENT_METADATA_NONE;
	mi.argument_count = 3; mi.arguments_info = ai; mi.arguments_metadata = am;
	((GDExtensionInterfaceClassdbRegisterExtensionClassMethod)gpa("classdb_register_extension_class_method"))(lib, &sn_qdos, &mi);
}
static void lvl_deinit(void *ud, GDExtensionInitializationLevel lvl) { (void)ud; (void)lvl; }

__declspec(dllexport) GDExtensionBool qdos_init(GDExtensionInterfaceGetProcAddress p_gpa, GDExtensionClassLibraryPtr p_lib, GDExtensionInitialization *r_init) {
	gpa = p_gpa; lib = p_lib;
	r_init->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE; r_init->userdata = 0; r_init->initialize = lvl_init; r_init->deinitialize = lvl_deinit;
	return 1;
}

#ifdef QDOS_SELFTEST
#include <stdio.h>
int main(void) { /* q_sort: sorted far first for all n, small path = shell gaps 3, 1 */
	int n, t, bad = 0; unsigned s = 1;
	for (n = 0; n <= 200; n++) for (t = 0; t < 50; t++) {
		int d[200], ix[200], i;
		for (i = 0; i < n; i++) { s = s * 1103515245u + 12345u; d[i] = (s >> 16) % (t % 3 ? 7 : 1000); ix[i] = i; }
		q_dist = d; q_sort(ix, n);
		for (i = 1; i < n; i++) if (d[ix[i - 1]] < d[ix[i]]) bad++;
		{ char seen[200] = { 0 }; for (i = 0; i < n; i++) { if (seen[ix[i]]) bad++; seen[ix[i]] = 1; } }
	}
	printf("qsort selftest bad=%d\n", bad); return bad != 0;
}
#endif
