// memory.c with a fake NtQuerySystemInformation that returns whatever the test wants

#include "test.h"

static NTSTATUS NTAPI fake_query (
	SYSTEM_INFORMATION_CLASS info_class,
	PVOID buffer,
	ULONG length,
	PULONG needed
);

#define NtQuerySystemInformation fake_query
#define _app_memory_query memory_query_under_test
#include "../../src/memory.c"
#undef NtQuerySystemInformation

#define FAKE_PAGE 4096
#define FAKE_MAX 0x20000

static BYTE fake_list[FAKE_MAX];
static ULONG fake_length;
static SYSTEM_BASIC_INFORMATION fake_basic;
static SYSTEM_PERFORMANCE_INFORMATION fake_performance;
static SYSTEM_FILECACHE_INFORMATION fake_cache;

static NTSTATUS NTAPI fake_query (
	SYSTEM_INFORMATION_CLASS info_class,
	PVOID buffer,
	ULONG length,
	PULONG needed
)
{
	switch (info_class)
	{
		case SystemBasicInformation:
			RtlCopyMemory (buffer, &fake_basic, length);
			return STATUS_SUCCESS;

		case SystemPerformanceInformation:
			RtlCopyMemory (buffer, &fake_performance, length);
			return STATUS_SUCCESS;

		case SystemFileCacheInformation:
			RtlCopyMemory (buffer, &fake_cache, length);
			return STATUS_SUCCESS;

		case SystemPageFileInformationEx:
		{
			PSYSTEM_PAGEFILE_INFORMATION_EX record;
			ULONG offset = 0;

			if (needed)
				*needed = fake_length;

			if (length < fake_length)
				return STATUS_INFO_LENGTH_MISMATCH;

			RtlCopyMemory (buffer, fake_list, fake_length);

			// names are stored as offsets in the fake; turn them into pointers as Windows does
			while (offset + sizeof (*record) <= fake_length)
			{
				record = PTR_ADD_OFFSET (buffer, offset);

				if (record->PageFileName.Buffer)
					record->PageFileName.Buffer = (PWCHAR)((PBYTE)buffer + (ULONG_PTR)record->PageFileName.Buffer);

				if (!record->NextEntryOffset || record->NextEntryOffset > fake_length)
					break;

				offset += record->NextEntryOffset;
			}

			return STATUS_SUCCESS;
		}
	}

	return STATUS_ACCESS_DENIED;
}

// any number of pagefiles with names of any length
static VOID pagefiles_are_complete ()
{
	static APP_MEMORY memory;
	PSYSTEM_PAGEFILE_INFORMATION_EX record;
	WCHAR expected[MEMORY_MAX_PAGEFILES][128] = {0};
	ULONG count = (ULONG)test_range (0, 24), offset = 0, size, length;
	ULONG64 total = 0, used = 0;
	PWCHAR name;

	RtlZeroMemory (fake_list, sizeof (fake_list));
	fake_basic.PageSize = FAKE_PAGE;

	for (ULONG i = 0; i < count; i++)
	{
		record = PTR_ADD_OFFSET (fake_list, offset);
		length = (ULONG)test_range (1, 300);
		size = (ULONG)(sizeof (*record) + (length + 4) * sizeof (WCHAR) + 7) & ~7u;

		record->TotalSize = (ULONG)test_range (1, 0xFFFFFFFF);
		record->TotalInUse = (ULONG)test_range (0, record->TotalSize);
		record->PageFileName.Buffer = (PWCHAR)(ULONG_PTR)(offset + sizeof (*record));
		record->PageFileName.Length = (USHORT)((length + 4) * sizeof (WCHAR));
		record->NextEntryOffset = (i + 1 < count) ? size : 0;

		name = PTR_ADD_OFFSET (record, sizeof (*record));
		RtlCopyMemory (name, L"\\??\\", 4 * sizeof (WCHAR));

		for (ULONG j = 0; j < length; j++)
		{
			name[4 + j] = (WCHAR)(L'a' + test_random () % 26);

			if (i < MEMORY_MAX_PAGEFILES && j < 127)
				expected[i][j] = name[4 + j];
		}

		total += (ULONG64)record->TotalSize * FAKE_PAGE;
		used += (ULONG64)record->TotalInUse * FAKE_PAGE;
		offset += size;
	}

	fake_length = max (offset, sizeof (*record));

	_app_memory_query (&memory, MEMORY_PAGEFILES);

	CHECK (memory.pagefile_count == min (count, MEMORY_MAX_PAGEFILES), L"%u of %u", memory.pagefile_count, count);
	CHECK (memory.pagefile.total_bytes == total && memory.pagefile.used_bytes == used, L"%llu of %llu", memory.pagefile.total_bytes, total);

	for (ULONG i = 0; i < memory.pagefile_count; i++)
		CHECK (wcscmp (memory.pagefiles[i].name, expected[i]) == 0, L"%s", memory.pagefiles[i].name);
}

