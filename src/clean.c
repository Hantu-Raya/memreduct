// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "clean.h"
#include "compat.h"
#include "memory.h"
#include "options.h"
#include "process.h"
#include "rapp.h"
#include "areas.h"
#include "resource.h"
#include "text.h"
#include "tray.h"

#define BALLOON_LENGTH 256 // of NOTIFYICONDATA.szInfo

// Owned by one thread at a time: the window thread fills in the first part, the worker the second,
// and the window thread reports it. The worker touches nothing else: no window, settings or text.
typedef struct _APP_CLEAN_JOB
{
	HWND hwnd;
	PR_STRING exclusions;
	APP_CLEAN_SOURCE source;
	ULONG mask;
	ULONG guard_percent; // 0: the pagefile guard is off

	ULONG64 released_bytes;
	BOOLEAN is_guarded; // the modified list was skipped
	ULONG guard_usage; // ... because the pagefile was this full; 0: unknown
	NTSTATUS status[AREA_COUNT];
} APP_CLEAN_JOB, *PAPP_CLEAN_JOB;

static volatile LONG is_busy = FALSE;

BOOLEAN _app_clean_isbusy ()
{
	return !!is_busy;
}

LONG64 _app_clean_getlasttime ()
{
	return _r_config_getlong64 (L"StatisticLastReduct", 0);
}

// Writes the file cache of every fixed disk to the disk.
// Removable, network and offline volumes are skipped because they can stall for seconds.
static VOID _app_clean_flushvolumes ()
{
	FILE_FS_DEVICE_INFORMATION device;
	IO_STATUS_BLOCK isb;
	WCHAR volume[MAX_PATH];
	HANDLE hsearch, hvolume;
	NTSTATUS status;

	hsearch = FindFirstVolumeW (volume, RTL_NUMBER_OF (volume));

	if (hsearch == INVALID_HANDLE_VALUE)
		return;

	do
	{
		// "\\?\Volume{guid}\" is the root folder; without the last backslash it is the volume itself
		volume[_r_str_getlength (volume) - 1] = UNICODE_NULL;

		// reading attributes does not mount the filesystem
		hvolume = CreateFileW (volume, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);

		if (hvolume == INVALID_HANDLE_VALUE)
			continue;

		status = NtQueryVolumeInformationFile (hvolume, &isb, &device, sizeof (device), FileFsDeviceInformation);

		CloseHandle (hvolume);

		if (!NT_SUCCESS (status) || (device.DeviceType != FILE_DEVICE_DISK && device.DeviceType != FILE_DEVICE_VIRTUAL_DISK))
			continue;

		if (device.Characteristics & (FILE_REMOVABLE_MEDIA | FILE_READ_ONLY_DEVICE | FILE_FLOPPY_DISKETTE | FILE_REMOTE_DEVICE))
			continue;

		hvolume = CreateFileW (volume, FILE_WRITE_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);

		if (hvolume != INVALID_HANDLE_VALUE)
		{
			FlushFileBuffers (hvolume);
			CloseHandle (hvolume);
		}
	}
	while (FindNextVolumeW (hsearch, volume, RTL_NUMBER_OF (volume)));

	FindVolumeClose (hsearch);
}

static NTSTATUS _app_clean_listcommand (
	_In_ SYSTEM_MEMORY_LIST_COMMAND command
)
{
	return NtSetSystemInformation (SystemMemoryListInformation, &command, sizeof (command));
}

static NTSTATUS _app_clean_area (
	_Inout_ PAPP_CLEAN_JOB job,
	_In_ ULONG bit
)
{
	MEMORY_COMBINE_INFORMATION_EX combine = {0};
	SYSTEM_FILECACHE_INFORMATION cache = {0};
	APP_MEMORY memory;
	NTSTATUS status;

	switch (bit)
	{
		case REDUCT_WORKINGSET:
		{
			if (!job->exclusions || _r_obj_isstringempty (job->exclusions))
				return _app_clean_listcommand (MemoryEmptyWorkingSets);

			_app_process_trim (job->exclusions->buffer);

			return STATUS_SUCCESS;
		}

		case REDUCT_SYSTEMFILECACHE:
		{
			cache.MinimumWorkingSet = MAXSIZE_T;
			cache.MaximumWorkingSet = MAXSIZE_T;

			return NtSetSystemInformation (SystemFileCacheInformationEx, &cache, sizeof (cache));
		}

		case REDUCT_MODIFIEDFILECACHE:
		{
			_app_clean_flushvolumes ();

			return STATUS_SUCCESS;
		}

		case REDUCT_MODIFIEDLIST:
		{
			// This writes modified pages into the pagefile, so skip it when that is nearly full.
			// Measured here, not when the clean started: the steps before it fill the pagefile.
			_app_memory_query (&memory, MEMORY_PAGEFILES);

			if (job->guard_percent && (!memory.is_pagefile_valid || (memory.pagefile.total_bytes && memory.pagefile.percent >= job->guard_percent)))
			{
				job->is_guarded = TRUE;
				job->guard_usage = (ULONG)memory.pagefile.percent;

				return STATUS_SUCCESS;
			}

			return _app_clean_listcommand (MemoryFlushModifiedList);
		}

		case REDUCT_STANDBYLIST:
		{
			return _app_clean_listcommand (MemoryPurgeStandbyList);
		}

		case REDUCT_STANDBYPRIORITY0LIST:
		{
			return _app_clean_listcommand (MemoryPurgeLowPriorityStandbyList);
		}

		case REDUCT_REGISTRYCACHE:
		{
			return NtSetSystemInformation (SystemRegistryReconciliationInformation, NULL, 0);
		}

		case REDUCT_COMBINEMEMORYLISTS:
		{
			status = NtSetSystemInformation (SystemCombinePhysicalMemoryInformation, &combine, sizeof (combine));

			// normal when memory compression's page combining is switched off, so not an error
			return (status == STATUS_NOT_SUPPORTED) ? STATUS_SUCCESS : status;
		}
	}

	return STATUS_INVALID_PARAMETER;
}

