// List<T>.Sort(IComparer<T>) as the .NET Framework 2.0-4.0 runtime did it: median-of-three
// quicksort with no insertion-sort or heapsort switch. Ported from ref/shim/LegacySort.cs, which the
// FNA reference build routes every List.Sort through (DESIGN.md "Sorting").
#include <stdlib.h>
#include <string.h>
#include "fs_internal.h"

#define KEY(i) (keys + (size_t)(i) * size)

static void swap_elems(char *a, char *b, size_t size)
{
	char tmp[64];
	while (size > 0) {
		size_t n = size < sizeof tmp ? size : sizeof tmp;
		memcpy(tmp, a, n);
		memcpy(a, b, n);
		memcpy(b, tmp, n);
		a += n; b += n; size -= n;
	}
}

// LegacySort.SwapIfGreater
static void swap_if_greater(char *keys, size_t size, fs_compare_fn cmp, void *ctx, int a, int b)
{
	if (a != b && cmp(KEY(a), KEY(b), ctx) > 0)
		swap_elems(KEY(a), KEY(b), size);
}

// LegacySort.QuickSort. Span indexing in C# throws on a bad index; an inconsistent comparer
// could in theory walk i/j off the range, so that is checked and reported the same way.
static void quick_sort(char *keys, int n, size_t size, int left, int right, fs_compare_fn cmp, void *ctx, char *x)
{
	do {
		int i = left, j = right;
		int middle = i + ((j - i) >> 1);
		swap_if_greater(keys, size, cmp, ctx, i, middle);
		swap_if_greater(keys, size, cmp, ctx, i, j);
		swap_if_greater(keys, size, cmp, ctx, middle, j);
		memcpy(x, KEY(middle), size);   // T x = keys[middle] (a copy: later swaps don't move it)
		do {
			while (cmp(KEY(i), x, ctx) < 0) {
				i++;
				if (i >= n) { cs_throw("IndexOutOfRangeException: LegacySort i"); return; }
			}
			while (cmp(x, KEY(j), ctx) < 0) {
				j--;
				if (j < 0) { cs_throw("IndexOutOfRangeException: LegacySort j"); return; }
			}
			if (i > j) break;
			if (i < j) swap_elems(KEY(i), KEY(j), size);
			i++;
			j--;
		} while (i <= j);
		if (j - left <= right - i) {
			if (left < j) quick_sort(keys, n, size, left, j, cmp, ctx, x);
			left = i;
		} else {
			if (i < right) quick_sort(keys, n, size, i, right, cmp, ctx, x);
			right = j;
		}
	} while (left < right);
}

// LegacySort.Sort(List<T>, IComparer<T>)
void fs_legacy_sort(void *base, int count, size_t size, fs_compare_fn compare, void *ctx)
{
	if (count > 1) {
		char small[64];
		char *x = size <= sizeof small ? small : fs_xmalloc(size);
		quick_sort(base, count, size, 0, count - 1, compare, ctx, x);
		if (x != small) free(x);
	}
}
