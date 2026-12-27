// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#include "routine.h"

#include "process.h"

_Ret_maybenull_
PSYSTEM_PROCESS_INFORMATION _app_process_query ()
{
	ULONG length = 0x40000;
	ULONG needed = 0;
	PVOID buffer;
	NTSTATUS status;

	buffer = _r_mem_allocate (length);

	// new processes can start between two calls, so the size can be too small more than once
	for (ULONG attempts = 0; attempts < 8; attempts++)
	{
		status = NtQuerySystemInformation (SystemProcessInformation, buffer, length, &needed);

		if (NT_SUCCESS (status))
			return buffer;

		if (status != STATUS_INFO_LENGTH_MISMATCH && status != STATUS_BUFFER_TOO_SMALL)
			break;

		length = max (length * 2, needed + 0x10000);
		buffer = _r_mem_reallocate (buffer, length);
	}

	_r_mem_free (buffer);

	return NULL;
}

_Ret_maybenull_
PSYSTEM_PROCESS_INFORMATION _app_process_next (
	_In_ PSYSTEM_PROCESS_INFORMATION process
)
{
	return process->NextEntryOffset ? PTR_ADD_OFFSET (process, process->NextEntryOffset) : NULL;
}

BOOLEAN _app_process_isexcluded (
	_In_ LPCWSTR exclusions,
	_In_ PUNICODE_STRING image_name
)
{
	LPCWSTR name;
	ULONG_PTR length;
	ULONG_PTR image_length = image_name->Length / sizeof (WCHAR);

	if (!image_name->Buffer)
		return FALSE;

	while (*exclusions)
	{
		while (*exclusions == L';' || *exclusions == L',' || *exclusions == L' ' || *exclusions == L'\t')
			exclusions++;

		name = exclusions;

		while (*exclusions && *exclusions != L';' && *exclusions != L',')
			exclusions++;

		length = exclusions - name;

		while (length && (name[length - 1] == L' ' || name[length - 1] == L'\t'))
			length--;

		if (!length || length > image_length || _wcsnicmp (name, image_name->Buffer, length) != 0)
			continue;

		if (length == image_length)
			return TRUE;

		if (length + 4 == image_length && _wcsnicmp (image_name->Buffer + length, L".exe", 4) == 0)
			return TRUE;
	}

	return FALSE;
}

VOID _app_process_trim (
	_In_ LPCWSTR exclusions
)
{
	PSYSTEM_PROCESS_INFORMATION processes, process;
	HANDLE hprocess;
	ULONG pid;
	BOOLEAN is_debug = FALSE;

	processes = _app_process_query ();

	if (!processes)
		return;

	// without it Windows services cannot be opened and would be left out
	RtlAdjustPrivilege (SE_DEBUG_PRIVILEGE, TRUE, FALSE, &is_debug);

	for (process = processes; process; process = _app_process_next (process))
	{
		pid = HandleToUlong (process->UniqueProcessId);

		// 0 and 4 are the idle and system processes
		if (pid <= 4 || pid == GetCurrentProcessId () || _app_process_isexcluded (exclusions, &process->ImageName))
			continue;

		hprocess = OpenProcess (PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);

		if (hprocess)
		{
			SetProcessWorkingSetSizeEx (hprocess, (SIZE_T)-1, (SIZE_T)-1, 0);
			CloseHandle (hprocess);
		}
	}

	RtlAdjustPrivilege (SE_DEBUG_PRIVILEGE, is_debug, FALSE, &is_debug);
	_r_mem_free (processes);
}
