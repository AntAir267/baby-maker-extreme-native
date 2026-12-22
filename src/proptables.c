// Prop shape tables from the player's BabyMaker.exe: see proptables.h.
// Metadata reader adapted from our other XNA port src/script.c (PE -> CLI header -> #~/#Strings/
// #US/#Blob), extended to size every table (ECMA-335 II.22) so TypeSpec, Constant and MethodSpec rows
// can be read too.
#include "proptables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- metadata

enum {
	T_MODULE = 0x00, T_TYPEREF = 0x01, T_TYPEDEF = 0x02, T_FIELDPTR = 0x03, T_FIELD = 0x04,
	T_METHODPTR = 0x05, T_METHOD = 0x06, T_PARAMPTR = 0x07, T_PARAM = 0x08, T_INTERFACEIMPL = 0x09,
	T_MEMBERREF = 0x0A, T_CONSTANT = 0x0B, T_CUSTOMATTR = 0x0C, T_FIELDMARSHAL = 0x0D,
	T_DECLSECURITY = 0x0E, T_CLASSLAYOUT = 0x0F, T_FIELDLAYOUT = 0x10, T_STANDALONESIG = 0x11,
	T_EVENTMAP = 0x12, T_EVENTPTR = 0x13, T_EVENT = 0x14, T_PROPERTYMAP = 0x15, T_PROPERTYPTR = 0x16,
	T_PROPERTY = 0x17, T_METHODSEMANTICS = 0x18, T_METHODIMPL = 0x19, T_MODULEREF = 0x1A,
	T_TYPESPEC = 0x1B, T_IMPLMAP = 0x1C, T_FIELDRVA = 0x1D, T_ENCLOG = 0x1E, T_ENCMAP = 0x1F,
	T_ASSEMBLY = 0x20, T_ASSEMBLYPROCESSOR = 0x21, T_ASSEMBLYOS = 0x22, T_ASSEMBLYREF = 0x23,
	T_ASSEMBLYREFPROCESSOR = 0x24, T_ASSEMBLYREFOS = 0x25, T_FILE = 0x26, T_EXPORTEDTYPE = 0x27,
	T_MANIFESTRESOURCE = 0x28, T_NESTEDCLASS = 0x29, T_GENERICPARAM = 0x2A, T_METHODSPEC = 0x2B,
	T_GENERICPARAMCONSTRAINT = 0x2C, T_COUNT = 0x2D
};

typedef struct {
	const uint8_t *d;
	size_t n;
	int nsec;
	struct { uint32_t va, vsize, raw, rawsize; } sec[16];
	const uint8_t *tables, *strings, *us, *blob;
	uint32_t strings_n, us_n, blob_n;
	int S, G, B;                      // heap index sizes
	uint32_t rows[64];
	const uint8_t *table_at[64];
	uint32_t row_size[64];
	// coded index sizes
	int c_typedeforref, c_hasconstant, c_memberrefparent, c_methoddeforref;
} Meta;

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static const uint8_t *rva(const Meta *m, uint32_t r, uint32_t len)
{
	for (int i = 0; i < m->nsec; i++) {
		uint32_t span = m->sec[i].vsize > m->sec[i].rawsize ? m->sec[i].vsize : m->sec[i].rawsize;
		if (r >= m->sec[i].va && r - m->sec[i].va < span) {
			uint32_t off = m->sec[i].raw + (r - m->sec[i].va);
			if ((size_t)off + len > m->n) return NULL;
			return m->d + off;
		}
	}
	return NULL;
}

static int idx_size(const Meta *m, int t) { return m->rows[t] < 65536 ? 2 : 4; }

static int coded_size(const Meta *m, const int *tabs, int ntabs, int bits)
{
	uint32_t max = 0;
	for (int i = 0; i < ntabs; i++) if (tabs[i] >= 0 && m->rows[tabs[i]] > max) max = m->rows[tabs[i]];
	return max < (1u << (16 - bits)) ? 2 : 4;
}

static uint32_t rd(const uint8_t **p, int size)
{
	uint32_t v = size == 2 ? le16(*p) : le32(*p);
	*p += size;
	return v;
}

static const char *str_at(const Meta *m, uint32_t off) { return off < m->strings_n ? (const char *)m->strings + off : ""; }

// Compressed unsigned integer (II.23.2).
static uint32_t cuint(const uint8_t **p, const uint8_t *end)
{
	const uint8_t *q = *p;
	if (q >= end) return 0;
	if (!(q[0] & 0x80)) { *p = q + 1; return q[0]; }
	if ((q[0] & 0xC0) == 0x80 && q + 1 < end) { *p = q + 2; return (uint32_t)(q[0] & 0x3F) << 8 | q[1]; }
	if (q + 3 < end) { *p = q + 4; return (uint32_t)(q[0] & 0x1F) << 24 | q[1] << 16 | q[2] << 8 | q[3]; }
	*p = end;
	return 0;
}

// Blob at offset: data pointer and length.
static const uint8_t *blob_at(const Meta *m, uint32_t off, uint32_t *len)
{
	if (off >= m->blob_n) { *len = 0; return NULL; }
	const uint8_t *p = m->blob + off, *end = m->blob + m->blob_n;
	*len = cuint(&p, end);
	if (*len > (uint32_t)(end - p)) { *len = 0; return NULL; }
	return p;
}

