// clean.c with fake Windows calls: these tests never clean this PC

#include "test.h"

#include "../../src/memory.h"
#include "../../src/process.h"
#include "../../src/tray.h"

static ULONG call_count; // cleaning commands sent to Windows
static ULONG call_bits; // which areas they were for
static ULONG flush_count;
static BOOLEAN is_trimmed;
static ULONG guard_query; // the pagefile use reported when the modified list is about to be flushed
static BOOLEAN is_query_ok;
static ULONG start_query; // ... and before that
static NTSTATUS fake_status;
static FILE_FS_DEVICE_INFORMATION fake_device;
static ULONG fake_delay;
static ULONG message_count;
static ULONG balloon_count;
static WCHAR balloon_text[256];
static BOOLEAN is_balloon_ok;
static ULONG64 standby_before, standby_after;

static NTSTATUS NTAPI fake_set (SYSTEM_INFORMATION_CLASS info_class, PVOID buffer, ULONG length);
static NTSTATUS NTAPI fake_volume (HANDLE hfile, PIO_STATUS_BLOCK isb, PVOID buffer, ULONG length, FSINFOCLASS info_class);
static VOID fake_memory (PAPP_MEMORY memory, ULONG flags);
static BOOL fake_flush (HANDLE hfile);
static VOID fake_trim (LPCWSTR exclusions);
static BOOLEAN fake_notify (LPCWSTR text);
static VOID fake_message (HWND hwnd, ULONG flags, LPCWSTR title, LPCWSTR text);
static BOOLEAN fake_elevated ();

#define NtSetSystemInformation fake_set
#define NtQueryVolumeInformationFile fake_volume
#define _app_memory_query fake_memory
#define FlushFileBuffers fake_flush
#define _app_process_trim fake_trim
#define _app_tray_notify fake_notify
#define _r_show_message fake_message
#define _r_sys_iselevated fake_elevated

#define _app_clean_start clean_start_under_test
#define _app_clean_finish clean_finish_under_test
#define _app_clean_isbusy clean_isbusy_under_test
#define _app_clean_getlasttime clean_getlasttime_under_test

#include "../../src/clean.c"

static NTSTATUS NTAPI fake_set (SYSTEM_INFORMATION_CLASS info_class, PVOID buffer, ULONG length)
{
	call_count += 1;

	switch (info_class)
	{
		case SystemMemoryListInformation:
		{
			switch (*(SYSTEM_MEMORY_LIST_COMMAND *)buffer)
			{
				case MemoryEmptyWorkingSets: call_bits |= REDUCT_WORKINGSET; break;
				case MemoryFlushModifiedList: call_bits |= REDUCT_MODIFIEDLIST; break;
				case MemoryPurgeStandbyList: call_bits |= REDUCT_STANDBYLIST; break;
				case MemoryPurgeLowPriorityStandbyList: call_bits |= REDUCT_STANDBYPRIORITY0LIST; break;
			}

			break;
		}

		case SystemFileCacheInformationEx: call_bits |= REDUCT_SYSTEMFILECACHE; break;
		case SystemRegistryReconciliationInformation: call_bits |= REDUCT_REGISTRYCACHE; break;
		case SystemCombinePhysicalMemoryInformation: call_bits |= REDUCT_COMBINEMEMORYLISTS; break;
	}

	if (fake_delay)
		Sleep (fake_delay);

	return fake_status;
}

static NTSTATUS NTAPI fake_volume (HANDLE hfile, PIO_STATUS_BLOCK isb, PVOID buffer, ULONG length, FSINFOCLASS info_class)
{
	RtlCopyMemory (buffer, &fake_device, sizeof (fake_device));

	return STATUS_SUCCESS;
}

static VOID fake_memory (PAPP_MEMORY memory, ULONG flags)
{
	static BOOLEAN is_after = FALSE;

	RtlZeroMemory (memory, sizeof (*memory));

	memory->pagefile.total_bytes = 100;

	if (flags & MEMORY_PAGEFILES)
	{
		memory->pagefile.used_bytes = guard_query;
		memory->pagefile.percent = guard_query;
		memory->is_pagefile_valid = is_query_ok;

		return;
	}

	memory->pagefile.percent = start_query;
	memory->is_lists_valid = TRUE;
	memory->free_bytes = is_after ? standby_before - standby_after : 0;

	is_after = !is_after;
}

static BOOL fake_flush (HANDLE hfile)
{
	flush_count += 1;

	return TRUE;
}

static VOID fake_trim (LPCWSTR exclusions)
{
	is_trimmed = TRUE;
}

static BOOLEAN fake_notify (LPCWSTR text)
{
	balloon_count += 1;
	_r_str_copy (balloon_text, RTL_NUMBER_OF (balloon_text), text);

	return is_balloon_ok;
}

static VOID fake_message (HWND hwnd, ULONG flags, LPCWSTR title, LPCWSTR text)
{
	message_count += 1;
}

static BOOLEAN fake_elevated ()
{
	return TRUE;
}