static VOID _app_clean_perform (
	_Inout_ PAPP_CLEAN_JOB job
)
{
	APP_MEMORY before, after;
	ULONG64 available_before, available_after;

	_app_memory_query (&before, MEMORY_LISTS);

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		if (job->mask & app_areas[i].bit)
			job->status[i] = _app_clean_area (job, app_areas[i].bit);
	}

	_app_memory_query (&after, MEMORY_LISTS);

	// Standby memory already counts as available, so purging it does not lower memory use. What
	// it does release is seen in the free list.
	if ((job->mask & REDUCT_STANDBYLIST) && before.is_lists_valid && after.is_lists_valid)
	{
		available_before = before.free_bytes;
		available_after = after.free_bytes;
	}
	else
	{
		available_before = before.physical.free_bytes;
		available_after = after.physical.free_bytes;
	}

	job->released_bytes = (available_after > available_before) ? (available_after - available_before) : 0;
}

// The result, what was skipped, and then as many area names as fit.
static VOID _app_clean_describe (
	_In_ PAPP_CLEAN_JOB job,
	_Out_writes_z_ (length) LPWSTR buffer,
	_In_ ULONG length
)
{
	WCHAR name[128], size[64];
	LPCWSTR args[] = {size};

	_r_format_bytesize64 (size, RTL_NUMBER_OF (size), job->released_bytes);
	_app_text_format (buffer, length, _r_locale_getstring (IDS_STATUS_CLEANED), args, RTL_NUMBER_OF (args));

	if (job->is_guarded && !job->guard_usage)
		_r_str_appendformat (buffer, length, L"\r\n\r\n%s: skipped, pagefile use is unknown", _r_locale_getstring (IDS_MEMREGION_MODIFIEDLIST));
	else if (job->is_guarded)
		_r_str_appendformat (buffer, length, L"\r\n\r\n%s: skipped, pagefile %" TEXT (PR_ULONG) L"%% full", _r_locale_getstring (IDS_MEMREGION_MODIFIEDLIST), job->guard_usage);

	_r_str_appendformat (buffer, length, L"\r\n\r\n%s:", _r_locale_getstring (IDS_TITLE_3));

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		if (!(job->mask & app_areas[i].bit))
			continue;

		_app_area_getname (i, name, RTL_NUMBER_OF (name));

		// leave room for "\r\n- " before the name and "\r\n..." after it
		if (_r_str_getlength (buffer) + _r_str_getlength (name) + 10 > length)
		{
			_r_str_appendformat (buffer, length, L"\r\n...");
			break;
		}

		_r_str_appendformat (buffer, length, L"\r\n- %s", name);
	}
}

static LPCWSTR _app_clean_getlogname (
	_In_ APP_CLEAN_SOURCE source
)
{
	switch (source)
	{
		case CleanAuto:
			return L"Cleanup (Auto)";

		case CleanSmart:
			return L"Cleanup (Smart standby)";

		case CleanHotkey:
			return L"Cleanup (Hotkey)";

		case CleanCommandLine:
			return L"Cleanup (Command-line)";
	}

	return L"Cleanup (Manual)";
}

// A scheduled task can run where nobody can see or close a message box.
static BOOLEAN _app_clean_isdesktopvisible ()
{
	USEROBJECTFLAGS flags = {0};

	return GetUserObjectInformationW (GetProcessWindowStation (), UOI_FLAGS, &flags, sizeof (flags), NULL) && (flags.dwFlags & WSF_VISIBLE);
}