static int open_meta(Meta *m, const uint8_t *d, size_t n, char *err, size_t errlen)
{
	memset(m, 0, sizeof *m);
	m->d = d;
	m->n = n;
	if (n < 0x200 || d[0] != 'M' || d[1] != 'Z') { snprintf(err, errlen, "not a program file"); return -1; }
	uint32_t pe = le32(d + 0x3C);
	if ((size_t)pe + 24 > n || memcmp(d + pe, "PE\0\0", 4)) { snprintf(err, errlen, "no PE header"); return -1; }
	int nsec = le16(d + pe + 6), opt_size = le16(d + pe + 20);
	const uint8_t *opt = d + pe + 24;
	if ((size_t)(pe + 24 + opt_size) > n || le16(opt) != 0x10B || opt_size < 96 + 15 * 8) {
		snprintf(err, errlen, "not a PE32 .NET program");
		return -1;
	}
	uint32_t cli_rva = le32(opt + 96 + 14 * 8);
	const uint8_t *sh = opt + opt_size;
	m->nsec = nsec > 16 ? 16 : nsec;
	for (int i = 0; i < m->nsec; i++) {
		const uint8_t *s = sh + i * 40;
		if ((size_t)(s + 40 - d) > n) { snprintf(err, errlen, "section table truncated"); return -1; }
		m->sec[i].vsize = le32(s + 8);
		m->sec[i].va = le32(s + 12);
		m->sec[i].rawsize = le32(s + 16);
		m->sec[i].raw = le32(s + 20);
	}
	const uint8_t *cli = rva(m, cli_rva, 72);
	if (!cli) { snprintf(err, errlen, "no CLI header"); return -1; }
	uint32_t md_rva = le32(cli + 8), md_size = le32(cli + 12);
	const uint8_t *md = rva(m, md_rva, md_size);
	if (!md || md_size < 32 || le32(md) != 0x424A5342) { snprintf(err, errlen, "no metadata"); return -1; }
	uint32_t vlen = le32(md + 12);
	if (16 + vlen + 4 > md_size) { snprintf(err, errlen, "bad metadata header"); return -1; }
	const uint8_t *p = md + 16 + vlen, *mdend = md + md_size;
	int nstreams = le16(p + 2);
	p += 4;
	for (int i = 0; i < nstreams; i++) {
		if (p + 8 > mdend) { snprintf(err, errlen, "bad stream header"); return -1; }
		uint32_t off = le32(p), size = le32(p + 4);
		const char *name = (const char *)p + 8;
		size_t nl = 0, lim = (size_t)(mdend - (p + 8)) < 32 ? (size_t)(mdend - (p + 8)) : 32;
		while (nl < lim && name[nl]) nl++;
		p += 8 + ((nl + 4) & ~(size_t)3);
		if ((uint64_t)off + size > md_size) { snprintf(err, errlen, "bad stream"); return -1; }
		if (!strcmp(name, "#~")) m->tables = md + off;
		else if (!strcmp(name, "#Strings")) { m->strings = md + off; m->strings_n = size; }
		else if (!strcmp(name, "#US")) { m->us = md + off; m->us_n = size; }
		else if (!strcmp(name, "#Blob")) { m->blob = md + off; m->blob_n = size; }
	}
	if (!m->tables || !m->strings || !m->us || !m->blob) { snprintf(err, errlen, "metadata streams missing"); return -1; }
	int heaps = m->tables[6];
	m->S = heaps & 1 ? 4 : 2; m->G = heaps & 2 ? 4 : 2; m->B = heaps & 4 ? 4 : 2;
	uint64_t valid = (uint64_t)le32(m->tables + 8) | (uint64_t)le32(m->tables + 12) << 32;
	if (valid >> T_COUNT) { snprintf(err, errlen, "unknown metadata tables present"); return -1; }
	p = m->tables + 24;
	for (int t = 0; t < 64; t++) if (valid >> t & 1) { m->rows[t] = le32(p); p += 4; }
	if (heaps & 0x20) p += 4;   // extra data
	int S = m->S, G = m->G, B = m->B;
	static const int resolution[] = { T_MODULE, T_MODULEREF, T_ASSEMBLYREF, T_TYPEREF };
	static const int typedeforref[] = { T_TYPEDEF, T_TYPEREF, T_TYPESPEC };
	static const int hasconstant[] = { T_FIELD, T_PARAM, T_PROPERTY };
	static const int hascustomattr[] = { T_METHOD, T_FIELD, T_TYPEREF, T_TYPEDEF, T_PARAM, T_INTERFACEIMPL,
		T_MEMBERREF, T_MODULE, T_DECLSECURITY, T_PROPERTY, T_EVENT, T_STANDALONESIG, T_MODULEREF,
		T_TYPESPEC, T_ASSEMBLY, T_ASSEMBLYREF, T_FILE, T_EXPORTEDTYPE, T_MANIFESTRESOURCE,
		T_GENERICPARAM, T_GENERICPARAMCONSTRAINT, T_METHODSPEC };
	static const int customattrtype[] = { -1, -1, T_METHOD, T_MEMBERREF, -1 };
	static const int hasfieldmarshal[] = { T_FIELD, T_PARAM };
	static const int hasdeclsecurity[] = { T_TYPEDEF, T_METHOD, T_ASSEMBLY };
	static const int memberrefparent[] = { T_TYPEDEF, T_TYPEREF, T_MODULEREF, T_METHOD, T_TYPESPEC };
	static const int hassemantics[] = { T_EVENT, T_PROPERTY };
	static const int methoddeforref[] = { T_METHOD, T_MEMBERREF };
	static const int memberforwarded[] = { T_FIELD, T_METHOD };
	static const int implementation[] = { T_FILE, T_ASSEMBLYREF, T_EXPORTEDTYPE };
	static const int typeormethoddef[] = { T_TYPEDEF, T_METHOD };
	int c_res = coded_size(m, resolution, 4, 2);
	int c_tdor = coded_size(m, typedeforref, 3, 2);
	int c_hc = coded_size(m, hasconstant, 3, 2);
	int c_hca = coded_size(m, hascustomattr, 22, 5);
	int c_cat = coded_size(m, customattrtype, 5, 3);
	int c_hfm = coded_size(m, hasfieldmarshal, 2, 1);
	int c_hds = coded_size(m, hasdeclsecurity, 3, 2);
	int c_mrp = coded_size(m, memberrefparent, 5, 3);
	int c_hs = coded_size(m, hassemantics, 2, 1);
	int c_mdor = coded_size(m, methoddeforref, 2, 1);
	int c_mf = coded_size(m, memberforwarded, 2, 1);
	int c_impl = coded_size(m, implementation, 3, 2);
	int c_tomd = coded_size(m, typeormethoddef, 2, 1);
	m->c_typedeforref = c_tdor; m->c_hasconstant = c_hc; m->c_memberrefparent = c_mrp; m->c_methoddeforref = c_mdor;
	uint32_t size[T_COUNT] = { 0 };
	size[T_MODULE] = 2 + S + G + G + G;
	size[T_TYPEREF] = c_res + S + S;
	size[T_TYPEDEF] = 4 + S + S + c_tdor + idx_size(m, T_FIELD) + idx_size(m, T_METHOD);
	size[T_FIELDPTR] = idx_size(m, T_FIELD);
	size[T_FIELD] = 2 + S + B;
	size[T_METHODPTR] = idx_size(m, T_METHOD);
	size[T_METHOD] = 4 + 2 + 2 + S + B + idx_size(m, T_PARAM);
	size[T_PARAMPTR] = idx_size(m, T_PARAM);
	size[T_PARAM] = 2 + 2 + S;
	size[T_INTERFACEIMPL] = idx_size(m, T_TYPEDEF) + c_tdor;
	size[T_MEMBERREF] = c_mrp + S + B;
	size[T_CONSTANT] = 2 + c_hc + B;
	size[T_CUSTOMATTR] = c_hca + c_cat + B;
	size[T_FIELDMARSHAL] = c_hfm + B;
	size[T_DECLSECURITY] = 2 + c_hds + B;
	size[T_CLASSLAYOUT] = 2 + 4 + idx_size(m, T_TYPEDEF);
	size[T_FIELDLAYOUT] = 4 + idx_size(m, T_FIELD);
	size[T_STANDALONESIG] = B;
	size[T_EVENTMAP] = idx_size(m, T_TYPEDEF) + idx_size(m, T_EVENT);
	size[T_EVENTPTR] = idx_size(m, T_EVENT);
	size[T_EVENT] = 2 + S + c_tdor;
	size[T_PROPERTYMAP] = idx_size(m, T_TYPEDEF) + idx_size(m, T_PROPERTY);
	size[T_PROPERTYPTR] = idx_size(m, T_PROPERTY);
	size[T_PROPERTY] = 2 + S + B;
	size[T_METHODSEMANTICS] = 2 + idx_size(m, T_METHOD) + c_hs;
	size[T_METHODIMPL] = idx_size(m, T_TYPEDEF) + c_mdor + c_mdor;
	size[T_MODULEREF] = S;
	size[T_TYPESPEC] = B;
	size[T_IMPLMAP] = 2 + c_mf + S + idx_size(m, T_MODULEREF);
	size[T_FIELDRVA] = 4 + idx_size(m, T_FIELD);
	size[T_ENCLOG] = 8;
	size[T_ENCMAP] = 4;
	size[T_ASSEMBLY] = 4 + 8 + 4 + B + S + S;
	size[T_ASSEMBLYPROCESSOR] = 4;
	size[T_ASSEMBLYOS] = 12;
	size[T_ASSEMBLYREF] = 8 + 4 + B + S + S + B;
	size[T_ASSEMBLYREFPROCESSOR] = 4 + idx_size(m, T_ASSEMBLYREF);
	size[T_ASSEMBLYREFOS] = 12 + idx_size(m, T_ASSEMBLYREF);
	size[T_FILE] = 4 + S + B;
	size[T_EXPORTEDTYPE] = 4 + 4 + S + S + c_impl;
	size[T_MANIFESTRESOURCE] = 4 + 4 + S + c_impl;
	size[T_NESTEDCLASS] = idx_size(m, T_TYPEDEF) * 2;
	size[T_GENERICPARAM] = 2 + 2 + c_tomd + S;
	size[T_METHODSPEC] = c_mdor + B;
	size[T_GENERICPARAMCONSTRAINT] = idx_size(m, T_GENERICPARAM) + c_tdor;
	for (int t = 0; t < T_COUNT; t++) {
		m->table_at[t] = p;
		m->row_size[t] = size[t];
		p += (size_t)m->rows[t] * size[t];
	}
	if (p > d + n) { snprintf(err, errlen, "metadata tables truncated"); return -1; }
	if (m->rows[T_FIELDPTR] || m->rows[T_METHODPTR]) { snprintf(err, errlen, "uncompressed metadata (#- style) not supported"); return -1; }
	return 0;
}

