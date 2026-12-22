// Prints every prop table read from BabyMaker.exe (src/proptables.c) in a stable text format,
// the same one tools/proptables_decomp.py writes from the decompile; tests/proptables.sh diffs them.
// Floats: %.9g and the float32 bits. Last block: one summary line per method in the shape of the
// table in work/notes/gameplay.md section 8.
// Usage: proptables BabyMaker.exe
#include "../src/proptables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void pf(float f)
{
	uint32_t b;
	memcpy(&b, &f, 4);
	printf(" %.9g 0x%08x", (double)f, b);
}

static const char *ename(char (*names)[32], int v)
{
	return v >= 0 && v < PT_MAX_ENUM && names[v][0] ? names[v] : "?";
}

// "FLESH_MASS" -> "FLESH", "ULTRAFIRM_JOINT" -> "ULTRAFIRM"
static void shortname(char *o, size_t n, const char *s)
{
	snprintf(o, n, "%s", s);
	char *u = strrchr(o, '_');
	if (u) *u = 0;
}

static void counts(char (*names)[32], const int *v, int n, int count_first)
{
	int seen[PT_MAX_ENUM + 1] = { 0 }, order[PT_MAX_ENUM + 1], no = 0;
	for (int i = 0; i < n; i++) {
		int k = v[i] >= 0 && v[i] < PT_MAX_ENUM ? v[i] : PT_MAX_ENUM;
		if (!seen[k]++) order[no++] = k;
	}
	if (!no) { printf(" 0"); return; }
	for (int i = 0; i < no; i++) {
		char s[32];
		shortname(s, sizeof s, order[i] < PT_MAX_ENUM ? ename(names, order[i]) : "?");
		if (count_first) printf("%s %d %s", i ? "," : "", seen[order[i]], s);
		else printf("%s %s %d", i ? "," : "", s, seen[order[i]]);
	}
}

int main(int argc, char **argv)
{
	if (argc != 2) { fprintf(stderr, "usage: %s BabyMaker.exe\n", argv[0]); return 2; }
	FILE *f = fopen(argv[1], "rb");
	if (!f) { perror(argv[1]); return 1; }
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *d = malloc(n > 0 ? (size_t)n : 1);
	if (!d || n <= 0 || fread(d, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "%s: read failed\n", argv[1]); return 1; }
	fclose(f);
	PropTables pt;
	char err[256] = "";
	if (proptables_load(d, (size_t)n, &pt, err, sizeof err)) { fprintf(stderr, "proptables: %s\n", err); free(d); return 1; }
	for (int e = 0; e < PT_MAX_ENUM; e++) if (pt.mass_name[e][0]) printf("enum MassTypes %d %s\n", e, pt.mass_name[e]);
	for (int e = 0; e < PT_MAX_ENUM; e++) if (pt.joint_name[e][0]) printf("enum PhysicsJointType %d %s\n", e, pt.joint_name[e]);
	for (int i = 0; i < pt.count; i++) {
		const PTMethod *m = &pt.method[i];
		printf("method %s parts %d passes %d joints %d rand %d\n", m->name, m->nparts, m->npasses, m->njoints, m->nrand);
		for (int p = 0; p < m->nparts; p++) {
			printf("part %d verts %d mass %d %s group %d\n", p, m->nverts[p], m->mass[p], ename(pt.mass_name, m->mass[p]), m->group[p]);
			for (int v = 0; v < m->nverts[p]; v++) {
				printf("  v %d", v);
				pf(m->verts[p][v].x); pf(m->verts[p][v].y);
				printf("\n");
			}
		}
		for (int s = 0; s < m->npasses; s++)
			for (int p = 0; p < m->nparts; p++) {
				const PTSprite *sp = &m->pass[s][p];
				printf("sprite %d %d", s, p);
				if (sp->is_null) { printf(" null\n"); continue; }
				printf(" \"%s\" rect %d %d %d %d pos", sp->tex, sp->rx, sp->ry, sp->rw, sp->rh);
				pf(sp->pos.x); pf(sp->pos.y);
				if (sp->depth_is_rand) { printf(" depth rand %d", sp->rand_order); pf(sp->rand_a); pf(sp->rand_b); }
				else { printf(" depth"); pf(sp->depth); }
				if (sp->origin_set) { printf(" origin"); pf(sp->origin.x); pf(sp->origin.y); }
				else printf(" origin -");
				printf("\n");
			}
		for (int r = 0; r < m->nrand; r++) printf("rand %d sprite %d %d\n", r, m->rand_at[r][0], m->rand_at[r][1]);
		for (int j = 0; j < m->njoints; j++) {
			printf("joint %d conn %d %d type %d %s pos", j, m->conn[2 * j], m->conn[2 * j + 1], m->jointtype[j], ename(pt.joint_name, m->jointtype[j]));
			pf(m->jointpos[j].x); pf(m->jointpos[j].y);
			printf("\n");
		}
	}
	// Summary, gameplay.md section 8 shape: parts | verts | sprites upper/glow/null | masses | joints | groups
	for (int i = 0; i < pt.count; i++) {
		const PTMethod *m = &pt.method[i];
		int verts = 0, upper = 0, glow = 0, nul = 0, other = 0;
		for (int p = 0; p < m->nparts; p++) verts += m->nverts[p];
		for (int s = 0; s < m->npasses; s++)
			for (int p = 0; p < m->nparts; p++) {
				const PTSprite *sp = &m->pass[s][p];
				if (sp->is_null) nul++;
				else if (!strcmp(sp->tex, "images/bodypartsUpper")) upper++;
				else if (!strcmp(sp->tex, "images/bodypartsGlow")) glow++;
				else other++;
			}
		printf("summary %s | %d | %d | %d/%d/%d", m->name, m->nparts, verts, upper, glow, nul);
		if (other) printf("+%d other", other);
		printf(" |");
		counts(pt.mass_name, m->mass, m->nparts, 0);
		printf(" |");
		counts(pt.joint_name, m->jointtype, m->njoints, 1);
		printf(" |");
		// groups: distinct values ascending, runs of 3+ as a-b
		int g[64], ng = 0;
		for (int p = 0; p < m->nparts; p++) {
			int k = 0;
			while (k < ng && g[k] != m->group[p]) k++;
			if (k == ng && ng < 64) g[ng++] = m->group[p];
		}
		for (int a = 0; a < ng; a++) for (int b = a + 1; b < ng; b++) if (g[b] < g[a]) { int t = g[a]; g[a] = g[b]; g[b] = t; }
		for (int a = 0; a < ng;) {
			int b = a;
			while (b + 1 < ng && g[b + 1] == g[b] + 1) b++;
			if (b - a >= 2) printf("%s%d-%d", a ? "," : " ", g[a], g[b]);
			else for (int k = a; k <= b; k++) printf("%s%d", k ? "," : " ", g[k]);
			a = b + 1;
		}
		printf("\n");
	}
	proptables_free(&pt);
	free(d);
	return 0;
}
