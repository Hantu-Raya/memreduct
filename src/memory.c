// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "compat.h"
#include "memory.h"

#define MEMORY_BUFFER_MAX 0x100000UL

static VOID _app_memory_setusage (
	_Out_ PAPP_USAGE usage,
	_In_ ULONG64 used,
	_In_ ULONG64 total
)
{
	usage->total_bytes = total;
	usage->used_bytes = min (used, total);
	usage->free_bytes = total - usage->used_bytes;

	// rounding can give 100.00000000000001
	usage->percent = total ? min ((DOUBLE)usage->used_bytes * 100.0 / (DOUBLE)total, 100.0) : 0.0;
}

// Windows writes the list; the offsets and name pointers in it are checked before they are used.
static VOID _app_memory_readpagefiles (
	_Inout_ PAPP_MEMORY memory,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG length,
	_In_ ULONG64 page_size
)
{
	PSYSTEM_PAGEFILE_INFORMATION_EX record;
	PAPP_PAGEFILE pagefile;
	ULONG64 used = 0, total = 0;
	ULONG_PTR name_offset;
	ULONG name_length;
	ULONG offset = 0;
	PWCHAR name;

	while (length - offset >= sizeof (SYSTEM_PAGEFILE_INFORMATION_EX))
	{
		record = PTR_ADD_OFFSET (buffer, offset);

		// no pagefile: a single empty record
		if (!record->TotalSize)
			break;

		used += record->TotalInUse * page_size;
		total += record->TotalSize * page_size;

		if (memory->pagefile_count < MEMORY_MAX_PAGEFILES)
		{
			pagefile = &memory->pagefiles[memory->pagefile_count++];

			_app_memory_setusage (&pagefile->usage, record->TotalInUse * page_size, record->TotalSize * page_size);

			pagefile->peak_bytes = record->PeakUsage * page_size;
			pagefile->min_bytes = record->MinimumSize * page_size;
			pagefile->max_bytes = record->MaximumSize * page_size;

			name = record->PageFileName.Buffer;
			name_offset = (ULONG_PTR)name - (ULONG_PTR)buffer; // huge when the name lies before the buffer

			if (name && name_offset <= length && record->PageFileName.Length <= length - name_offset)
			{
				name_length = record->PageFileName.Length / sizeof (WCHAR);

				// "\??\C:\pagefile.sys" -> "C:\pagefile.sys"
				if (name_length >= 4 && name[0] == L'\\' && name[1] == L'?' && name[2] == L'?' && name[3] == L'\\')
				{
					name += 4;
					name_length -= 4;
				}

				name_length = min (name_length, RTL_NUMBER_OF (pagefile->name) - 1);

				RtlCopyMemory (pagefile->name, name, name_length * sizeof (WCHAR));

				pagefile->name[name_length] = UNICODE_NULL;
			}
			else
			{
				_r_str_printf (pagefile->name, RTL_NUMBER_OF (pagefile->name), L"#%" TEXT (PR_ULONG), memory->pagefile_count);
			}
		}

		// the next record must lie after this one and inside the buffer
		if (record->NextEntryOffset < sizeof (SYSTEM_PAGEFILE_INFORMATION_EX) || record->NextEntryOffset > length - offset)
			break;

		offset += record->NextEntryOffset;
	}

	_app_memory_setusage (&memory->pagefile, used, total);

	memory->is_pagefile_valid = TRUE;
}

static VOID _app_memory_querypagefiles (
	_Inout_ PAPP_MEMORY memory,
	_In_ ULONG64 page_size
)
{
	ULONG length = 0x2000;
	ULONG needed;
	PVOID buffer;
	NTSTATUS status;

	buffer = _r_mem_allocate (length);

	for (;;)
	{
		needed = 0;
		status = NtQuerySystemInformation (SystemPageFileInformationEx, buffer, length, &needed);

		if ((status != STATUS_INFO_LENGTH_MISMATCH && status != STATUS_BUFFER_TOO_SMALL) || length == MEMORY_BUFFER_MAX)
			break;

		length = min (max (needed, length * 2), MEMORY_BUFFER_MAX);
		buffer = _r_mem_reallocate (buffer, length);
	}

	if (NT_SUCCESS (status))
		_app_memory_readpagefiles (memory, buffer, length, page_size);

	_r_mem_free (buffer);
}

VOID _app_memory_query (
	_Out_ PAPP_MEMORY memory,
	_In_ ULONG flags
)
{
	SYSTEM_BASIC_INFORMATION basic = {0};
	SYSTEM_PERFORMANCE_INFORMATION performance = {0};
	APP_SYSTEM_MEMORY_LIST_INFORMATION lists = {0};
	SYSTEM_FILECACHE_INFORMATION cache = {0};
	ULONG64 page_size, total, standby_pages = 0;

	RtlZeroMemory (memory, sizeof (APP_MEMORY));

	if (!NT_SUCCESS (NtQuerySystemInformation (SystemBasicInformation, &basic, sizeof (basic), NULL)))
		return;

	page_size = basic.PageSize;

	if (NT_SUCCESS (NtQuerySystemInformation (SystemPerformanceInformation, &performance, sizeof (performance), NULL)))
	{
		total = basic.NumberOfPhysicalPages * page_size;

		_app_memory_setusage (&memory->physical, total - min (performance.AvailablePages * page_size, total), total);
		_app_memory_setusage (&memory->commit, performance.CommittedPages * page_size, performance.CommitLimit * page_size);

		memory->commit_peak = performance.PeakCommitment * page_size;
	}

	if ((flags & MEMORY_CACHE) && NT_SUCCESS (NtQuerySystemInformation (SystemFileCacheInformation, &cache, sizeof (cache), NULL)))
		_app_memory_setusage (&memory->cache, cache.CurrentSize, cache.PeakSize);

	if ((flags & MEMORY_LISTS) && NT_SUCCESS (NtQuerySystemInformation (SystemMemoryListInformation, &lists, sizeof (lists), NULL)))
	{
		for (ULONG i = 0; i < RTL_NUMBER_OF (lists.PageCountByPriority); i++)
			standby_pages += lists.PageCountByPriority[i];

		memory->standby_bytes = standby_pages * page_size;
		memory->modified_bytes = lists.ModifiedPageCount * page_size;
		memory->modified_pagefile_bytes = lists.ModifiedPageCountPageFile * page_size;
		memory->free_bytes = (lists.FreePageCount + lists.ZeroPageCount) * page_size;
		memory->is_lists_valid = TRUE;
	}

	if (flags & MEMORY_PAGEFILES)
		_app_memory_querypagefiles (memory, page_size);
}