static const uint8_t *row(const Meta *m, int t, uint32_t r)   // r is 1-based
{
	if (r == 0 || r > m->rows[t]) return NULL;
	return m->table_at[t] + (size_t)(r - 1) * m->row_size[t];
}

typedef struct { uint32_t flags; const char *name, *ns; uint32_t fields, methods; } TypeDefRow;

static int typedef_row(const Meta *m, uint32_t r, TypeDefRow *t)
{
	const uint8_t *p = row(m, T_TYPEDEF, r);
	if (!p) return -1;
	t->flags = le32(p); p += 4;
	t->name = str_at(m, rd(&p, m->S));
	t->ns = str_at(m, rd(&p, m->S));
	p += m->c_typedeforref;
	t->fields = rd(&p, idx_size(m, T_FIELD));
	t->methods = rd(&p, idx_size(m, T_METHOD));
	return 0;
}

// [first, last) rows of the Field or Method list owned by TypeDef r.
static void typedef_range(const Meta *m, uint32_t r, int methods, uint32_t *first, uint32_t *last)
{
	TypeDefRow t, u;
	typedef_row(m, r, &t);
	*first = methods ? t.methods : t.fields;
	if (r < m->rows[T_TYPEDEF]) { typedef_row(m, r + 1, &u); *last = methods ? u.methods : u.fields; }
	else *last = m->rows[methods ? T_METHOD : T_FIELD] + 1;
}

static uint32_t find_typedef(const Meta *m, const char *ns, const char *name)
{
	for (uint32_t r = 1; r <= m->rows[T_TYPEDEF]; r++) {
		TypeDefRow t;
		typedef_row(m, r, &t);
		if (!strcmp(t.name, name) && !strcmp(t.ns, ns)) return r;
	}
	return 0;
}