static VOID _app_clean_report (
	_In_ PAPP_CLEAN_JOB job
)
{
	WCHAR text[0x400];
	BOOLEAN is_shown = !!_app_option_get (OptionShowResult);

	for (ULONG i = 0; i < AREA_COUNT; i++)
	{
		if (!NT_SUCCESS (job->status[i]))
			_r_log (LOG_LEVEL_ERROR, NULL, L"NtSetSystemInformation", job->status[i], app_areas[i].log_name);
	}

	if (_app_option_get (OptionLogResult))
	{
		_r_format_bytesize64 (text, RTL_NUMBER_OF (text), job->released_bytes);
		_r_log_v (LOG_LEVEL_INFO, NULL, _app_clean_getlogname (job->source), 0, L"%s", text);
	}

	switch (job->source)
	{
		case CleanSmart: // can run every 30 seconds, so it stays silent
		{
			return;
		}

		case CleanCommandLine:
		{
			if (!is_shown || !_app_clean_isdesktopvisible ())
				return;

			break;
		}

		case CleanArea: // always answered, with a message box if balloons are off
		{
			_app_clean_describe (job, text, BALLOON_LENGTH);

			if (is_shown && _app_tray_notify (text))
				return;

			break;
		}

		default:
		{
			if (is_shown)
			{
				_app_clean_describe (job, text, BALLOON_LENGTH);
				_app_tray_notify (text);
			}

			return;
		}
	}

	_app_clean_describe (job, text, RTL_NUMBER_OF (text));
	_r_show_message (job->hwnd, MB_OK | MB_ICONINFORMATION, _r_locale_getstring (IDS_SETTINGS_MEMORY), text);
}

static VOID _app_clean_free (
	_In_ PAPP_CLEAN_JOB job
)
{
	if (job->exclusions)
		_r_obj_dereference (job->exclusions);

	_r_mem_free (job);

	InterlockedExchange (&is_busy, FALSE);
}

VOID _app_clean_finish (
	_In_ LPARAM lparam
)
{
	PAPP_CLEAN_JOB job = (PAPP_CLEAN_JOB)lparam;
	APP_CLEAN_JOB result = *job;

	// a smart standby purge does not count, or it would keep postponing the scheduled clean
	if (result.source != CleanSmart)
		_r_config_setlong64 (L"StatisticLastReduct", _r_unixtime_now ());

	if (result.hwnd)
		_r_ctrl_enable (result.hwnd, IDC_CLEAN, TRUE);

	// before the report: an open message box must not block the next clean
	_app_clean_free (job);

	_app_clean_report (&result);
}

static ULONG WINAPI _app_clean_thread (
	_In_ PVOID lparam
)
{
	PAPP_CLEAN_JOB job = lparam;

	_app_clean_perform (job);

	// from here the job belongs to the window thread, unless the window is gone
	if (!PostMessageW (job->hwnd, RM_CLEANDONE, 0, (LPARAM)job))
		_app_clean_free (job);

	return ERROR_SUCCESS;
}

VOID _app_clean_start (
	_In_opt_ HWND hwnd,
	_In_ APP_CLEAN_SOURCE source,
	_In_ ULONG mask
)
{
	static BOOLEAN is_asking = FALSE;

	PAPP_CLEAN_JOB job;
	HANDLE hthread;
	WCHAR areas[0x200] = {0}, name[128];
	BOOLEAN is_confirmed;

	if (!_r_sys_iselevated ())
	{
		if (_r_app_runasadmin ())
		{
			if (hwnd)
				DestroyWindow (hwnd);
		}
		else if (hwnd && !_app_tray_notify (_r_locale_getstring (IDS_STATUS_NOPRIVILEGES)))
		{
			_r_show_message (hwnd, MB_OK | MB_ICONSTOP, _r_locale_getstring (IDS_STATUS_NOPRIVILEGES), NULL);
		}

		return;
	}

	if (is_busy || is_asking)
		return;

	mask = _app_policy_getmask (source, mask ? mask : _app_option_get (OptionAreas), !!_app_option_get (OptionFreezesAllowed));

	if (source == CleanManual)
	{
		for (ULONG i = 0; i < AREA_COUNT; i++)
		{
			if (!(mask & app_areas[i].bit))
				continue;

			_app_area_getname (i, name, RTL_NUMBER_OF (name));
			_r_str_appendformat (areas, RTL_NUMBER_OF (areas), L"%s- %s", areas[0] ? L"\r\n" : L"", name);
		}

		// the window keeps running while the question is open: ignore more clicks on Clean
		is_asking = TRUE;
		is_confirmed = _r_show_confirmmessage (hwnd, _r_locale_getstring (IDS_QUESTION), areas, L"IsShowReductConfirmation", FALSE);
		is_asking = FALSE;

		if (!is_confirmed)
			return;
	}

	// an automatic clean may have started while the question was open
	if (InterlockedCompareExchange (&is_busy, TRUE, FALSE))
		return;

	job = _r_mem_allocate (sizeof (APP_CLEAN_JOB));

	job->hwnd = hwnd;
	job->source = source;
	job->mask = mask;
	job->exclusions = _r_config_getstring (L"WorkingSetExclusions", NULL);

	if (_app_option_get (OptionGuardEnabled))
		job->guard_percent = _app_option_get (OptionGuardPercent);

	if (hwnd)
	{
		_r_ctrl_enable (hwnd, IDC_CLEAN, FALSE);

		hthread = CreateThread (NULL, 0, &_app_clean_thread, job, 0, NULL);

		if (hthread)
		{
			CloseHandle (hthread);

			return;
		}
	}

	_app_clean_perform (job);
	_app_clean_finish ((LPARAM)job);
}
