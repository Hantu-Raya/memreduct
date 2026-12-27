// Mem Reduct++
// Copyright (c) 2011-2026 Henry++

#pragma once

// The list of running processes.

// Caller frees the list with _r_mem_free. NULL when Windows refuses.
_Ret_maybenull_
PSYSTEM_PROCESS_INFORMATION _app_process_query ();

// The process after this one, or NULL.
_Ret_maybenull_
PSYSTEM_PROCESS_INFORMATION _app_process_next (
	_In_ PSYSTEM_PROCESS_INFORMATION process
);

// Is the program in the user's list, for example "game.exe; obs64, foo.exe"?
// Upper and lower case are the same and ".exe" may be left out.
BOOLEAN _app_process_isexcluded (
	_In_ LPCWSTR exclusions,
	_In_ PUNICODE_STRING image_name
);

// Ask every process to give up the memory it does not need right now, except the excluded ones.
VOID _app_process_trim (
	_In_ LPCWSTR exclusions
);