// Name of a TypeDef/TypeRef/TypeSpec (TypeSpec: the generic type of a GENERICINST, else "").
static const char *type_name(const Meta *m, int table, uint32_t r, int depth)
{
	if (table == T_TYPEDEF) { TypeDefRow t; return typedef_row(m, r, &t) ? "" : t.name; }
	if (table == T_TYPEREF) {
		const uint8_t *p = row(m, T_TYPEREF, r);
		if (!p) return "";
		static const int resolution[] = { T_MODULE, T_MODULEREF, T_ASSEMBLYREF, T_TYPEREF };
		p += coded_size(m, resolution, 4, 2);
		return str_at(m, rd(&p, m->S));
	}
	if (table == T_TYPESPEC && depth < 4) {
		const uint8_t *p = row(m, T_TYPESPEC, r);
		if (!p) return "";
		uint32_t len;
		const uint8_t *b = blob_at(m, rd(&p, m->B), &len), *end = b + len;
		if (!b || len < 3 || b[0] != 0x15 || (b[1] != 0x12 && b[1] != 0x11)) return "";
		b += 2;
		uint32_t tdor = cuint(&b, end);
		static const int tabs[] = { T_TYPEDEF, T_TYPEREF, T_TYPESPEC };
		if ((tdor & 3) == 3) return "";
		return type_name(m, tabs[tdor & 3], tdor >> 2, depth + 1);
	}
	return "";
}

static int sig_nparams(const Meta *m, uint32_t sigoff)
{
	uint32_t len;
	const uint8_t *b = blob_at(m, sigoff, &len), *end;
	if (!b || !len) return -1;
	end = b + len;
	uint8_t conv = *b++;
	if (conv & 0x10) cuint(&b, end);
	return (int)cuint(&b, end);
}

// A call target: method name, its declaring type's name, parameter count.
typedef struct { const char *name, *owner; int nparams; } Target;

static int method_target(const Meta *m, uint32_t tok, Target *t, int depth)
{
	uint32_t table = tok >> 24, r = tok & 0xFFFFFF;
	t->name = t->owner = "";
	t->nparams = -1;
	if (table == T_METHOD) {
		const uint8_t *p = row(m, T_METHOD, r);
		if (!p) return -1;
		p += 8;
		t->name = str_at(m, rd(&p, m->S));
		t->nparams = sig_nparams(m, rd(&p, m->B));
		for (uint32_t td = 1; td <= m->rows[T_TYPEDEF]; td++) {
			uint32_t a, b;
			typedef_range(m, td, 1, &a, &b);
			if (r >= a && r < b) { t->owner = type_name(m, T_TYPEDEF, td, 0); break; }
		}
		return 0;
	}
	if (table == T_MEMBERREF) {
		const uint8_t *p = row(m, T_MEMBERREF, r);
		if (!p) return -1;
		uint32_t parent = rd(&p, m->c_memberrefparent);
		static const int tabs[] = { T_TYPEDEF, T_TYPEREF, T_MODULEREF, T_METHOD, T_TYPESPEC };
		t->name = str_at(m, rd(&p, m->S));
		t->nparams = sig_nparams(m, rd(&p, m->B));
		if ((parent & 7) < 5 && (parent & 7) != 2 && (parent & 7) != 3) t->owner = type_name(m, tabs[parent & 7], parent >> 3, 0);
		return 0;
	}
	if (table == T_METHODSPEC && depth < 2) {
		const uint8_t *p = row(m, T_METHODSPEC, r);
		if (!p) return -1;
		uint32_t mdor = rd(&p, m->c_methoddeforref);
		return method_target(m, ((mdor & 1) ? (uint32_t)T_MEMBERREF : (uint32_t)T_METHOD) << 24 | mdor >> 1, t, depth + 1);
	}
	return -1;
}

static const char *token_type_name(const Meta *m, uint32_t tok)
{
	uint32_t table = tok >> 24;
	if (table != T_TYPEDEF && table != T_TYPEREF && table != T_TYPESPEC) return "";
	return type_name(m, (int)table, tok & 0xFFFFFF, 0);
}

// #US string -> UTF-8 (malloc'd).
static char *user_string(const Meta *m, uint32_t off)
{
	if (off >= m->us_n) return NULL;
	const uint8_t *p = m->us + off, *end = m->us + m->us_n;
	uint32_t len = cuint(&p, end);
	if (len > (uint32_t)(end - p)) return NULL;
	uint32_t units = len / 2;
	char *o = malloc((size_t)units * 3 + 1), *q = o;
	if (!o) return NULL;
	for (uint32_t i = 0; i < units; i++) {
		uint32_t c = le16(p + i * 2);
		if (c < 0x80) *q++ = (char)c;
		else if (c < 0x800) { *q++ = (char)(0xC0 | c >> 6); *q++ = (char)(0x80 | (c & 63)); }
		else { *q++ = (char)(0xE0 | c >> 12); *q++ = (char)(0x80 | ((c >> 6) & 63)); *q++ = (char)(0x80 | (c & 63)); }
	}
	*q = 0;
	return o;
}

static const uint8_t *method_body(const Meta *m, uint32_t mrva, uint32_t *code_size)
{
	const uint8_t *h = rva(m, mrva, 1);
	if (!h) return NULL;
	if ((h[0] & 3) == 2) {
		*code_size = h[0] >> 2;
		return rva(m, mrva + 1, *code_size);
	}
	const uint8_t *fat = rva(m, mrva, 12);
	if (!fat || (fat[0] & 3) != 3) return NULL;
	*code_size = le32(fat + 4);
	uint32_t hsize = (uint32_t)(fat[1] >> 4) * 4;
	return rva(m, mrva + hsize, *code_size);
}