// random bytes instead of a list: anything may come back, but nothing outside the buffer is read
static VOID pagefiles_survive_garbage ()
{
	APP_MEMORY memory = {0};
	ULONG length = (ULONG)test_range (sizeof (SYSTEM_PAGEFILE_INFORMATION_EX), 1024);
	PBYTE page = VirtualAlloc (NULL, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	PBYTE buffer = page + 0x1000 - (length & ~7u);
	PSYSTEM_PAGEFILE_INFORMATION_EX record;
	ULONG old;

	length &= ~7u;
	VirtualProtect (page + 0x1000, 0x1000, PAGE_NOACCESS, &old); // one byte too far crashes the test

	for (ULONG i = 0; i < length; i++)
		buffer[i] = (BYTE)((test_random () % 3) ? 0 : test_random ());

	for (ULONG offset = 0; offset + sizeof (*record) <= length; offset += sizeof (*record))
	{
		record = PTR_ADD_OFFSET (buffer, offset);

		if (test_random () % 2)
			record->NextEntryOffset = (ULONG)(sizeof (*record) + test_random () % 3 * 8);

		if (test_random () % 2)
			record->PageFileName.Buffer = (PWCHAR)(buffer + test_random () % (length + 64) / 2 * 2);
	}

	_app_memory_readpagefiles (&memory, buffer, length, FAKE_PAGE);

	CHECK (memory.pagefile_count <= MEMORY_MAX_PAGEFILES, L"%u", memory.pagefile_count);
	CHECK (memory.pagefile.percent >= 0.0 && memory.pagefile.percent <= 100.0, L"%f", memory.pagefile.percent);

	VirtualFree (page, 0, MEM_RELEASE);
}

static VOID check_usage (
	const APP_USAGE *usage,
	LPCWSTR name
)
{
	CHECK (usage->used_bytes <= usage->total_bytes && usage->used_bytes + usage->free_bytes == usage->total_bytes, L"%s", name);
	CHECK (usage->percent >= 0.0 && usage->percent <= 100.0, L"%s is %f", name, usage->percent); // false for NaN
}

static VOID usage_is_consistent ()
{
	static APP_MEMORY memory;

	fake_length = sizeof (SYSTEM_PAGEFILE_INFORMATION_EX);
	RtlZeroMemory (fake_list, fake_length); // no pagefile

	fake_basic.PageSize = (test_random () % 9) ? FAKE_PAGE : 0;
	fake_basic.NumberOfPhysicalPages = (ULONG)test_edgy ();
	fake_performance.AvailablePages = (ULONG)test_edgy ();
	fake_performance.CommittedPages = (ULONG)test_edgy ();
	fake_performance.CommitLimit = (ULONG)test_edgy ();
	fake_cache.CurrentSize = (SIZE_T)test_edgy ();
	fake_cache.PeakSize = (SIZE_T)test_edgy ();

	_app_memory_query (&memory, MEMORY_ALL);

	check_usage (&memory.physical, L"physical");
	check_usage (&memory.commit, L"commit");
	check_usage (&memory.cache, L"cache");
	check_usage (&memory.pagefile, L"pagefile");
}

const TEST memory_tests[] = {
	{L"F07", L"every pagefile counts, whatever their number and name length", pagefiles_are_complete, 3000},
	{L"", L"a damaged pagefile list never causes a read outside the buffer", pagefiles_survive_garbage, 20000},
	{L"F24 U262", L"used + free = total and percent is 0 to 100, also for a total of 0", usage_is_consistent, 100000},
	{0},
};
