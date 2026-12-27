// Property tests: each one checks a rule on many random inputs instead of a few examples.
// A failure prints the seed; run "tests.exe <seed>" to repeat it.

#pragma once

#include "routine.h"

#include <stdio.h>

extern ULONG64 test_seed;
extern ULONG test_failures;

ULONG64 test_random ();

// switch to one of the languages in memreduct.lng, or to English
LPCWSTR test_language ();

// a random number from low to high, both included
FORCEINLINE ULONG64 test_range (
	_In_ ULONG64 low,
	_In_ ULONG64 high
)
{
	return low + ((high - low == MAXULONG64) ? test_random () : test_random () % (high - low + 1));
}

// mostly small numbers and edges, which is where the mistakes are
FORCEINLINE ULONG64 test_edgy ()
{
	static const ULONG64 edges[] = {0, 1, 2, 99, 100, 101, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0x7FFFFFFFFFFFFFFF, MAXULONG64};

	switch (test_random () % 3)
	{
		case 0:
			return edges[test_random () % RTL_NUMBER_OF (edges)];

		case 1:
			return test_random () % 200;
	}

	return test_random () >> (test_random () % 64);
}

#define CHECK(condition, format, ...) \
	do \
	{ \
		if (!(condition)) \
		{ \
			if (test_failures++ < 20) \
				wprintf (L"  FAILED %hs:%d %hs | " format L"\n", __FILE__, __LINE__, #condition, __VA_ARGS__); \
			return; \
		} \
	} \
	while (0)

typedef struct _TEST
{
	LPCWSTR bug; // the bug this rule would have caught, see docs/TESTING.md
	LPCWSTR rule;
	VOID (*function) ();
	ULONG runs;
} TEST, *PTEST;

extern const TEST policy_tests[], text_tests[], memory_tests[], process_tests[], clean_tests[], update_tests[], library_tests[], pagefile_tests[];