// Literal fields of enum ns.name -> names[value].
static int read_enum(const Meta *m, const char *ns, const char *name, char names[PT_MAX_ENUM][32], char *err, size_t errlen)
{
	memset(names, 0, sizeof(char[PT_MAX_ENUM][32]));
	uint32_t td = find_typedef(m, ns, name), a, b, found = 0;
	if (!td) { snprintf(err, errlen, "enum %s.%s not found", ns, name); return -1; }
	typedef_range(m, td, 0, &a, &b);
	for (uint32_t c = 1; c <= m->rows[T_CONSTANT]; c++) {
		const uint8_t *p = row(m, T_CONSTANT, c);
		uint8_t type = p[0];
		p += 2;
		uint32_t parent = rd(&p, m->c_hasconstant);
		uint32_t len;
		const uint8_t *v = blob_at(m, rd(&p, m->B), &len);
		if ((parent & 3) != 0) continue;   // not a Field
		uint32_t f = parent >> 2;
		if (f < a || f >= b) continue;
		if (type != 0x08 || len != 4 || !v) { snprintf(err, errlen, "enum %s: non-int32 constant", name); return -1; }
		int32_t val = (int32_t)le32(v);
		const uint8_t *fr = row(m, T_FIELD, f) + 2;
		if (val < 0 || val >= PT_MAX_ENUM) { snprintf(err, errlen, "enum %s: value %d out of range", name, val); return -1; }
		snprintf(names[val], 32, "%s", str_at(m, rd(&fr, m->S)));
		found++;
	}
	if (!found) { snprintf(err, errlen, "enum %s: no literals", name); return -1; }
	return 0;
}

// ---------------------------------------------------------------- interpreter

enum { K_NONE, K_INT, K_F32, K_RAND, K_STR, K_NULL, K_VEC, K_RECT, K_LIST, K_SPRITE, K_ADDR, K_ARG0 };
static const char *const kind_name[] = { "uninitialised", "int", "float", "GetRand", "string", "null",
	"Vector2", "Rectangle", "List", "RenderSprite", "local address", "outfit" };

typedef struct { int k; int32_t i; float x, y; int32_t r[4]; } Val;   // K_STR: i = string index

typedef struct { Val *v; int n, cap; } List;

typedef struct {
	const Meta *m;
	const char *method;
	List *lists; int nlists, caplists;
	PTSprite *sprites; int nsprites, capsprites;
	char **strs; int nstrs, capstrs;
	int nrand;
	char *err; size_t errlen;
} Interp;

#define GROW(arr, n, cap) do { if ((n) >= (cap)) { int nc_ = (cap) ? (cap) * 2 : 16; \
	void *np_ = realloc((arr), sizeof *(arr) * (size_t)nc_); if (!np_) return -1; (arr) = np_; (cap) = nc_; } } while (0)

static int new_list(Interp *in)
{
	GROW(in->lists, in->nlists, in->caplists);
	in->lists[in->nlists] = (List){ 0 };
	return in->nlists++;
}

static int list_add(Interp *in, int li, Val v)
{
	List *l = &in->lists[li];
	GROW(l->v, l->n, l->cap);
	l->v[l->n++] = v;
	return 0;
}

static const char *opname(const uint8_t *il, uint32_t pc)
{
	static const struct { uint8_t op; const char *name; } t[] = {
		{ 0x00, "nop" }, { 0x02, "ldarg.0" }, { 0x06, "ldloc.0" }, { 0x07, "ldloc.1" }, { 0x08, "ldloc.2" },
		{ 0x09, "ldloc.3" }, { 0x0A, "stloc.0" }, { 0x0B, "stloc.1" }, { 0x0C, "stloc.2" }, { 0x0D, "stloc.3" },
		{ 0x11, "ldloc.s" }, { 0x12, "ldloca.s" }, { 0x13, "stloc.s" }, { 0x14, "ldnull" }, { 0x1F, "ldc.i4.s" },
		{ 0x20, "ldc.i4" }, { 0x22, "ldc.r4" }, { 0x23, "ldc.r8" }, { 0x25, "dup" }, { 0x26, "pop" },
		{ 0x28, "call" }, { 0x2A, "ret" }, { 0x6F, "callvirt" }, { 0x72, "ldstr" }, { 0x73, "newobj" },
		{ 0x7B, "ldfld" }, { 0x7D, "stfld" }, { 0x7E, "ldsfld" }, { 0x80, "stsfld" }, { 0x8D, "newarr" },
	};
	if (il[pc] == 0xFE) return il[pc + 1] == 0x15 ? "initobj" : "0xFE-prefixed";
	if (il[pc] >= 0x15 && il[pc] <= 0x1E) return "ldc.i4.N";
	if (il[pc] >= 0x2B && il[pc] <= 0x44) return "branch";
	for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].op == il[pc]) return t[i].name;
	return "?";
}

static int fail_at(Interp *in, uint32_t pc, const uint8_t *il, const char *why)
{
	if (il[pc] == 0xFE)
		snprintf(in->err, in->errlen, "%s IL_%04x: opcode 0xFE 0x%02X (%s): %s", in->method, pc, il[pc + 1], opname(il, pc), why);
	else
		snprintf(in->err, in->errlen, "%s IL_%04x: opcode 0x%02X (%s): %s", in->method, pc, il[pc], opname(il, pc), why);
	return -1;
}

static int is_target(const Target *t, const char *owner, const char *name, int np)
{
	return !strcmp(t->owner, owner) && !strcmp(t->name, name) && t->nparams == np;
}