static PAPP_CLEAN_JOB new_job (
	APP_CLEAN_SOURCE source,
	ULONG mask
)
{
	PAPP_CLEAN_JOB job = _r_mem_allocate (sizeof (APP_CLEAN_JOB));

	call_count = call_bits = flush_count = message_count = balloon_count = guard_query = 0;
	is_trimmed = FALSE;
	fake_status = STATUS_SUCCESS;
	fake_device.DeviceType = FILE_DEVICE_CD_ROM; // no volume is flushed unless a test asks for it
	standby_before = standby_after = 0;

	job->source = source;
	job->mask = mask;

	return job;
}

// exactly the chosen areas, for every mask
static VOID only_chosen_areas ()
{
	ULONG mask = (ULONG)test_range (0, REDUCT_MASK_ALL);
	PAPP_CLEAN_JOB job = new_job (CleanManual, mask);

	_app_clean_perform (job);
	_r_mem_free (job);

	CHECK (call_bits == (mask & ~REDUCT_MODIFIEDFILECACHE), L"asked for %u, cleaned %u", mask, call_bits);
}

static VOID guard_uses_fresh_reading ()
{
	PAPP_CLEAN_JOB job = new_job (CleanManual, REDUCT_WORKINGSET | REDUCT_MODIFIEDLIST);
	ULONG usage;
	BOOLEAN is_skipped;

	job->guard_percent = (ULONG)test_range (0, 100);
	start_query = (ULONG)test_range (0, 100); // must not matter
	guard_query = (ULONG)test_range (1, 100);

	is_query_ok = (test_random () % 4 != 0);

	if (!is_query_ok)
		guard_query = 0;

	is_skipped = (job->guard_percent && (!is_query_ok || guard_query >= job->guard_percent));

	_app_clean_perform (job);
	usage = job->guard_usage;
	_r_mem_free (job);

	CHECK (!(call_bits & REDUCT_MODIFIEDLIST) == is_skipped, L"pagefile %u%%, guard at %u%%", guard_query, job->guard_percent);
	CHECK (usage == (is_skipped ? guard_query : 0), L"reported %u", usage);
}

static VOID smart_clean_keeps_schedule ()
{
	APP_CLEAN_SOURCE source = (APP_CLEAN_SOURCE)test_range (CleanAuto, CleanCommandLine);
	LONG64 saved = (LONG64)test_range (1, 1000000);
	PAPP_CLEAN_JOB job = new_job (source, REDUCT_STANDBYLIST);

	_r_config_setlong64 (L"StatisticLastReduct", saved);
	_app_option_set (OptionShowResult, FALSE);
	_app_clean_finish ((LPARAM)job);

	CHECK ((_app_clean_getlasttime () == saved) == (source == CleanSmart), L"source %u", source);
	CHECK (source != CleanSmart || (!balloon_count && !message_count), L"source %u is not silent", source);
	CHECK (source != CleanCommandLine || !message_count, L"a box although results are off, source %u", source);
}

// only fixed, writable, local disks
static VOID volume_filter ()
{
	static const ULONG skipped[] = {FILE_REMOVABLE_MEDIA, FILE_READ_ONLY_DEVICE, FILE_FLOPPY_DISKETTE, FILE_REMOTE_DEVICE};
	static const ULONG types[] = {FILE_DEVICE_DISK, FILE_DEVICE_VIRTUAL_DISK, FILE_DEVICE_CD_ROM, FILE_DEVICE_NETWORK_FILE_SYSTEM};
	PAPP_CLEAN_JOB job = new_job (CleanManual, REDUCT_MODIFIEDFILECACHE);
	BOOLEAN is_fixed;

	fake_device.DeviceType = types[test_random () % RTL_NUMBER_OF (types)];
	fake_device.Characteristics = 0x100; // a bit that does not matter

	if (test_random () % 2)
		fake_device.Characteristics |= skipped[test_random () % RTL_NUMBER_OF (skipped)];

	is_fixed = (fake_device.DeviceType == FILE_DEVICE_DISK || fake_device.DeviceType == FILE_DEVICE_VIRTUAL_DISK) && fake_device.Characteristics == 0x100;

	_app_clean_perform (job);
	_r_mem_free (job);

	CHECK (!!flush_count == is_fixed, L"type %u, characteristics %u, %u flushed", fake_device.DeviceType, fake_device.Characteristics, flush_count);
}

// the balloon has room for 255 characters: the result and the reason for skipping always fit
static VOID balloon_fits ()
{
	PAPP_CLEAN_JOB job = new_job (CleanManual, (ULONG)test_range (0, REDUCT_MASK_ALL));
	WCHAR text[BALLOON_LENGTH], whole[0x400], size[64];
	SIZE_T length;

	LPCWSTR language = test_language ();

	job->is_guarded = (BOOLEAN)test_range (0, 1);
	job->guard_usage = job->is_guarded * (ULONG)test_range (0, 1) * 95;
	job->released_bytes = test_edgy ();

	_app_clean_describe (job, text, BALLOON_LENGTH);
	_r_format_bytesize64 (size, RTL_NUMBER_OF (size), job->released_bytes);

	_app_clean_describe (job, whole, RTL_NUMBER_OF (whole));

	// everything, or cut after a complete line
	length = wcslen (text);

	if (wcscmp (text, whole) != 0)
	{
		CHECK (length > 5 && wcscmp (text + length - 5, L"\r\n...") == 0, L"%s", text);
		CHECK (wcsncmp (text, whole, length - 3) == 0, L"%s", text);
	}

	CHECK (wcsstr (text, size) != NULL, L"%s: no amount in %s", language, text);
	CHECK (!wcschr (whole, L'%') || (job->guard_usage && wcschr (whole, L'%') == wcsrchr (whole, L'%')), L"%s: a leftover marker in %s", language, whole);
	CHECK (!job->is_guarded || wcsstr (text, job->guard_usage ? L"95% full" : L"unknown"), L"%s", text);

	_r_mem_free (job);
}

