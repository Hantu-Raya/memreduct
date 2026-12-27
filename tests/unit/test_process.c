#include "test.h"

#include "../../src/report.h"

static int __cdecl compare_bytes (
	const void *a,
	const void *b
)
{
	ULONG64 left = *(const ULONG64 *)a, right = *(const ULONG64 *)b;

	return (left < right) - (left > right);
}

// the same as sorting every process and keeping the first twelve
static VOID top_list_is_sorted ()
{
	APP_CONSUMER top[REPORT_TOP_COUNT + 1] = {0}, consumer = {0};
	ULONG64 all[60];
	ULONG count = 0, total = (ULONG)test_range (0, RTL_NUMBER_OF (all));

	top[REPORT_TOP_COUNT].bytes = 0xBEEF;

	for (ULONG i = 0; i < total; i++)
	{
		all[i] = consumer.bytes = test_random () % 50;
		count = _app_report_insert (top, count, &consumer);
	}

	qsort (all, total, sizeof (all[0]), compare_bytes);

	CHECK (count == min (total, REPORT_TOP_COUNT), L"%u of %u", count, total);
	CHECK (top[REPORT_TOP_COUNT].bytes == 0xBEEF, L"written past the end, %u", total);

	for (ULONG i = 0; i < count; i++)
		CHECK (top[i].bytes == all[i], L"place %u: %llu instead of %llu", i, top[i].bytes, all[i]);
}

const TEST process_tests[] = {
	{L"F08", L"the report lists the largest processes in order", top_list_is_sorted, 100000},
	{0},
};