// Copies the seven lists given to Initialize into out (checked for shape).
static int collect(Interp *in, const Val *a, PTMethod *out)
{
	// a[0] parts, a[1] sprites, a[2] connections, a[3] jointPos, a[4] jointTypes, a[5] masses, a[6] groups
	static const char *const argname[] = { "parts", "sprites", "connections", "jointPos", "jointTypes", "masses", "collisionGroups" };
	for (int i = 0; i < 7; i++)
		if (a[i].k != K_LIST) { snprintf(in->err, in->errlen, "%s: Initialize %s is a %s", in->method, argname[i], kind_name[a[i].k]); return -1; }
	List *parts = &in->lists[a[0].i], *passes = &in->lists[a[1].i], *conn = &in->lists[a[2].i];
	List *jpos = &in->lists[a[3].i], *jtype = &in->lists[a[4].i], *mass = &in->lists[a[5].i], *grp = &in->lists[a[6].i];
	int np = parts->n;
#define SHAPE(cond, ...) do { if (!(cond)) { int o_ = snprintf(in->err, in->errlen, "%s: ", in->method); \
	if (o_ >= 0 && (size_t)o_ < in->errlen) { snprintf(in->err + o_, in->errlen - (size_t)o_, __VA_ARGS__); } \
	return -1; } } while (0)
	SHAPE(mass->n == np, "%d masses for %d parts", mass->n, np);
	SHAPE(grp->n == np, "%d collision groups for %d parts", grp->n, np);
	SHAPE(jpos->n == jtype->n, "%d joint positions, %d joint types", jpos->n, jtype->n);
	SHAPE(conn->n == 2 * jpos->n, "%d connections for %d joints", conn->n, jpos->n);
	out->nparts = np;
	out->nverts = calloc((size_t)np + 1, sizeof *out->nverts);
	out->verts = calloc((size_t)np + 1, sizeof *out->verts);
	out->mass = calloc((size_t)np + 1, sizeof *out->mass);
	out->group = calloc((size_t)np + 1, sizeof *out->group);
	if (!out->nverts || !out->verts || !out->mass || !out->group) return -1;
	for (int p = 0; p < np; p++) {
		SHAPE(parts->v[p].k == K_LIST, "part %d is a %s", p, kind_name[parts->v[p].k]);
		List *pl = &in->lists[parts->v[p].i];
		out->nverts[p] = pl->n;
		out->verts[p] = calloc((size_t)pl->n + 1, sizeof **out->verts);
		if (!out->verts[p]) return -1;
		for (int v = 0; v < pl->n; v++) {
			SHAPE(pl->v[v].k == K_VEC, "part %d vertex %d is a %s", p, v, kind_name[pl->v[v].k]);
			out->verts[p][v] = (PTVec2){ pl->v[v].x, pl->v[v].y };
		}
		SHAPE(mass->v[p].k == K_INT, "mass %d is a %s", p, kind_name[mass->v[p].k]);
		SHAPE(grp->v[p].k == K_INT, "group %d is a %s", p, kind_name[grp->v[p].k]);
		out->mass[p] = mass->v[p].i;
		out->group[p] = grp->v[p].i;
	}
	out->npasses = passes->n;
	out->pass = calloc((size_t)passes->n + 1, sizeof *out->pass);
	if (!out->pass) return -1;
	out->nrand = in->nrand;
	out->rand_at = calloc((size_t)in->nrand + 1, sizeof *out->rand_at);
	if (!out->rand_at) return -1;
	for (int i = 0; i < in->nrand; i++) out->rand_at[i][0] = out->rand_at[i][1] = -1;
	for (int s = 0; s < passes->n; s++) {
		SHAPE(passes->v[s].k == K_LIST, "pass %d is a %s", s, kind_name[passes->v[s].k]);
		List *sl = &in->lists[passes->v[s].i];
		SHAPE(sl->n == np, "pass %d has %d sprites for %d parts", s, sl->n, np);
		out->pass[s] = calloc((size_t)np + 1, sizeof **out->pass);
		if (!out->pass[s]) return -1;
		for (int p = 0; p < np; p++) {
			Val v = sl->v[p];
			if (v.k == K_NULL) { out->pass[s][p].is_null = 1; continue; }
			SHAPE(v.k == K_SPRITE, "pass %d part %d is a %s", s, p, kind_name[v.k]);
			out->pass[s][p] = in->sprites[v.i];
			const PTSprite *sp = &in->sprites[v.i];
			if (sp->depth_is_rand) {
				SHAPE(out->rand_at[sp->rand_order][0] < 0, "sprite with GetRand %d added twice", sp->rand_order);
				out->rand_at[sp->rand_order][0] = s;
				out->rand_at[sp->rand_order][1] = p;
			}
		}
	}
	for (int i = 0; i < in->nrand; i++) SHAPE(out->rand_at[i][0] >= 0, "GetRand %d not used by a sprite in a pass", i);
	out->nconn = conn->n;
	out->njoints = jpos->n;
	out->conn = calloc((size_t)conn->n + 1, sizeof *out->conn);
	out->jointpos = calloc((size_t)jpos->n + 1, sizeof *out->jointpos);
	out->jointtype = calloc((size_t)jpos->n + 1, sizeof *out->jointtype);
	if (!out->conn || !out->jointpos || !out->jointtype) return -1;
	for (int i = 0; i < conn->n; i++) {
		SHAPE(conn->v[i].k == K_INT, "connection %d is a %s", i, kind_name[conn->v[i].k]);
		SHAPE(conn->v[i].i >= 0 && conn->v[i].i < np, "connection %d = %d: no such part", i, conn->v[i].i);
		out->conn[i] = conn->v[i].i;
	}
	for (int i = 0; i < jpos->n; i++) {
		SHAPE(jpos->v[i].k == K_VEC, "joint position %d is a %s", i, kind_name[jpos->v[i].k]);
		SHAPE(jtype->v[i].k == K_INT, "joint type %d is a %s", i, kind_name[jtype->v[i].k]);
		out->jointpos[i] = (PTVec2){ jpos->v[i].x, jpos->v[i].y };
		out->jointtype[i] = jtype->v[i].i;
	}
#undef SHAPE
	return 0;
}

