// Proofs about code that reads data from outside: Windows' pagefile list, translations, the user's
// exclusion list, and the sorted list of the report. The checker also proves for every pointer and
// index in the real source that it stays inside its memory (--pointer-check, --bounds-check).

#include "routine.h"

typedef struct _UNICODE_STRING
{
	USHORT Length;
	USHORT MaximumLength;
	PWCHAR Buffer;
} UNICODE_STRING, *PUNICODE_STRING;

typedef struct _SYSTEM_PAGEFILE_INFORMATION_EX
{
	ULONG NextEntryOffset;
	ULONG TotalSize;
	ULONG TotalInUse;
	ULONG PeakUsage;
	UNICODE_STRING PageFileName;
	ULONG MinimumSize;
	ULONG MaximumSize;
} SYSTEM_PAGEFILE_INFORMATION_EX, *PSYSTEM_PAGEFILE_INFORMATION_EX;

static void _r_str_printf (LPWSTR buffer, ULONG_PTR length, LPCWSTR format, ULONG value)
{
	buffer[0] = UNICODE_NULL;
}

// Copying many bytes one by one is too much for the checker. This checks that both sides are valid.
#undef RtlCopyMemory
#define RtlCopyMemory(to, from, size) PROVE (!(size) || (__CPROVER_r_ok (from, size) && __CPROVER_w_ok (to, size)), "the copy stays inside both buffers")

// only the two functions that read the buffer; the rest of memory.c asks Windows
#include "memory_read.h"
#include "../../src/text.c"
#include "../../src/report.h"
#include "report_insert.h"

#ifndef RECORDS
#define RECORDS 3
#endif

// Any bytes at all, in a buffer of any length up to three records and eight bytes. The length is a
// multiple of 8, as Windows returns it.
void pagefile_list_is_read_safely ()
{
	APP_MEMORY memory;
	ULONG length = nondet_ulong ();
	PBYTE buffer;
	ULONG i = nondet_ulong ();

	ASSUME (length <= RECORDS * sizeof (SYSTEM_PAGEFILE_INFORMATION_EX) + 8 && length % 8 == 0);

	buffer = __CPROVER_allocate (length, 0);
	ASSUME (memory.pagefile_count == 0);

	_app_memory_readpagefiles (&memory, buffer, length, 4096);

	PROVE (memory.pagefile_count <= MEMORY_MAX_PAGEFILES, "the list has room");
	PROVE (memory.pagefile.used_bytes <= memory.pagefile.total_bytes, "used is part of the total");

	if (i < memory.pagefile_count)
		PROVE (memory.pagefiles[i].usage.used_bytes <= memory.pagefiles[i].usage.total_bytes, "for each pagefile too");
}

// Any translation of up to 6 characters, any buffer size up to 8, with two arguments.
void text_stays_in_buffer ()
{
	WCHAR text[7], buffer[8], first[3], second[3];
	LPCWSTR args[] = {first, second};
	ULONG_PTR length = nondet_ulong ();
	BOOLEAN is_ended = FALSE;

	ASSUME (length <= RTL_NUMBER_OF (buffer));
	text[6] = first[2] = second[2] = UNICODE_NULL;

	_app_text_format (buffer, length, nondet_boolean () ? text : NULL, args, 2);

	for (ULONG i = 0; i < length; i++)
		is_ended |= !buffer[i];

	PROVE (!length || is_ended, "the text ends inside the buffer");
}

// Any list in the order the function itself keeps, and any new process.
void top_list_stays_sorted ()
{
	APP_CONSUMER top[REPORT_TOP_COUNT], consumer;
	ULONG count = nondet_ulong (), result, i = nondet_ulong ();
	ULONG64 smallest;

	ASSUME (count <= REPORT_TOP_COUNT);

	for (ULONG j = 1; j < REPORT_TOP_COUNT; j++)
		ASSUME (j >= count || top[j - 1].bytes >= top[j].bytes);

	smallest = (count == REPORT_TOP_COUNT) ? top[REPORT_TOP_COUNT - 1].bytes : 0;

	result = _app_report_insert (top, count, &consumer);

	PROVE (result == (count < REPORT_TOP_COUNT ? count + 1 : REPORT_TOP_COUNT), "the count is right");
	PROVE (i >= REPORT_TOP_COUNT - 1 || i + 1 >= result || top[i].bytes >= top[i + 1].bytes, "still sorted");
	PROVE (count < REPORT_TOP_COUNT || top[REPORT_TOP_COUNT - 1].bytes >= smallest, "never replaced by a smaller one");
}
