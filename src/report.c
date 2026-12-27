// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "memory.h"
#include "process.h"
#include "rapp.h"
#include "report.h"
#include "resource.h"

#define REPORT_LENGTH 0x2000

ULONG _app_report_insert (
	_Inout_updates_ (REPORT_TOP_COUNT) PAPP_CONSUMER top,
	_In_ ULONG count,
	_In_ const APP_CONSUMER *consumer
)
{
	ULONG position = count;

	while (position > 0 && top[position - 1].bytes < consumer->bytes)
	{
		if (position < REPORT_TOP_COUNT)
			top[position] = top[position - 1];

		position -= 1;
	}

	if (position == REPORT_TOP_COUNT)
		return count;

	top[position] = *consumer;

	return min (count + 1, REPORT_TOP_COUNT);
}

static ULONG _app_report_gettop (
	_Out_writes_ (REPORT_TOP_COUNT) PAPP_CONSUMER top
)
{
	PSYSTEM_PROCESS_INFORMATION processes, process;
	ULONG64 resident_bytes;
	ULONG count = 0;

	processes = _app_process_query ();

	for (process = processes; process; process = _app_process_next (process))
	{
		APP_CONSUMER consumer = {0};
		ULONG length = min (process->ImageName.Length / sizeof (WCHAR), RTL_NUMBER_OF (consumer.name) - 1);

		resident_bytes = process->WorkingSetPrivateSize.QuadPart;

		// pid 0 is the idle process
		if (!process->UniqueProcessId || process->PrivatePageCount <= resident_bytes)
			continue;

		consumer.bytes = process->PrivatePageCount - resident_bytes;
		consumer.pid = HandleToUlong (process->UniqueProcessId);

		if (process->ImageName.Buffer)
			RtlCopyMemory (consumer.name, process->ImageName.Buffer, length * sizeof (WCHAR));

		count = _app_report_insert (top, count, &consumer);
	}

	if (processes)
		_r_mem_free (processes);

	return count;
}

VOID _app_report_show (
	_In_ HWND hwnd
)
{
	APP_CONSUMER top[REPORT_TOP_COUNT] = {0};
	WCHAR a[64], b[64], c[64];
	APP_MEMORY memory;
	PAPP_PAGEFILE pagefile;
	ULONG count;
	PWCHAR text;

	_app_memory_query (&memory, MEMORY_LISTS | MEMORY_PAGEFILES);

	text = _r_mem_allocate (REPORT_LENGTH * sizeof (WCHAR));

	_r_str_append (text, REPORT_LENGTH, L"Pagefiles:\r\n");

	if (!memory.pagefile_count)
		_r_str_append (text, REPORT_LENGTH, L"  (no pagefile)\r\n");

	for (ULONG i = 0; i < memory.pagefile_count; i++)
	{
		pagefile = &memory.pagefiles[i];

		_r_format_bytesize64 (a, RTL_NUMBER_OF (a), pagefile->usage.used_bytes);
		_r_format_bytesize64 (b, RTL_NUMBER_OF (b), pagefile->usage.total_bytes);
		_r_format_bytesize64 (c, RTL_NUMBER_OF (c), pagefile->peak_bytes);
		_r_str_appendformat (text, REPORT_LENGTH, L"  %s: %s in use of %s (peak %s)", pagefile->name, a, b, c);

		if (pagefile->max_bytes)
		{
			_r_format_bytesize64 (a, RTL_NUMBER_OF (a), pagefile->min_bytes);
			_r_format_bytesize64 (b, RTL_NUMBER_OF (b), pagefile->max_bytes);
			_r_str_appendformat (text, REPORT_LENGTH, L", size %s - %s", a, b);
		}

		_r_str_append (text, REPORT_LENGTH, L"\r\n");
	}

	_r_format_bytesize64 (a, RTL_NUMBER_OF (a), memory.commit.used_bytes);
	_r_format_bytesize64 (b, RTL_NUMBER_OF (b), memory.commit.total_bytes);
	_r_format_bytesize64 (c, RTL_NUMBER_OF (c), memory.commit_peak);
	_r_str_appendformat (text, REPORT_LENGTH, L"\r\nCommit charge: %s of %s (peak %s)\r\n", a, b, c);

	if (memory.is_lists_valid)
	{
		_r_format_bytesize64 (a, RTL_NUMBER_OF (a), memory.modified_pagefile_bytes);
		_r_str_appendformat (text, REPORT_LENGTH, L"Modified pages waiting to be written to the pagefile: %s\r\n", a);
	}

	// includes committed pages that were never touched, not just pagefile contents
	_r_str_append (text, REPORT_LENGTH, L"\r\nPrivate commit not in RAM (pagefile, compressed, or never touched), by process:\r\n");

	count = _app_report_gettop (top);

	for (ULONG i = 0; i < count; i++)
	{
		_r_format_bytesize64 (a, RTL_NUMBER_OF (a), top[i].bytes);
		_r_str_appendformat (text, REPORT_LENGTH, L"  %s  %s (%" TEXT (PR_ULONG) L")\r\n", a, top[i].name, top[i].pid);
	}

	_r_str_append (
		text,
		REPORT_LENGTH,
		L"\r\nThese amounts are upper bounds on what each process could have in the pagefile, "
		L"not measurements. Only the owning process can release its pagefile space by "
		L"freeing or modifying (writing to) that memory, or exiting. "
		L"\"Wipe pagefile at shutdown\" zeroes the file at every shutdown."
	);

	_r_show_message (hwnd, MB_OK | MB_ICONINFORMATION, _r_locale_getstring (IDS_PAGEFILE_REPORT), text);

	_r_mem_free (text);
}