static int run_method(Interp *in, const uint8_t *il, uint32_t n, PTMethod *out)
{
	Val st[32], loc[256];
	int sp = 0, initialized = 0;
	memset(loc, 0, sizeof loc);
	const Meta *m = in->m;
	for (uint32_t pc = 0; pc < n;) {
		uint32_t at = pc;
		uint8_t op = il[pc++];
#define NEED(nbytes) do { if (pc + (nbytes) > n) return fail_at(in, at, il, "operand past end of method"); } while (0)
#define PUSH(...) do { if (sp >= 32) return fail_at(in, at, il, "stack overflow"); st[sp++] = (Val){ __VA_ARGS__ }; } while (0)
#define POP(v) do { if (sp <= 0) return fail_at(in, at, il, "stack underflow"); (v) = st[--sp]; } while (0)
#define WANT(v, kind) do { if ((v).k != (kind)) { char w_[96]; snprintf(w_, sizeof w_, "expected %s, got %s", kind_name[kind], kind_name[(v).k]); return fail_at(in, at, il, w_); } } while (0)
		if (op == 0x2A) {                                               // ret
			if (sp) return fail_at(in, at, il, "stack not empty at ret");
			if (!initialized) return fail_at(in, at, il, "ret before outfit.Initialize");
			if (pc != n) return fail_at(in, at, il, "code after ret");
			return 0;
		}
		if (initialized) return fail_at(in, at, il, "instruction after outfit.Initialize");
		if (op == 0x02) { PUSH(.k = K_ARG0); continue; }                // ldarg.0
		if (op >= 0x06 && op <= 0x09) { PUSH(0); st[sp - 1] = loc[op - 0x06]; continue; }   // ldloc.0-3
		if (op >= 0x0A && op <= 0x0D) { POP(loc[op - 0x0A]); continue; }                     // stloc.0-3
		if (op == 0x11) { NEED(1); PUSH(0); st[sp - 1] = loc[il[pc++]]; continue; }         // ldloc.s
		if (op == 0x13) { NEED(1); POP(loc[il[pc]]); pc++; continue; }                       // stloc.s
		if (op == 0x12) { NEED(1); PUSH(.k = K_ADDR, .i = il[pc++]); continue; }            // ldloca.s
		if (op == 0x14) { PUSH(.k = K_NULL); continue; }                // ldnull
		if (op >= 0x15 && op <= 0x1E) { PUSH(.k = K_INT, .i = op - 0x16); continue; }       // ldc.i4.m1..8
		if (op == 0x1F) { NEED(1); PUSH(.k = K_INT, .i = (int8_t)il[pc]); pc++; continue; } // ldc.i4.s
		if (op == 0x20) { NEED(4); PUSH(.k = K_INT, .i = (int32_t)le32(il + pc)); pc += 4; continue; }
		if (op == 0x22) {                                               // ldc.r4: raw bits
			NEED(4);
			uint32_t bits = le32(il + pc);
			float f;
			memcpy(&f, &bits, 4);
			pc += 4;
			PUSH(.k = K_F32, .x = f);
			continue;
		}
		if (op == 0x72) {                                               // ldstr
			NEED(4);
			uint32_t tok = le32(il + pc);
			pc += 4;
			if (tok >> 24 != 0x70) return fail_at(in, at, il, "not a user-string token");
			char *s = user_string(m, tok & 0xFFFFFF);
			if (!s) return fail_at(in, at, il, "bad user string");
			GROW(in->strs, in->nstrs, in->capstrs);
			in->strs[in->nstrs] = s;
			PUSH(.k = K_STR, .i = in->nstrs++);
			continue;
		}
		if (op == 0xFE) {                                               // initobj
			NEED(5);
			if (il[pc] != 0x15) return fail_at(in, at, il, "unsupported");
			uint32_t tok = le32(il + pc + 1);
			pc += 5;
			Val a;
			POP(a);
			WANT(a, K_ADDR);
			if (strcmp(token_type_name(m, tok), "Vector2")) return fail_at(in, at, il, "initobj of a type other than Vector2");
			loc[a.i] = (Val){ .k = K_VEC, .x = 0.0f, .y = 0.0f };
			continue;
		}
		if (op == 0x73 || op == 0x28 || op == 0x6F) {                   // newobj, call, callvirt
			NEED(4);
			uint32_t tok = le32(il + pc);
			pc += 4;
			Target t;
			char what[160];
			if (method_target(m, tok, &t, 0)) return fail_at(in, at, il, "unresolvable method token");
			snprintf(what, sizeof what, "unsupported call to %s::%s (%d params)", t.owner, t.name, t.nparams);
			if (op == 0x73) {
				if (is_target(&t, "List`1", ".ctor", 0)) {
					int li = new_list(in);
					if (li < 0) return -1;
					PUSH(.k = K_LIST, .i = li);
				} else if (is_target(&t, "Vector2", ".ctor", 2)) {
					Val y, x;
					POP(y); POP(x);
					WANT(x, K_F32); WANT(y, K_F32);
					PUSH(.k = K_VEC, .x = x.x, .y = y.x);
				} else if (is_target(&t, "Rectangle", ".ctor", 4)) {
					Val r[4];
					for (int i = 3; i >= 0; i--) { POP(r[i]); WANT(r[i], K_INT); }
					PUSH(.k = K_RECT, .r = { r[0].i, r[1].i, r[2].i, r[3].i });
				} else return fail_at(in, at, il, what);
				continue;
			}
			if (is_target(&t, "Enumerable", "Last", 1) && op == 0x28) {
				Val l;
				POP(l);
				WANT(l, K_LIST);
				if (!in->lists[l.i].n) return fail_at(in, at, il, "Last() of an empty list");
				PUSH(0);
				st[sp - 1] = in->lists[l.i].v[in->lists[l.i].n - 1];
			} else if (is_target(&t, "List`1", "Add", 1) && op == 0x6F) {
				Val v, l;
				POP(v); POP(l);
				WANT(l, K_LIST);
				if (v.k == K_NONE || v.k == K_ADDR || v.k == K_ARG0 || v.k == K_RAND || v.k == K_STR || v.k == K_RECT)
					return fail_at(in, at, il, "Add of an unexpected value");
				if (list_add(in, l.i, v)) return -1;
			} else if (is_target(&t, "SpriteManager", "GetSprite", 4) && op == 0x28) {
				Val depth, pos, rect, page;
				POP(depth); POP(pos); POP(rect); POP(page);
				WANT(page, K_STR); WANT(rect, K_RECT); WANT(pos, K_VEC);
				if (depth.k != K_F32 && depth.k != K_RAND) WANT(depth, K_F32);
				PTSprite s = { 0 };
				if (strlen(in->strs[page.i]) >= sizeof s.tex) return fail_at(in, at, il, "page name too long");
				strcpy(s.tex, in->strs[page.i]);
				s.rx = rect.r[0]; s.ry = rect.r[1]; s.rw = rect.r[2]; s.rh = rect.r[3];
				s.pos = (PTVec2){ pos.x, pos.y };
				if (depth.k == K_RAND) { s.depth_is_rand = 1; s.rand_a = depth.x; s.rand_b = depth.y; s.rand_order = depth.i; }
				else { s.depth = depth.x; s.rand_order = -1; }
				GROW(in->sprites, in->nsprites, in->capsprites);
				in->sprites[in->nsprites] = s;
				PUSH(.k = K_SPRITE, .i = in->nsprites++);
			} else if (is_target(&t, "SceneRenderer", "GetRand", 2) && op == 0x28) {
				Val b, a;
				POP(b); POP(a);
				WANT(a, K_F32); WANT(b, K_F32);
				PUSH(.k = K_RAND, .x = a.x, .y = b.x, .i = in->nrand++);
			} else if (is_target(&t, "RenderSprite", "set_Origin", 1) && op == 0x6F) {
				Val v, s;
				POP(v); POP(s);
				WANT(s, K_SPRITE); WANT(v, K_VEC);
				in->sprites[s.i].origin_set = 1;
				in->sprites[s.i].origin = (PTVec2){ v.x, v.y };
			} else if (is_target(&t, "PhysicsOutfit", "Initialize", 7) && op == 0x6F && (tok >> 24) == T_METHOD) {
				Val a[7], self;
				for (int i = 6; i >= 0; i--) POP(a[i]);
				POP(self);
				WANT(self, K_ARG0);
				if (collect(in, a, out)) return -1;
				initialized = 1;
			} else return fail_at(in, at, il, what);
			continue;
		}
		return fail_at(in, at, il, "unsupported");
#undef NEED
#undef PUSH
#undef POP
#undef WANT
	}
	snprintf(in->err, in->errlen, "%s: no ret", in->method);
	return -1;
}

