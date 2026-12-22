// List<T>.Sort as the old .NET Framework 2.0-4.0 runtime did it (ArraySortHelper<T>.QuickSort:
// median-of-three quicksort, no introsort/insertion-sort switch), written from the published
// algorithm. The Xbox 360's .NET Compact Framework is assumed to sort the same way [guess: CF's
// mscorlib was not checked; DESIGN.md "Sorting"]. It matters twice: equal keys come out in this
// algorithm's order (draw order of equal-depth sprites, Farseer's broad phase), and Farseer's
// broad-phase comparer is inconsistent for equal values (two "begin" stubs each sort first), which
// modern .NET's introsort rejects with an exception while this one just sorts.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace BabyMaker.Ref
{
	public static class LegacySort
	{
		public static void Sort<T>(List<T> list, IComparer<T> comparer)
		{
			comparer ??= Comparer<T>.Default;
			Span<T> keys = CollectionsMarshal.AsSpan(list);
			if (keys.Length > 1)
				QuickSort(keys, 0, keys.Length - 1, comparer);
		}

		public static void Sort<T>(List<T> list) => Sort(list, null);

		static void SwapIfGreater<T>(Span<T> keys, IComparer<T> comparer, int a, int b)
		{
			if (a != b && comparer.Compare(keys[a], keys[b]) > 0)
				(keys[a], keys[b]) = (keys[b], keys[a]);
		}

		static void QuickSort<T>(Span<T> keys, int left, int right, IComparer<T> comparer)
		{
			do
			{
				int i = left, j = right;
				int middle = i + ((j - i) >> 1);
				SwapIfGreater(keys, comparer, i, middle);
				SwapIfGreater(keys, comparer, i, j);
				SwapIfGreater(keys, comparer, middle, j);
				T x = keys[middle];
				do
				{
					while (comparer.Compare(keys[i], x) < 0) i++;
					while (comparer.Compare(x, keys[j]) < 0) j--;
					if (i > j) break;
					if (i < j) (keys[i], keys[j]) = (keys[j], keys[i]);
					i++;
					j--;
				} while (i <= j);
				if (j - left <= right - i)
				{
					if (left < j) QuickSort(keys, left, j, comparer);
					left = i;
				}
				else
				{
					if (i < right) QuickSort(keys, i, right, comparer);
					right = j;
				}
			} while (left < right);
		}
	}
}