static VOID released_standby_is_counted ()
{
	PAPP_CLEAN_JOB job = new_job (CleanManual, REDUCT_STANDBYLIST);
	ULONG64 released;

	standby_after = test_range (0, 1000000);
	standby_before = standby_after + test_range (0, 1000000);

	_app_clean_perform (job);
	released = job->released_bytes;
	_r_mem_free (job);

	CHECK (released == standby_before - standby_after, L"%llu", released);
}

// normal on PCs where page combining is off
static VOID unsupported_combine_is_no_error ()
{
	PAPP_CLEAN_JOB job = new_job (CleanManual, REDUCT_COMBINEMEMORYLISTS);
	NTSTATUS status;

	fake_status = (test_random () % 2) ? STATUS_NOT_SUPPORTED : STATUS_ACCESS_DENIED;

	_app_clean_perform (job);
	status = job->status[AREA_COUNT - 1];
	_r_mem_free (job);

	CHECK (NT_SUCCESS (status) == (fake_status == STATUS_NOT_SUPPORTED), L"%x", status);
}

// a slow clean with a window: the window thread is free at once, a second clean is refused, and
// the next one is possible as soon as the first is reported
static VOID window_stays_responsive ()
{
	HWND hwnd = CreateWindowExW (0, L"Static", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
	ULONG64 start;
	MSG msg;
	BOOL result;

	_r_mem_free (new_job (CleanHotkey, 0));
	is_balloon_ok = TRUE;
	fake_delay = 300;
	start = GetTickCount64 ();

	_app_clean_start (hwnd, CleanHotkey, REDUCT_REGISTRYCACHE);

	CHECK (GetTickCount64 () - start < 200, L"blocked for %llu ms", GetTickCount64 () - start);
	CHECK (_app_clean_isbusy (), L"%u", call_count);

	_app_clean_start (hwnd, CleanAuto, REDUCT_REGISTRYCACHE);

	SetTimer (hwnd, 1, 5000, NULL); // never wait forever
	result = GetMessageW (&msg, hwnd, 0, 0);
	KillTimer (hwnd, 1);
	fake_delay = 0;

	CHECK (result > 0 && msg.message == RM_CLEANDONE, L"%d", result);

	_app_clean_finish (msg.lParam);

	CHECK (call_count == 1 && !_app_clean_isbusy (), L"%u cleans", call_count);

	// the window is gone before the clean ends
	fake_delay = 100;
	_app_clean_start (hwnd, CleanHotkey, REDUCT_REGISTRYCACHE);
	DestroyWindow (hwnd);

	for (ULONG i = 0; i < 100 && _app_clean_isbusy (); i++)
		Sleep (10);

	fake_delay = 0;

	CHECK (!_app_clean_isbusy (), L"%u", call_count);
}

// Windows cuts a tooltip off after 127 characters
static VOID tooltip_fits ()
{
	WCHAR text[256];
	LPCWSTR language = test_language ();

	_r_str_printf (text, RTL_NUMBER_OF (text), L"%s: 100.000%%\r\n%s: 100.000%%\r\n%s: 100.000%%\r\n%s: 100.000%%", _r_locale_getstring (IDS_GROUP_1), _r_locale_getstring (IDS_GROUP_2), _r_locale_getstring (IDS_GROUP_COMMIT), _r_locale_getstring (IDS_GROUP_3));

	CHECK (wcslen (text) < 128, L"%s: %zu characters", language, wcslen (text));
}

const TEST clean_tests[] = {
	{L"", L"a clean touches exactly the chosen regions", only_chosen_areas, 5000},
	{L"F04", L"the pagefile guard measures right before it decides", guard_uses_fresh_reading, 5000},
	{L"F03 N05", L"a smart standby purge is silent and does not move the schedule", smart_clean_keeps_schedule, 200},
	{L"F26", L"only fixed local disks are flushed", volume_filter, 300},
	{L"", L"the tooltip fits in every language", tooltip_fits, 500},
	{L"N06 N11", L"the balloon always has room for the result and the skipped region", balloon_fits, 5000},
	{L"N09", L"purged standby memory counts as released", released_standby_is_counted, 2000},
	{L"", L"unsupported page combining is not logged as an error", unsupported_combine_is_no_error, 100},
	{L"F25 U312", L"the window stays responsive and cleans never overlap", window_stays_responsive, 5},
	{0},
};