static void free_method(PTMethod *pm)
{
	for (int p = 0; p < pm->nparts && pm->verts; p++) free(pm->verts[p]);
	for (int s = 0; s < pm->npasses && pm->pass; s++) free(pm->pass[s]);
	free(pm->verts); free(pm->nverts); free(pm->pass); free(pm->mass); free(pm->group);
	free(pm->conn); free(pm->jointpos); free(pm->jointtype); free(pm->rand_at);
	memset(pm, 0, sizeof *pm);
}

static void interp_reset(Interp *in)
{
	for (int i = 0; i < in->nlists; i++) free(in->lists[i].v);
	for (int i = 0; i < in->nstrs; i++) free(in->strs[i]);
	in->nlists = in->nsprites = in->nstrs = in->nrand = 0;
}

// public static void Create*(class Scene.PhysicsOutfit)
static int is_create_method(const Meta *m, uint32_t r, const char **name, uint32_t *mrva)
{
	const uint8_t *p = row(m, T_METHOD, r);
	*mrva = le32(p);
	uint16_t flags = le16(p + 6);
	p += 8;
	*name = str_at(m, rd(&p, m->S));
	if (strncmp(*name, "Create", 6) || (flags & 0x0007) != 0x0006 || !(flags & 0x0010)) return 0;
	uint32_t len;
	const uint8_t *b = blob_at(m, rd(&p, m->B), &len), *end;
	if (!b || len < 4) return 0;
	end = b + len;
	if (b[0] != 0x00 || b[1] != 1 || b[2] != 0x01 || b[3] != 0x12) return 0;   // default conv, 1 param, void, class
	b += 4;
	uint32_t tdor = cuint(&b, end);
	static const int tabs[] = { T_TYPEDEF, T_TYPEREF, T_TYPESPEC };
	return (tdor & 3) != 3 && !strcmp(type_name(m, tabs[tdor & 3], tdor >> 2, 0), "PhysicsOutfit");
}

int proptables_load(const uint8_t *exe, size_t size, PropTables *pt, char *err, size_t errlen)
{
	Meta m;
	memset(pt, 0, sizeof *pt);
	if (errlen) err[0] = 0;
	if (open_meta(&m, exe, size, err, errlen)) return -1;
	if (read_enum(&m, "Scene", "MassTypes", pt->mass_name, err, errlen)
		|| read_enum(&m, "Scene", "PhysicsJointType", pt->joint_name, err, errlen))
		return -1;
	uint32_t td = find_typedef(&m, "Scene", "PropGenerator"), first, last;
	if (!td) { snprintf(err, errlen, "class Scene.PropGenerator not found"); return -1; }
	typedef_range(&m, td, 1, &first, &last);
	pt->method = calloc(last > first ? last - first : 1, sizeof *pt->method);
	if (!pt->method) { snprintf(err, errlen, "out of memory"); return -1; }
	Interp in = { .m = &m, .err = err, .errlen = errlen };
	int rc = 0;
	for (uint32_t r = first; r < last && !rc; r++) {
		const char *name;
		uint32_t mrva, n;
		if (!is_create_method(&m, r, &name, &mrva)) continue;
		PTMethod *pm = &pt->method[pt->count];
		if (strlen(name) >= sizeof pm->name) { snprintf(err, errlen, "%s: name too long", name); rc = -1; break; }
		strcpy(pm->name, name);
		in.method = pm->name;
		const uint8_t *il = mrva ? method_body(&m, mrva, &n) : NULL;
		if (!il) { snprintf(err, errlen, "%s: no method body", name); rc = -1; break; }
		pt->count++;
		rc = run_method(&in, il, n, pm);
		if (rc && !err[0]) snprintf(err, errlen, "%s: out of memory", name);
		interp_reset(&in);
	}
	free(in.lists); free(in.sprites); free(in.strs);
	if (!rc && !pt->count) { snprintf(err, errlen, "no Create methods in Scene.PropGenerator"); rc = -1; }
	if (rc) proptables_free(pt);
	return rc;
}

const PTMethod *proptables_find(const PropTables *pt, const char *name)
{
	for (int i = 0; i < pt->count; i++) if (!strcmp(pt->method[i].name, name)) return &pt->method[i];
	return NULL;
}

void proptables_free(PropTables *pt)
{
	for (int i = 0; i < pt->count; i++) free_method(&pt->method[i]);
	free(pt->method);
	memset(pt, 0, sizeof *pt);
}
